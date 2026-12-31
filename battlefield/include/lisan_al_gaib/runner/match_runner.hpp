#pragma once

#include "lisan_al_gaib/agent/actor.hpp"
#include "lisan_al_gaib/protocol/types.hpp"
#include "lisan_al_gaib/runner/artifact_sink.hpp"
#include "lisan_al_gaib/sim/config.hpp"
#include "lisan_al_gaib/sim/match_engine.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace lisan_al_gaib::runner {

struct MatchResult {
    int final_cycle = 0;
    int score_left = 0;
    int score_right = 0;
    std::uint64_t total_rounds = 0;
};

struct ActorRoster {
    // Canonical order: [0..10] = L01..L11, [11..21] = R01..R11
    std::array<agent::IPlayerActor*, protocol::kNumPlayers> players{};
    agent::ICoachActor* coach_left = nullptr;
    agent::ICoachActor* coach_right = nullptr;
};

struct MatchRunnerConfig {
    sim::MatchConfig sim_config;
    std::array<agent::PlayerActorConfig, protocol::kNumPlayers> player_configs{};
    agent::CoachActorConfig coach_left_config{};
    agent::CoachActorConfig coach_right_config{};
    bool reset_actors = true;

    // Builds the standard Profile E1 11v11 + 2 online coaches configuration.
    [[nodiscard]] static MatchRunnerConfig make_e1_default(
        std::int64_t seed,
        std::string_view server_overlay_text = {},
        std::string team_left = "HELIOS_L",
        std::string team_right = "HELIOS_R"
    );
};

// Single-threaded, pure C++20 closed-loop match orchestrator.
// Connects MatchEngine to 22 IPlayerActor + 2 ICoachActor instances directly via typed E1 events
// (zero networking, zero s-expression parsing, zero mutable globals).
class MatchRunner {
public:
    MatchRunner() = default;

    MatchResult run(
        const MatchRunnerConfig& config,
        const ActorRoster& roster,
        ArtifactSink* sink = nullptr
    );

    [[nodiscard]] const sim::MatchEngine& engine() const noexcept { return engine_; }

private:
    sim::MatchEngine engine_;
};

} // namespace lisan_al_gaib::runner
