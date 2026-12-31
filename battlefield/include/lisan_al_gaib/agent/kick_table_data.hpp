#pragma once

#include "lisan_al_gaib/agent/client_params.hpp"

#include <rcsc/geom/angle_deg.h>
#include <rcsc/geom/vector_2d.h>

#include <array>
#include <memory>
#include <vector>

namespace lisan_al_gaib::agent {

// Proven-immutable KickTable static state list & heuristic path tables.
// Computed once in memory per (ServerParam, PlayerParam) and shared across players.
struct KickTableData {
    static constexpr int kDestDirDivs = 72;
    static constexpr int kStateDivsNear = 12;
    static constexpr int kStateDivsMid = 15;
    static constexpr int kStateDivsFar = 20;
    static constexpr int kNumState = kStateDivsNear + kStateDivsMid + kStateDivsFar;
    static constexpr std::size_t kMaxTableSize = 1024;

    struct StateEntry {
        int index = -1;
        double dist = 0.0;
        rcsc::Vector2D pos{0.0, 0.0};
        double kick_rate = 0.0;
    };

    struct PathEntry {
        int origin = 0;
        int dest = 0;
        double max_speed = 0.0;
        double power = 1000.0;
    };

    double player_size = 0.0;
    double kickable_margin = 0.0;
    double ball_size = 0.0;
    double kickable_margin_delta_min = 0.0;
    double ball_speed_max = 0.0;
    double ball_accel_max = 0.0;
    double max_power = 0.0;
    double kick_power_rate = 0.0;

    std::vector<StateEntry> state_list;
    std::array<std::vector<PathEntry>, kDestDirDivs> tables;

    [[nodiscard]] bool matches(
        const AgentServerParams& sp,
        const AgentPlayerParams& pp
    ) const noexcept;

    [[nodiscard]] static std::shared_ptr<const KickTableData> create(
        const AgentServerParams& sp,
        const AgentPlayerParams& pp
    );

    [[nodiscard]] static rcsc::Vector2D calc_max_velocity(
        const rcsc::AngleDeg& target_angle,
        double krate,
        const rcsc::Vector2D& ball_vel,
        const AgentServerParams& sp
    );
};

} // namespace lisan_al_gaib::agent
