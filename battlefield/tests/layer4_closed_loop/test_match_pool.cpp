#include "support/closed_loop.hpp"
#include "support/diff_reporter.hpp"
#include "support/snapshot_loader.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <utility>

#include <cfenv>
#include <future>
#include <thread>

using namespace lisan_al_gaib::runner;
using namespace lisan_al_gaib::test_support;

TEST_CASE("MatchPool handles empty batches, duplicate seeds and independent resets", "[pool]") {
    REQUIRE_THROWS_AS(MatchPool(0), std::invalid_argument);
    ArtifactSink first(false, false), second(false, false);
    MatchPool pool(2);
    pool.advance_all(1);
    pool.run_all();
    REQUIRE(pool.size() == 0);
    REQUIRE_THROWS_AS(pool.match(0), std::out_of_range);
    const auto config = closed_loop_config(42, SnapshotLoader().read_config("server_d_e1.conf"));
    REQUIRE(pool.create_match(config, &first) == 0);
    auto& retained = pool.match(0);
    REQUIRE_THROWS_AS(pool.create_match(config, &first), std::invalid_argument);
    REQUIRE(pool.create_match(config, &second) == 1);
    REQUIRE(pool.create_match(config) == 2);
    REQUIRE(&retained == &pool.match(0));
    pool.advance_all(0);
    REQUIRE(retained.decision_round() == 0);
    pool.advance_all(32);
    pool.advance_all(128);
    REQUIRE_FALSE(diff_commit_diag(first.commit_diag(), second.commit_diag()));
    REQUIRE(retained.decision_round() == 160);
    retained.reset(7);
    pool.advance_all(1);
    REQUIRE(retained.decision_round() == 1);
    REQUIRE(std::as_const(pool).match(1).decision_round() == 161);
    REQUIRE(pool.match(2).decision_round() == 161);
}

namespace {
struct PausedCapture final : ArtifactSink {
    std::promise<std::thread::id> entered;
    std::promise<void> release;
    int rounding = -1;
    bool pause = true;

    void on_commit_diag(const lisan_al_gaib::protocol::CommitDiagRecord&) override {
        if (!pause) return;
        pause = false;
        rounding = std::fegetround();
        entered.set_value(std::this_thread::get_id());
        release.get_future().wait();
        throw std::runtime_error("intentional capture failure");
    }
};
} // namespace

TEST_CASE("MatchPool rejects concurrent access and drains other workers on failure", "[pool]") {
    PausedCapture sink;
    MatchPool pool(2);
    const auto config = closed_loop_config(0, SnapshotLoader().read_config("server_d_e1.conf"));
    pool.create_match(config, &sink);
    pool.create_match(config);
    auto& retained = pool.match(1);
    auto entered = sink.entered.get_future();
    auto batch = std::async(std::launch::async, [&] { pool.advance_all(64); });
    const auto worker = entered.get();
    CHECK(worker != std::this_thread::get_id());
    CHECK(sink.rounding == FE_TONEAREST);
    CHECK_THROWS_AS(pool.match(0), std::logic_error);
    CHECK_THROWS_AS(pool.create_match(config), std::logic_error);
    CHECK_THROWS_AS(pool.advance_all(1), std::logic_error);
    CHECK_THROWS_AS(retained.reset(42), std::logic_error);
    CHECK_THROWS_AS(retained.step(), std::logic_error);
    CHECK_THROWS_AS(retained.decision_round(), std::logic_error);
    sink.release.set_value();
    REQUIRE_THROWS_WITH(batch.get(), "intentional capture failure");
    REQUIRE(retained.decision_round() == 64);
    REQUIRE_THROWS_AS(pool.match(0).step(), std::logic_error);
    pool.match(0).reset(42);
    pool.advance_all(1);
    REQUIRE(pool.match(0).decision_round() == 1);
    REQUIRE(retained.decision_round() == 65);
}

TEST_CASE("MatchPool rejects reentrant access from synchronous sink callbacks", "[pool]") {
    struct ReentrantCapture final : ArtifactSink {
        MatchPool* pool = nullptr;
        MatchSession* retained = nullptr;
        int callbacks = 0;

        void check_access() {
            ++callbacks;
            CHECK_THROWS_AS(pool->size(), std::logic_error);
            if (retained) CHECK_THROWS_AS(retained->decision_round(), std::logic_error);
        }

        void reset() override {
            ArtifactSink::reset();
            check_access();
        }

        void on_commit_diag(const lisan_al_gaib::protocol::CommitDiagRecord&) override {
            check_access();
        }
    } sink;

    MatchPool pool(1);
    sink.pool = &pool;
    const auto id = pool.create_match(MatchRunnerConfig::make_e1_default(42), &sink);
    REQUIRE(sink.callbacks == 1);
    sink.retained = &pool.match(id);
    sink.retained->reset(7);
    REQUIRE(sink.callbacks == 2);
    sink.retained->step();
    REQUIRE(sink.callbacks == 3);
    CHECK(pool.size() == 1);
    CHECK(sink.retained->decision_round() == 1);
}
