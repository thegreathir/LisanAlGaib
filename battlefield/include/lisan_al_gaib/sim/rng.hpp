#pragma once

#include <algorithm>
#include <cstdint>
#include <random>

namespace lisan_al_gaib::sim {

// Instance-owned RNG matching rcssserver 19.0.0 DefaultRNG (std::mt19937)
class MatchRng {
public:
    using Engine = std::mt19937;

    MatchRng() = default;
    explicit MatchRng(std::uint32_t seed_value) { seed(seed_value); }

    void seed(std::uint32_t seed_value) {
        engine_.seed(seed_value);
    }

    [[nodiscard]] Engine& engine() noexcept { return engine_; }
    [[nodiscard]] const Engine& engine() const noexcept { return engine_; }

    // Non-mutating checkpoint matching Profile E1 commit_diag rng_before/rng_after
    [[nodiscard]] std::uint32_t peek_next() const {
        Engine copy = engine_;
        return copy();
    }

    // Matches rcssserver random.h irand(x)
    [[nodiscard]] int irand(int x) {
        if (x <= 1) {
            return 0;
        }
        std::uniform_int_distribution<> dst(0, x - 1);
        return dst(engine_);
    }

    // Matches rcssserver random.h drand(low, high)
    [[nodiscard]] double drand(double low, double high) {
        if (low > high) {
            std::swap(low, high);
        }
        if (high - low < 1.0e-10) {
            return (low + high) * 0.5;
        }
        std::uniform_real_distribution<> rng(low, high);
        return rng(engine_);
    }

    // Matches rcssserver random.h ndrand(mean, stddev)
    [[nodiscard]] double ndrand(double mean, double stddev) {
        std::normal_distribution<> rng(mean, stddev);
        return rng(engine_);
    }

    // Exact uniform real draw used by HeteroPlayer::delta(min, max)
    [[nodiscard]] double hetero_delta(double min_v, double max_v) {
        if (min_v == max_v) {
            return min_v;
        }
        if (min_v > max_v) {
            std::swap(min_v, max_v);
        }
        std::uniform_real_distribution<double> rng(min_v, max_v);
        return rng(engine_);
    }

    template <typename RandomIt>
    void shuffle(RandomIt first, RandomIt last) {
        std::shuffle(first, last, engine_);
    }

private:
    Engine engine_;
};

} // namespace lisan_al_gaib::sim
