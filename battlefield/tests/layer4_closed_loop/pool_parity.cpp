#include "support/session_parity.hpp"

using namespace lisan_al_gaib::runner;
using namespace lisan_al_gaib::test_support;

TEST_CASE("Parallel schedules reproduce all 490 artifacts and ten round diagnostics", "[pool-parity]") {
    const SnapshotLoader loader;
    const auto overlay = loader.read_config("server_d_e1.conf");
    const auto& seeds = loader.index().seeds;
    constexpr std::pair<int, int> schedules[]{
        {1, 32}, {2, 32}, {4, 32}, {8, 32}, {16, 32}, {8, 1}, {8, 128}, {8, 0}
    };
    for (auto [workers, chunk] : schedules) DYNAMIC_SECTION("workers_" << workers << "_chunk_" << chunk) {
        CAPTURE(workers, chunk);
        std::array<FileCapture, 10> captures;
        REQUIRE(seeds.size() == captures.size());
        MatchPool pool(workers);
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            REQUIRE(pool.create_match(closed_loop_config(seeds[i].seed, overlay), &captures[i]) == i);
        }
        if (chunk) {
            std::uint64_t rounds = 0;
            bool more;
            do {
                more = false;
                pool.advance_all(chunk);
                rounds += chunk;
                for (std::size_t i = 0; i < seeds.size(); ++i) {
                    const auto& match = pool.match(i);
                    REQUIRE(match.decision_round() == std::min(rounds, seeds[i].commit_rounds));
                    REQUIRE(match.finished() == (rounds >= seeds[i].commit_rounds));
                    more |= !match.finished();
                }
            } while (more);
        } else {
            pool.run_all();
        }
        pool.run_all();
        pool.advance_all(1);
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            captures[i].verify(loader, seeds[i], pool.match(i));
        }
    }
}
