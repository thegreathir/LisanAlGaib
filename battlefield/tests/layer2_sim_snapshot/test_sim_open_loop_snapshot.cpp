#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "lisan_al_gaib/sim/match_engine.hpp"
#include "lisan_al_gaib/ulg6/ulg6_writer.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <array>
#include <vector>

using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::sim;
using namespace lisan_al_gaib::ulg6;
using namespace lisan_al_gaib::test_support;

namespace {

struct ParsedAgentCmds {
    CmdInit init;
    std::vector<CmdEvent> setup_cmds;
    std::vector<std::vector<CmdEvent>> rounds; // grouped by CMD_DONE (+ trailing same-cycle CMD_SAY)
    std::vector<CmdEvent> post_cmds;           // trailing CMD_BYE after last round
};

ParsedAgentCmds partition_agent_cmds(const CmdStream& stream) {
    ParsedAgentCmds out;
    bool got_init = false;
    std::vector<CmdEvent> current_round;

    for (const auto& ev : stream.events) {
        if (!got_init) {
            REQUIRE(std::holds_alternative<CmdInit>(ev.payload));
            out.init = std::get<CmdInit>(ev.payload);
            got_init = true;
            continue;
        }
        if (ev.cycle == kPreInitCycle || ev.phase == Phase::ParamSetup) {
            out.setup_cmds.push_back(ev);
            continue;
        }
        if (std::holds_alternative<CmdBye>(ev.payload)) {
            out.post_cmds.push_back(ev);
            continue;
        }
        if (std::holds_alternative<CmdSay>(ev.payload) &&
            current_round.empty() &&
            !out.rounds.empty() &&
            out.rounds.back().back().cycle == ev.cycle &&
            out.rounds.back().back().stopped_count == ev.stopped_count) {
            // librcsc ActionEffector::makeCommand appends (say ...) AFTER (done) in the same datagram.
            out.rounds.back().push_back(ev);
            continue;
        }
        current_round.push_back(ev);
        if (std::holds_alternative<CmdDone>(ev.payload)) {
            out.rounds.push_back(std::move(current_round));
            current_round.clear();
        }
    }
    return out;
}

void verify_open_loop_seed(
    MatchEngine& engine,
    const SnapshotLoader& loader,
    std::int64_t seed
) {
    const auto snap = loader.load_seed(seed, SnapshotComponent::All);

    std::array<ParsedAgentCmds, kNumAgents> agent_cmds;
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        const AgentId aid = AgentId::from_canonical_index(i);
        const auto stream = decode_cmd_stream(snap.cmd_raw.at(aid.to_string()), aid);
        agent_cmds[i] = partition_agent_cmds(stream);
    }

    MatchConfig cfg;
    cfg.apply_overlay_text(loader.read_config("server_d_e1.conf"));
    cfg.server.game_log_dir = "/tmp/lisan_private/rcg/";
    cfg.seed = seed;

    std::array<ObsStream, kNumAgents> actual_obs;
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        const AgentId aid = AgentId::from_canonical_index(i);
        actual_obs[i].header = TraceHeader{
            kTraceSchemaVersion, aid.side, aid.uniform, Direction::Obs, aid.role, 0
        };
    }
    std::vector<CommitDiagRecord> actual_diag;

    Ulg6Writer ulg6;
    SimCallbacks cb;
    ulg6.attach(cb);
    cb.on_obs = [&](AgentId aid, const ObsEvent& ev) {
        actual_obs[aid.canonical_index()].events.push_back(ev);
    };
    cb.on_commit_diag = [&](const CommitDiagRecord& rec) {
        actual_diag.push_back(rec);
    };

    engine.reset(cfg, std::move(cb));

    for (std::size_t i = 0; i < kNumPlayers; ++i) {
        const AgentId aid = engine.register_player(agent_cmds[i].init);
        REQUIRE(aid.canonical_index() == i);
        for (const auto& sc : agent_cmds[i].setup_cmds) {
            engine.apply_setup_command(aid, sc);
        }
    }
    for (std::size_t c = 0; c < kNumOnlineCoaches; ++c) {
        const std::size_t i = kNumPlayers + c;
        const AgentId aid = engine.register_online_coach(agent_cmds[i].init);
        REQUIRE(aid.canonical_index() == i);
        for (const auto& sc : agent_cmds[i].setup_cmds) {
            engine.apply_setup_command(aid, sc);
        }
    }
    engine.finalize_roster_and_start();

    std::size_t round_idx = 0;
    while (engine.advance_to_next_decision_round()) {
        std::array<std::vector<CmdEvent>, kNumAgents> round_cmds;
        std::array<std::uint32_t, kNumAgents> dgrams{};
        for (std::size_t i = 0; i < kNumAgents; ++i) {
            if (round_idx < agent_cmds[i].rounds.size()) {
                round_cmds[i] = agent_cmds[i].rounds[round_idx];
                dgrams[i] = (i < kNumPlayers)
                    ? 1U
                    : static_cast<std::uint32_t>(round_cmds[i].size());
            }
        }
        engine.commit_decision_round(round_cmds, dgrams);
        ++round_idx;
        if (round_idx > snap.commit_diag.size() + 20) {
            FAIL("MatchEngine exceeded expected commit round count for seed_" << seed);
        }
    }

    const std::string seed_label = "seed_" + std::to_string(seed);
    {
        const auto diag_diff = diff_commit_diag(snap.commit_diag, actual_diag);
        INFO(seed_label << ": " << diag_diff.value_or("OK"));
        REQUIRE_FALSE(diag_diff.has_value());
        std::string jsonl;
        for (const auto& r : actual_diag) { jsonl += format_commit_diag_line(r); jsonl += '\n'; }
        const auto raw_diff = diff_text_lines(seed_label + "/commit_diag.jsonl", snap.commit_diag_raw, jsonl);
        INFO(raw_diff.value_or("OK"));
        REQUIRE_FALSE(raw_diff.has_value());
    }
    {
        const auto rcg_diff = diff_text_lines(seed_label + "/match.rcg", snap.match_rcg, ulg6.str());
        INFO(rcg_diff.value_or("OK"));
        REQUIRE_FALSE(rcg_diff.has_value());
    }
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        const AgentId aid = AgentId::from_canonical_index(i);
        const std::string id = aid.to_string();
        const auto encoded = encode_obs_stream(actual_obs[i]);
        const auto obs_diff = diff_obs_streams(seed_label + "/" + id, snap.obs_raw.at(id), encoded);
        INFO(obs_diff.value_or("OK"));
        REQUIRE_FALSE(obs_diff.has_value());
    }
}

} // namespace

TEST_CASE("Open-loop MatchEngine matches frozen seed_0 commit_diag, 24 .obs streams, and match.rcg byte-for-byte", "[sim][snapshot]") {
    SnapshotLoader loader;
    MatchEngine engine;
    verify_open_loop_seed(engine, loader, 0);
}

TEST_CASE("Open-loop MatchEngine multi-seed reset isolation (seed_0 -> seed_42 -> seed_0)", "[sim][isolation]") {
    SnapshotLoader loader;
    MatchEngine engine;
    verify_open_loop_seed(engine, loader, 0);
    verify_open_loop_seed(engine, loader, 42);
    verify_open_loop_seed(engine, loader, 0);
}

TEST_CASE("Open-loop MatchEngine matches all 10 frozen seeds byte-for-byte", "[sim][snapshot-all]") {
    SnapshotLoader loader;
    MatchEngine engine;
    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            verify_open_loop_seed(engine, loader, entry.seed);
        }
    }
}
