#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/battlefield.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <array>
#include <memory>
#include <string>

using namespace lisan_al_gaib::agent;
using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::runner;
using namespace lisan_al_gaib::test_support;

namespace {

std::array<HeliosPlayer, kNumPlayers> make_22_players(
    const std::shared_ptr<const FormationSet>& formations,
    const std::shared_ptr<const KickTableData>& kick_table_data
) {
    return std::array<HeliosPlayer, kNumPlayers>{
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data)
    };
}

ActorRoster make_roster(
    std::array<HeliosPlayer, kNumPlayers>& players,
    HeliosCoach& lc,
    HeliosCoach& rc
) {
    ActorRoster roster;
    for (std::size_t i = 0; i < kNumPlayers; ++i) {
        roster.players[i] = &players[i];
    }
    roster.coach_left = &lc;
    roster.coach_right = &rc;
    return roster;
}

std::shared_ptr<const KickTableData> build_kick_table_from_config(const MatchRunnerConfig& cfg) {
    AgentServerParams sp;
    AgentPlayerParams pp;
    sp.apply(cfg.sim_config.server.to_obs_server_param(18));
    pp.apply(cfg.sim_config.player.to_obs_player_param(18));
    return KickTableData::create(sp, pp);
}

MatchResult verify_closed_loop_seed(
    MatchRunner& runner,
    const ActorRoster& roster,
    const SnapshotLoader& loader,
    const std::string& server_overlay_text,
    std::int64_t seed
) {
    MatchRunnerConfig cfg = MatchRunnerConfig::make_e1_default(seed, server_overlay_text);
    cfg.sim_config.server.game_log_dir = "/tmp/lisan_private/rcg/";

    ArtifactSink sink(/*record_streams=*/true, /*record_ulg6=*/true, /*record_commit_diag=*/true);
    const MatchResult res = runner.run(cfg, roster, &sink);

    // Load frozen snapshot strictly read-only ONLY for verification after the closed-loop match finishes.
    const auto snap = loader.load_seed(seed, SnapshotComponent::All);
    const std::string seed_label = "seed_" + std::to_string(seed);

    {
        const auto diag_diff = diff_commit_diag(snap.commit_diag, sink.commit_diag());
        INFO(seed_label << ": " << diag_diff.value_or("OK"));
        REQUIRE_FALSE(diag_diff.has_value());
        std::string jsonl;
        for (const auto& r : sink.commit_diag()) { jsonl += format_commit_diag_line(r); jsonl += '\n'; }
        const auto raw_diff = diff_text_lines(seed_label + "/commit_diag.jsonl", snap.commit_diag_raw, jsonl);
        INFO(raw_diff.value_or("OK"));
        REQUIRE_FALSE(raw_diff.has_value());
    }
    {
        const auto rcg_diff = diff_text_lines(seed_label + "/match.rcg", snap.match_rcg, sink.match_rcg());
        INFO(rcg_diff.value_or("OK"));
        REQUIRE_FALSE(rcg_diff.has_value());
    }
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        const AgentId aid = AgentId::from_canonical_index(i);
        const std::string id = aid.to_string();

        const auto obs_encoded = encode_obs_stream(sink.obs_stream(aid));
        const auto obs_diff = diff_obs_streams(seed_label + "/" + id, snap.obs_raw.at(id), obs_encoded);
        INFO(obs_diff.value_or("OK"));
        REQUIRE_FALSE(obs_diff.has_value());

        const auto cmd_encoded = encode_cmd_stream(sink.cmd_stream(aid));
        const auto cmd_diff = diff_cmd_streams(seed_label + "/" + id, snap.cmd_raw.at(id), cmd_encoded);
        INFO(cmd_diff.value_or("OK"));
        REQUIRE_FALSE(cmd_diff.has_value());
    }

    return res;
}

} // namespace

