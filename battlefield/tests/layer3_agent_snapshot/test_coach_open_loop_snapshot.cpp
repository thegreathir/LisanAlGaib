#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/agent/helios_coach.hpp"
#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <map>
#include <tuple>
#include <vector>

using namespace lisan_al_gaib::agent;
using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::test_support;

namespace {

// Reconstructs exact Trace v1 CMD envelopes matching harness/protocol_decoder.py
struct CmdEnvelopeTracker {
    AgentId aid;
    CmdStream stream;
    std::uint64_t next_index = 0;
    std::int32_t cur_cycle = kPreInitCycle;
    std::uint32_t cur_stopped = 0;
    std::uint32_t primary_count = 0;
    std::map<std::tuple<std::int32_t, std::uint32_t, Phase>, std::uint16_t> phase_ordinals;

    explicit CmdEnvelopeTracker(AgentId id) : aid(id) {
        stream.header = TraceHeader{
            kTraceSchemaVersion, id.side, id.uniform, Direction::Cmd, id.role, 0
        };
    }

    void observe(const ObsEvent& obs) {
        cur_cycle = obs.cycle;
        cur_stopped = obs.stopped_count;
        if (std::holds_alternative<ObsSeeGlobal>(obs.payload)
            || std::holds_alternative<ObsSenseBody>(obs.payload)) {
            ++primary_count;
        }
    }

    void emit(const CmdPayload& payload) {
        Phase phase = Phase::DecisionCmd;
        if (std::holds_alternative<CmdInit>(payload)) {
            phase = Phase::PreInit;
        } else if (std::holds_alternative<CmdBye>(payload)) {
            phase = Phase::Disconnect;
        } else if (std::holds_alternative<CmdEye>(payload)
                   || std::holds_alternative<CmdEar>(payload)
                   || std::holds_alternative<CmdSynchSee>(payload)
                   || std::holds_alternative<CmdClang>(payload)
                   || std::holds_alternative<CmdCompression>(payload)) {
            phase = (cur_cycle <= 0 && primary_count == 0) ? Phase::ParamSetup : Phase::Control;
        } else {
            phase = Phase::DecisionCmd;
        }

        const auto key = std::make_tuple(cur_cycle, cur_stopped, phase);
        const std::uint16_t ord = phase_ordinals[key]++;

        CmdEvent ev;
        ev.stream_index = next_index++;
        ev.cycle = cur_cycle;
        ev.stopped_count = cur_stopped;
        ev.phase = phase;
        ev.message_ordinal = ord;
        ev.payload = payload;
        stream.events.push_back(std::move(ev));
    }
};

CoachActorConfig make_e1_coach_config(const std::string& team_name) {
    CoachActorConfig cfg;
    cfg.team_name = team_name;
    cfg.version = 18.0;
    cfg.use_coach_name = false;
    cfg.use_eye = true;
    cfg.hear_say = true;
    cfg.use_hetero = true;
    cfg.use_advise = true;
    cfg.use_freeform = true;
    cfg.use_team_graphic = false;
    cfg.analyze_player_type = true;
    cfg.audio_shift = 0;
    cfg.compression = -1;
    return cfg;
}

void verify_coach_open_loop_seed(
    HeliosCoach& lc,
    HeliosCoach& rc,
    const SnapshotLoader& loader,
    std::int64_t seed,
    bool interleaved
) {
    const auto snap = loader.load_seed(seed, SnapshotComponent::Obs | SnapshotComponent::Cmd);
    const AgentId lc_id{Side::Left, 0, AgentRole::OnlineCoach};
    const AgentId rc_id{Side::Right, 0, AgentRole::OnlineCoach};

    const auto lc_obs = decode_obs_stream(snap.obs_raw.at("LC"), lc_id);
    const auto rc_obs = decode_obs_stream(snap.obs_raw.at("RC"), rc_id);

    lc.reset(make_e1_coach_config("HELIOS_L"));
    rc.reset(make_e1_coach_config("HELIOS_R"));

    CmdEnvelopeTracker lc_out(lc_id);
    CmdEnvelopeTracker rc_out(rc_id);

    lc_out.emit(lc.initial_command());
    rc_out.emit(rc.initial_command());

    auto process_one = [](HeliosCoach& coach, CmdEnvelopeTracker& out, const ObsEvent& obs) {
        out.observe(obs);
        std::vector<CmdPayload> immediate;
        coach.on_observation(obs, immediate);
        for (const auto& c : immediate) {
            out.emit(c);
        }
        if (std::holds_alternative<ObsThink>(obs.payload)) {
            std::vector<CmdPayload> decision;
            coach.decide(decision);
            for (const auto& c : decision) {
                out.emit(c);
            }
        }
    };

    if (interleaved) {
        const std::size_t max_len = std::max(lc_obs.events.size(), rc_obs.events.size());
        for (std::size_t i = 0; i < max_len; ++i) {
            if (i < lc_obs.events.size()) process_one(lc, lc_out, lc_obs.events[i]);
            if (i < rc_obs.events.size()) process_one(rc, rc_out, rc_obs.events[i]);
        }
    } else {
        for (const auto& ev : lc_obs.events) process_one(lc, lc_out, ev);
        for (const auto& ev : rc_obs.events) process_one(rc, rc_out, ev);
    }

    const std::string seed_label = "seed_" + std::to_string(seed);
    {
        const auto encoded = encode_cmd_stream(lc_out.stream);
        const auto diff = diff_cmd_streams(seed_label + "/LC", snap.cmd_raw.at("LC"), encoded);
        INFO(diff.value_or("OK"));
        REQUIRE_FALSE(diff.has_value());
    }
    {
        const auto encoded = encode_cmd_stream(rc_out.stream);
        const auto diff = diff_cmd_streams(seed_label + "/RC", snap.cmd_raw.at("RC"), encoded);
        INFO(diff.value_or("OK"));
        REQUIRE_FALSE(diff.has_value());
    }
}

} // namespace

TEST_CASE("Open-loop HeliosCoach matches frozen seed_0 LC.cmd and RC.cmd byte-for-byte", "[agent][coach][snapshot]") {
    SnapshotLoader loader;
    HeliosCoach lc;
    HeliosCoach rc;
    verify_coach_open_loop_seed(lc, rc, loader, 0, false);
    verify_coach_open_loop_seed(lc, rc, loader, 0, true);
}

TEST_CASE("HeliosCoach multi-match reset isolation (seed_0 -> seed_42 -> seed_0)", "[agent][coach][isolation]") {
    SnapshotLoader loader;
    HeliosCoach lc;
    HeliosCoach rc;
    verify_coach_open_loop_seed(lc, rc, loader, 0, true);
    verify_coach_open_loop_seed(lc, rc, loader, 42, true);
    verify_coach_open_loop_seed(lc, rc, loader, 0, true);
}

TEST_CASE("Open-loop HeliosCoach matches all 10 frozen seeds LC.cmd and RC.cmd byte-for-byte", "[agent][coach][snapshot-all]") {
    SnapshotLoader loader;
    HeliosCoach lc;
    HeliosCoach rc;
    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            verify_coach_open_loop_seed(lc, rc, loader, entry.seed, true);
        }
    }
}
