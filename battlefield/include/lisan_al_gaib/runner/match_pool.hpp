#pragma once

#include "lisan_al_gaib/runner/match_session.hpp"

namespace lisan_al_gaib::runner {

// Blocking batches over independent, single-threaded HELIOS matches.
// IDs and session references stay valid for the lifetime of the pool.
// A caller-provided sink is exclusive to one match and must outlive the pool.
class MatchPool {
public:
    explicit MatchPool(std::size_t workers);
    ~MatchPool();

    MatchPool(const MatchPool&) = delete;
    MatchPool& operator=(const MatchPool&) = delete;

    std::size_t create_match(const MatchRunnerConfig&, ArtifactSink* = nullptr);
    void advance_all(std::size_t rounds);
    void run_all();
    [[nodiscard]] MatchSession& match(std::size_t id);
    [[nodiscard]] const MatchSession& match(std::size_t id) const;
    [[nodiscard]] std::size_t size() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lisan_al_gaib::runner