TEST_CASE("Closed-loop 11v11 + 2 online coaches matches frozen seed_0 across all 49 artifacts + commit_diag byte-for-byte", "[closed-loop][snapshot]") {
    SnapshotLoader loader;
    const std::string server_overlay = loader.read_config("server_d_e1.conf");
    const auto formations = FormationSet::load_from_dir(FormationSet::default_formations_dir());
    const auto cfg0 = MatchRunnerConfig::make_e1_default(0, server_overlay);
    const auto kick_table = build_kick_table_from_config(cfg0);

    auto players = make_22_players(formations, kick_table);
    HeliosCoach lc;
    HeliosCoach rc;
    MatchRunner runner;

    const MatchResult res = verify_closed_loop_seed(
        runner, make_roster(players, lc, rc), loader, server_overlay, 0
    );
    REQUIRE(res.final_cycle == 6000);
}

TEST_CASE("Closed-loop single-thread repeatability, multi-seed reset isolation, and headless mode", "[closed-loop][isolation]") {
    SnapshotLoader loader;
    const std::string server_overlay = loader.read_config("server_d_e1.conf");
    const auto formations = FormationSet::load_from_dir(FormationSet::default_formations_dir());
    const auto cfg0 = MatchRunnerConfig::make_e1_default(0, server_overlay);
    const auto kick_table = build_kick_table_from_config(cfg0);

    auto players = make_22_players(formations, kick_table);
    HeliosCoach lc;
    HeliosCoach rc;
    MatchRunner runner;
    const ActorRoster roster = make_roster(players, lc, rc);

    // 1. Same-process repeatability & multi-seed reuse: seed_0 -> seed_42 -> seed_0
    const MatchResult r0_first = verify_closed_loop_seed(runner, roster, loader, server_overlay, 0);
    const MatchResult r42 = verify_closed_loop_seed(runner, roster, loader, server_overlay, 42);
    const MatchResult r0_second = verify_closed_loop_seed(runner, roster, loader, server_overlay, 0);

    REQUIRE(r0_first.final_cycle == 6000);
    REQUIRE(r42.final_cycle == 6000);
    REQUIRE(r0_second.final_cycle == r0_first.final_cycle);
    REQUIRE(r0_second.score_left == r0_first.score_left);
    REQUIRE(r0_second.score_right == r0_first.score_right);
    REQUIRE(r0_second.total_rounds == r0_first.total_rounds);

    // 2. Pure headless closed-loop execution (sink == nullptr)
    MatchRunnerConfig headless_cfg = MatchRunnerConfig::make_e1_default(0, server_overlay);
    const MatchResult r0_headless = runner.run(headless_cfg, roster, nullptr);
    REQUIRE(r0_headless.final_cycle == r0_first.final_cycle);
    REQUIRE(r0_headless.score_left == r0_first.score_left);
    REQUIRE(r0_headless.score_right == r0_first.score_right);
    REQUIRE(r0_headless.total_rounds == r0_first.total_rounds);
}

TEST_CASE("Closed-loop 11v11 + 2 online coaches matches all 10 frozen seeds across all 490 artifacts + 10 commit_diag byte-for-byte", "[closed-loop][snapshot-all]") {
    SnapshotLoader loader;
    const std::string server_overlay = loader.read_config("server_d_e1.conf");
    const auto formations = FormationSet::load_from_dir(FormationSet::default_formations_dir());
    const auto cfg0 = MatchRunnerConfig::make_e1_default(0, server_overlay);
    const auto kick_table = build_kick_table_from_config(cfg0);

    auto players = make_22_players(formations, kick_table);
    HeliosCoach lc;
    HeliosCoach rc;
    MatchRunner runner;
    const ActorRoster roster = make_roster(players, lc, rc);

    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            const MatchResult res = verify_closed_loop_seed(
                runner, roster, loader, server_overlay, entry.seed
            );
            REQUIRE(res.final_cycle == 6000);
        }
    }
}
