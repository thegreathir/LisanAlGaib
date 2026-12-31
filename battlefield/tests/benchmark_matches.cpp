#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include "support/closed_loop.hpp"
#include "support/snapshot_loader.hpp"

#include <cfenv>
#include <chrono>
#include <iostream>
#include <string>
#include <vector>

namespace lisan_al_gaib::test_support {
namespace {

using Clock = std::chrono::steady_clock;
using Commands = std::vector<protocol::CmdPayload>;

// Output only the samples Catch2 accepted, excluding calibration and warmup.
// Keep the raw data separate from Catch2's human-readable console report.
class SampleLog final : public Catch::EventListenerBase {
public:
    using EventListenerBase::EventListenerBase;

    void benchmarkEnded(const Catch::BenchmarkStats<>& stats) override {
        for (const auto& elapsed : stats.samples) {
            std::clog << "match," << stats.info.name << ','
                      << std::chrono::round<std::chrono::nanoseconds>(elapsed).count() << '\n';
        }
    }
};

CATCH_REGISTER_LISTENER(SampleLog)

struct MatchFixture {
    SnapshotLoader loader;
    std::string overlay = loader.read_config("server_d_e1.conf");
    std::array<HeliosPlayer, kNumPlayers> players = make_22_players(
        FormationSet::load_from_dir(FormationSet::default_formations_dir()),
        build_kick_table_from_config(closed_loop_config(0, overlay)));
    HeliosCoach left;
    HeliosCoach right;
    runner::MatchRunner runner;

    MatchFixture() {
        REQUIRE(std::fegetround() == FE_TONEAREST);
        REQUIRE(loader.index().seeds.size() == 10);
    }
};

void check_result(const runner::MatchResult& result, const SeedIndexEntry& expected) {
    CAPTURE(expected.seed);
    REQUIRE(result.final_cycle == 6000);
    REQUIRE(result.final_cycle == expected.final_cycle);
    REQUIRE(result.total_rounds == expected.commit_rounds);
    REQUIRE(result.score_left == expected.score_l);
    REQUIRE(result.score_right == expected.score_r);
}

TEST_CASE_METHOD(MatchFixture, "Headless E1 match with live HELIOS actors", "[throughput]") {
    const auto roster = make_roster(players, left, right);
    for (const auto& entry : loader.index().seeds) {
        const auto cfg = closed_loop_config(entry.seed, overlay);
        BENCHMARK_ADVANCED("seed_" + std::to_string(entry.seed))(Catch::Benchmark::Chronometer meter) {
            std::vector<runner::MatchResult> results(meter.runs());
            meter.measure([&](int i) { results[i] = runner.run(cfg, roster); });
            for (const auto& result : results) {
                check_result(result, entry);
            }
        };
    }
}

// Profile in a separate pass. Each decorator forwards the original role's
// messages unchanged and keeps its own timing data private from the actor.
template<class Interface, class Config>
class TimedActor final : public Interface {
public:
    explicit TimedActor(Interface& actor) : actor_(actor) {}

    void reset(const Config& cfg) override {
        elapsed_ = {};
        Timer timer(elapsed_);
        actor_.reset(cfg);
    }

    protocol::CmdInit initial_command() const override {
        Timer timer(elapsed_);
        return actor_.initial_command();
    }

    void on_observation(const protocol::ObsEvent& obs, Commands& out) override {
        Timer timer(elapsed_);
        actor_.on_observation(obs, out);
    }

    void decide(Commands& out) override {
        Timer timer(elapsed_);
        actor_.decide(out);
    }

    Clock::duration elapsed() const { return elapsed_; }

private:
    struct Timer {
        Clock::duration& sum;
        Clock::time_point start = Clock::now();
        ~Timer() { sum += Clock::now() - start; }
    };

    Interface& actor_;
    mutable Clock::duration elapsed_{};
};

TEST_CASE_METHOD(MatchFixture, "Live E1 callback time by role", "[profile]") {
    using TimedPlayer = TimedActor<agent::IPlayerActor, agent::PlayerActorConfig>;
    using TimedCoach = TimedActor<agent::ICoachActor, agent::CoachActorConfig>;
    std::vector<TimedPlayer> timed_players;
    timed_players.reserve(players.size());
    ActorRoster roster;
    for (std::size_t i = 0; i < players.size(); ++i) {
        roster.players[i] = &timed_players.emplace_back(players[i]);
    }
    TimedCoach timed_left(left), timed_right(right);
    roster.coach_left = &timed_left;
    roster.coach_right = &timed_right;

    for (const auto& entry : loader.index().seeds) {
        const auto cfg = closed_loop_config(entry.seed, overlay);
        const auto start = Clock::now();
        const auto result = runner.run(cfg, roster);
        const auto total = Clock::now() - start;
        check_result(result, entry);

        Clock::duration player_time{};
        for (const auto& player : timed_players) {
            player_time += player.elapsed();
        }
        const auto coach_time = timed_left.elapsed() + timed_right.elapsed();
        REQUIRE(player_time > Clock::duration::zero());
        REQUIRE(coach_time > Clock::duration::zero());
        REQUIRE(total > player_time + coach_time);
        using std::chrono::duration_cast;
        using std::chrono::nanoseconds;
        std::clog << "profile,seed_" << entry.seed << ','
                  << duration_cast<nanoseconds>(total).count() << ','
                  << duration_cast<nanoseconds>(player_time).count() << ','
                  << duration_cast<nanoseconds>(coach_time).count() << '\n';
    }
}

} // namespace
} // namespace lisan_al_gaib::test_support

int main(int argc, char* argv[]) {
    Catch::Session session;
    session.configData().benchmarkSamples = 3;
    return session.run(argc, argv);
}
