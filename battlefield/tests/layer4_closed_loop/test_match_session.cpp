#include "support/closed_loop.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <catch2/catch_test_macros.hpp>

#include <future>

using namespace lisan_al_gaib::runner;
using namespace lisan_al_gaib::test_support;

TEST_CASE("MatchSession advances stopped rounds, migrates and resets independently", "[session]") {
    const auto cfg = closed_loop_config(0, SnapshotLoader().read_config("server_d_e1.conf"));
    ArtifactSink sink;
    MatchSession session(cfg, &sink);
    REQUIRE_FALSE(session.finished());
    REQUIRE_THROWS_AS(session.result(), std::logic_error);
    session.advance(0);
    REQUIRE(session.decision_round() == 0);
    session.step();
    REQUIRE(session.decision_round() == 1);
    std::async(std::launch::async, [&] { session.advance(31); }).get();
    REQUIRE(session.decision_round() == 32);
    REQUIRE(sink.commit_diag().size() == 32);
    REQUIRE(sink.commit_diag().back().cycle == 0);
    const auto before = sink.commit_diag();
    REQUIRE_THROWS_AS(session.reset(2147483648ULL), std::invalid_argument);
    session.reset(42);
    REQUIRE(session.decision_round() == 0);
    REQUIRE(sink.commit_diag().empty());
    session.step();
    REQUIRE(sink.commit_diag().front().rng_before != before.front().rng_before);
    session.reset(0);
    session.advance(32);
    REQUIRE_FALSE(diff_commit_diag(before, sink.commit_diag()));
    REQUIRE_THROWS_AS(MatchSession(cfg, ActorRoster{}), std::invalid_argument);
}

TEST_CASE("Default E1 matches finish without a server overlay", "[runner][defaults]") {
    const auto cfg = MatchRunnerConfig::make_e1_default(42);
    // Bound both calls so a missing automatic kickoff fails instead of hanging.
    constexpr std::size_t max_rounds = 7200;
    MatchSession session(cfg);
    session.advance(max_rounds);
    REQUIRE(session.finished());
    const auto expected = session.result();
    REQUIRE(expected.final_cycle == 6000);

    MatchPool pool(1);
    const auto id = pool.create_match(cfg);
    pool.advance_all(max_rounds);
    REQUIRE(pool.match(id).finished());
    const auto result = pool.match(id).result();
    CHECK(result.final_cycle == expected.final_cycle);
    CHECK(result.total_rounds == expected.total_rounds);
    CHECK(result.score_left == expected.score_left);
    CHECK(result.score_right == expected.score_right);
}

TEST_CASE("Explicit server settings override E1 runner defaults", "[runner][defaults]") {
    const auto cfg = MatchRunnerConfig::make_e1_default(42, "server::auto_mode = false\n");
    CHECK_FALSE(cfg.sim_config.server.auto_mode);
}
