#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/protocol/trace_v1.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::test_support;

TEST_CASE("Trace v1 binary codec achieves 0-byte round-trip across all 48 frozen streams of seed_0", "[protocol][fixture]") {
    SnapshotLoader loader;
    const auto snap = loader.load_seed(0, SnapshotComponent::Cmd | SnapshotComponent::Obs);

    const auto roster = canonical_roster();
    REQUIRE(roster.size() == kNumAgents);

    std::uint64_t total_obs_records = 0;
    std::uint64_t total_cmd_records = 0;

    for (const AgentId& agent : roster) {
        const std::string id = agent.to_string();

        // 1. OBS stream decode -> encode -> 0-byte diff
        const auto obs_it = snap.obs_raw.find(id);
        REQUIRE(obs_it != snap.obs_raw.end());
        const ObsStream obs_stream = decode_obs_stream(obs_it->second, agent);
        REQUIRE_FALSE(obs_stream.events.empty());
        total_obs_records += obs_stream.events.size();

        const auto reencoded_obs = encode_obs_stream(obs_stream);
        const auto obs_diff = diff_obs_streams(id, obs_it->second, reencoded_obs);
        INFO(obs_diff.value_or("OK"));
        REQUIRE_FALSE(obs_diff.has_value());

        // 2. CMD stream decode -> encode -> 0-byte diff
        const auto cmd_it = snap.cmd_raw.find(id);
        REQUIRE(cmd_it != snap.cmd_raw.end());
        const CmdStream cmd_stream = decode_cmd_stream(cmd_it->second, agent);
        REQUIRE_FALSE(cmd_stream.events.empty());
        total_cmd_records += cmd_stream.events.size();

        const auto reencoded_cmd = encode_cmd_stream(cmd_stream);
        const auto cmd_diff = diff_cmd_streams(id, cmd_it->second, reencoded_cmd);
        INFO(cmd_diff.value_or("OK"));
        REQUIRE_FALSE(cmd_diff.has_value());
    }

    CHECK(total_obs_records > 500000);
    CHECK(total_cmd_records > 150000);
}
