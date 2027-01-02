#include "support/closed_loop.hpp"
#include "support/snapshot_loader.hpp"

#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>

#include <algorithm>
#include <cfenv>
#include <charconv>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <sys/resource.h>
#include <vector>

namespace lisan_al_gaib::test_support {
namespace {
using Clock = std::chrono::steady_clock;
using Nanoseconds = std::chrono::nanoseconds;
constexpr std::size_t match_count = 40;

std::size_t positive(std::string_view value) {
    std::size_t n{};
    const auto* end = value.data() + value.size();
    auto [p, ec] = std::from_chars(value.data(), end, n);
    if (ec != std::errc{} || p != end || !n) throw std::invalid_argument("Expected positive integer");
    return n;
}

// Estimate dispatch and barrier costs without actor work or stragglers.
// Use the same post/packaged_task/future pattern as MatchPool.
auto empty_batch_cost(std::size_t workers) {
    boost::asio::thread_pool pool(workers);
    auto batch = [&] {
        std::vector<std::future<void>> futures;
        futures.reserve(match_count);
        for (std::size_t i = 0; i < match_count; ++i) {
            std::packaged_task<void()> task([] {});
            futures.push_back(task.get_future());
            boost::asio::post(pool, std::move(task));
        }
        for (auto& f : futures) f.get();
    };
    batch();
    constexpr int repetitions = 1000;
    const auto start = Clock::now();
    for (int i = 0; i < repetitions; ++i) batch();
    const auto elapsed = Clock::now() - start;
    pool.join();
    return std::chrono::duration_cast<Nanoseconds>(elapsed).count() / repetitions;
}

void measure(std::size_t workers, std::string_view mode) {
    const std::size_t chunk = mode == "complete" ? 0 : positive(mode);
    const SnapshotLoader loader;
    const auto& seeds = loader.index().seeds;
    if (seeds.size() != 10 || std::fegetround() != FE_TONEAREST)
        throw std::runtime_error("Expected ten E1 seeds and round-to-nearest");
    const auto overlay = loader.read_config("server_d_e1.conf");
    std::uint64_t rounds = 0;
    std::size_t batches = 0;
    Nanoseconds reset_time{}, elapsed{};
    {
        runner::MatchPool pool(workers);
        std::vector<runner::MatchSession*> sessions;
        for (std::size_t i = 0; i < match_count; ++i) {
            auto cfg = closed_loop_config(seeds[i % seeds.size()].seed, overlay);
            sessions.push_back(&pool.match(pool.create_match(cfg)));
        }
        const auto start = Clock::now();
        for (std::size_t i = 0; i < match_count; ++i)
            sessions[i]->reset(seeds[i % seeds.size()].seed);
        const auto ready = Clock::now();
        if (chunk == 0) {
            pool.run_all();
            ++batches;
        } else {
            do {
                pool.advance_all(chunk);
                ++batches;
            } while (!std::ranges::all_of(sessions, &runner::MatchSession::finished));
        }
        const auto stop = Clock::now();
        reset_time = std::chrono::duration_cast<Nanoseconds>(ready - start);
        elapsed = std::chrono::duration_cast<Nanoseconds>(stop - start);

        for (std::size_t i = 0; i < match_count; ++i) {
            const auto& expected = seeds[i % seeds.size()];
            const auto result = sessions[i]->result();
            if (result.final_cycle != 6000 || result.final_cycle != expected.final_cycle ||
                result.score_left != expected.score_l || result.score_right != expected.score_r ||
                result.total_rounds != expected.commit_rounds) {
                throw std::runtime_error("Result mismatch at match " + std::to_string(i));
            }
            rounds += result.total_rounds;
        }
    }
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage)) throw std::runtime_error("Cannot measure peak RSS");
    const auto overhead = empty_batch_cost(workers);
    std::cout << workers << ',' << mode << ',' << match_count << ',' << rounds << ','
              << batches << ',' << reset_time.count() << ',' << elapsed.count() << ','
              << usage.ru_maxrss << ',' << overhead << '\n';
}
} // namespace
} // namespace lisan_al_gaib::test_support

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::invalid_argument("Usage: battlefield_parallel_benchmarks WORKERS ROUNDS|complete");
        using namespace lisan_al_gaib::test_support;
        measure(positive(argv[1]), argv[2]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
