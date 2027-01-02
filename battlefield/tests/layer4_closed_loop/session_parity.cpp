#include "support/session_parity.hpp"

#include <future>
#include <random>

using namespace lisan_al_gaib::runner;
using namespace lisan_al_gaib::test_support;

TEST_CASE("Resumed matches reproduce all ten frozen seeds", "[session-parity]") {
    SnapshotLoader loader;
    const auto overlay = loader.read_config("server_d_e1.conf");
    for (const auto& seed : loader.index().seeds) DYNAMIC_SECTION("seed_" << seed.seed) {
        for (const std::size_t chunk : {1, 8, 32, 128, 0}) {
            CAPTURE(seed.seed, chunk);
            FileCapture capture;
            MatchSession m(closed_loop_config(seed.seed, overlay), &capture);
            std::mt19937 random(42);
            while (!m.finished()) {
                const auto count = chunk ? chunk : 1 + random() % 257;
                const auto before = m.decision_round();
                if (chunk == 1) m.step();
                else m.advance(count);
                REQUIRE(m.decision_round() == std::min(before + count, seed.commit_rounds));
            }
            m.step();
            m.advance(8);
            capture.verify(loader, seed, m);
        }
    }
}

TEST_CASE("Interleaved matches migrate between threads with full artifact parity", "[session-parity]") {
    SnapshotLoader loader;
    const auto overlay = loader.read_config("server_d_e1.conf");
    const auto& seeds = loader.index().seeds;
    for (std::size_t i = 0; i < seeds.size(); i += 2) DYNAMIC_SECTION("pair_" << i / 2) {
        FileCapture first, second;
        MatchSession a(closed_loop_config(seeds[i].seed, overlay), &first);
        MatchSession b(closed_loop_config(seeds[i + 1].seed, overlay), &second);
        a.advance(32);
        b.advance(32);
        std::async(std::launch::async, [&] { a.advance(128); }).get();
        while (!a.finished() || !b.finished()) {
            b.advance(64);
            a.advance(64);
        }
        first.verify(loader, seeds[i], a);
        second.verify(loader, seeds[i + 1], b);
    }
}
