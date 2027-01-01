#pragma once

#include "lisan_al_gaib/runner/match_runner.hpp"

#include <memory>
#include <mutex>

namespace lisan_al_gaib::agent {
class FormationSet;
struct KickTableData;
}

namespace lisan_al_gaib::runner {

// One synchronous match. Borrowed actors and an optional sink must remain
// exclusively available until destruction. Standalone calls are single-writer.
class MatchSession {
public:
    MatchSession(const MatchRunnerConfig&, const ActorRoster&, ArtifactSink* = nullptr);
    explicit MatchSession(const MatchRunnerConfig&, ArtifactSink* = nullptr);
    ~MatchSession();

    MatchSession(const MatchSession&) = delete;
    MatchSession& operator=(const MatchSession&) = delete;

    void reset(std::uint64_t seed);
    void step();
    void advance(std::size_t rounds);
    [[nodiscard]] bool finished() const;
    [[nodiscard]] std::uint64_t decision_round() const;
    [[nodiscard]] MatchResult result() const;

private:
    friend class MatchRunner;
    friend class MatchPool;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::mutex* pool_mutex_ = nullptr;

    MatchSession(const MatchRunnerConfig&, const ActorRoster&, ArtifactSink*, sim::MatchEngine&);
    MatchSession(const MatchRunnerConfig&, ArtifactSink*,
                 std::shared_ptr<const agent::FormationSet>,
                 std::shared_ptr<const agent::KickTableData>);
    [[nodiscard]] std::unique_lock<std::mutex> lock_if_pooled() const;
    [[nodiscard]] bool done() const noexcept;
    [[nodiscard]] ArtifactSink* capture() const noexcept;
    void advance_exclusive(std::size_t rounds);
};

} // namespace lisan_al_gaib::runner
