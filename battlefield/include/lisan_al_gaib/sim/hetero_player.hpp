#pragma once

#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/sim/config.hpp"

#include <cstdint>
#include <vector>

namespace lisan_al_gaib::sim {

struct HeteroPlayer {
    int id = 0;
    double player_speed_max = 1.05;
    double stamina_inc_max = 45.0;
    double player_decay = 0.4;
    double inertia_moment = 5.0;
    double dash_power_rate = 0.006;
    double player_size = 0.3;
    double kickable_margin = 0.7;
    double kick_rand = 0.1;
    double extra_stamina = 50.0;
    double effort_max = 1.0;
    double effort_min = 0.6;

    // v14
    double kick_power_rate = 0.027;
    double foul_detect_probability = 0.5;
    double catchable_area_l_stretch = 1.0;

    // v18 observation params
    double unum_far_length = 20.0;
    double unum_too_far_length = 40.0;
    double team_far_length = 0.0;
    double team_too_far_length = 0.0;
    double player_max_observation_length = 0.0;
    double ball_vel_far_length = 20.0;
    double ball_vel_too_far_length = 40.0;
    double ball_max_observation_length = 0.0;
    double land_vel_far_length = 20.0;
    double land_vel_too_far_length = 40.0;
    double flag_max_observation_length = 0.0;

    // v19 Gaussian observation params
    double dist_noise_rate = 0.0125;
    double focus_dist_noise_rate = 0.0125;
    double land_dist_noise_rate = 0.00125;
    double land_focus_dist_noise_rate = 0.00125;

    [[nodiscard]] double kickable_area(double ball_size) const noexcept {
        return player_size + kickable_margin + ball_size;
    }

    [[nodiscard]] protocol::ObsPlayerType to_obs_player_type(int version = 18) const;
};

// Generates player_types (0 = default, 1..N-1 = randomized) using an isolated type RNG
// seeded strictly according to Profile E1 (effective hetero seed = player.random_seed >= 0 ? player.random_seed : seed).
[[nodiscard]] std::vector<HeteroPlayer> generate_player_types(
    const ServerParams& sp,
    const PlayerParams& pp,
    std::int32_t effective_seed
);

} // namespace lisan_al_gaib::sim
