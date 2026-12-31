#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "lisan_al_gaib/sim/config.hpp"
#include "lisan_al_gaib/sim/hetero_player.hpp"
#include "lisan_al_gaib/sim/rng.hpp"
#include "support/snapshot_loader.hpp"

#include <bit>
#include <cstdint>

using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::sim;
using namespace lisan_al_gaib::test_support;

namespace {

void require_param_entries_exact(
    const std::vector<ParamEntry>& expected,
    const std::vector<ParamEntry>& actual
) {
    REQUIRE(expected.size() == actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        INFO("entry index=" << i << " exp_key=" << expected[i].key << " act_key=" << actual[i].key);
        REQUIRE(expected[i].key == actual[i].key);
        REQUIRE(expected[i].tag == actual[i].tag);
        if (expected[i].tag == ParamTag::F64) {
            REQUIRE(
                std::bit_cast<std::uint64_t>(std::get<double>(expected[i].value)) ==
                std::bit_cast<std::uint64_t>(std::get<double>(actual[i].value))
            );
        } else {
            REQUIRE(expected[i].value == actual[i].value);
        }
    }
}

} // namespace

TEST_CASE("ServerParams, PlayerParams, and 18 HeteroPlayer types match frozen seed_0 L01.obs bit-for-bit", "[unit][sim]") {
    SnapshotLoader loader;
    MatchConfig cfg;
    cfg.apply_overlay_text(loader.read_config("server_d_e1.conf"));
    cfg.server.game_log_dir = "/tmp/lisan_private/rcg/";
    cfg.seed = 0;
    cfg.player.random_seed = 0;
    REQUIRE_NOTHROW(cfg.validate_competition_legal());

    const auto snap = loader.load_seed(0, SnapshotComponent::Obs);
    const auto l01 = decode_obs_stream(snap.obs_raw.at("L01"), AgentId::parse("L01"));

    // Extract frozen OBS_SERVER_PARAM, OBS_PLAYER_PARAM, and 18 OBS_PLAYER_TYPE
    const ObsServerParam* frozen_sp = nullptr;
    const ObsPlayerParam* frozen_pp = nullptr;
    std::vector<const ObsPlayerType*> frozen_pt;
    for (const auto& ev : l01.events) {
        if (const auto* sp = std::get_if<ObsServerParam>(&ev.payload)) {
            frozen_sp = sp;
        } else if (const auto* pp = std::get_if<ObsPlayerParam>(&ev.payload)) {
            frozen_pp = pp;
        } else if (const auto* pt = std::get_if<ObsPlayerType>(&ev.payload)) {
            frozen_pt.push_back(pt);
        }
    }

    REQUIRE(frozen_sp != nullptr);
    REQUIRE(frozen_pp != nullptr);
    REQUIRE(frozen_pt.size() == 18);

    // 1. Verify ServerParams exact match (all ~164 v18 keys, order, tags, and IEEE-754 bits)
    const auto actual_sp = cfg.server.to_obs_server_param(18);
    require_param_entries_exact(frozen_sp->entries, actual_sp.entries);

    // 2. Verify PlayerParams exact match (all 29 keys, order, tags, and IEEE-754 bits)
    const auto actual_pp = cfg.player.to_obs_player_param(18);
    require_param_entries_exact(frozen_pp->entries, actual_pp.entries);

    // 3. Verify all 18 HeteroPlayer types match bit-for-bit
    const auto types = generate_player_types(cfg.server, cfg.player, cfg.seed);
    REQUIRE(types.size() == 18);
    for (std::size_t id = 0; id < 18; ++id) {
        INFO("player_type id=" << id);
        const auto actual_pt = types[id].to_obs_player_type(18);
        require_param_entries_exact(frozen_pt[id]->entries, actual_pt.entries);
    }
}

TEST_CASE("HeteroPlayer generation is instance-isolated (A -> B -> A) and matches all 10 frozen seeds", "[unit][isolation][snapshot-all]") {
    SnapshotLoader loader;
    MatchConfig cfg;
    cfg.apply_overlay_text(loader.read_config("server_d_e1.conf"));

    // Verify A -> B -> A repeatability with zero global state contamination
    const auto a1 = generate_player_types(cfg.server, cfg.player, 0);
    const auto b1 = generate_player_types(cfg.server, cfg.player, 42);
    const auto a2 = generate_player_types(cfg.server, cfg.player, 0);
    REQUIRE(a1[1].player_decay != b1[1].player_decay);
    for (std::size_t i = 0; i < 18; ++i) {
        REQUIRE(
            std::bit_cast<std::uint64_t>(a1[i].player_decay) ==
            std::bit_cast<std::uint64_t>(a2[i].player_decay)
        );
        REQUIRE(
            std::bit_cast<std::uint64_t>(a1[i].dash_power_rate) ==
            std::bit_cast<std::uint64_t>(a2[i].dash_power_rate)
        );
    }

    // Verify all 10 frozen seeds against match.rcg's 18 player_type lines?
    // Even better: check round-0 rng_before of commit_diag matches MatchRng(seed).peek_next()!
    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            const auto snap = loader.load_seed(entry.seed, SnapshotComponent::Obs | SnapshotComponent::CommitDiag);
            const auto l01 = decode_obs_stream(snap.obs_raw.at("L01"), AgentId::parse("L01"));
            std::vector<const ObsPlayerType*> frozen_pt;
            for (const auto& ev : l01.events) {
                if (const auto* pt = std::get_if<ObsPlayerType>(&ev.payload)) {
                    frozen_pt.push_back(pt);
                }
            }
            REQUIRE(frozen_pt.size() == 18);
            const auto types = generate_player_types(cfg.server, cfg.player, entry.seed);
            for (std::size_t id = 0; id < 18; ++id) {
                require_param_entries_exact(frozen_pt[id]->entries, types[id].to_obs_player_type(18).entries);
            }
        }
    }
}
