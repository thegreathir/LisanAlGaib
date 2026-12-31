#include "lisan_al_gaib/sim/hetero_player.hpp"

#include "lisan_al_gaib/sim/rng.hpp"

#include <cmath>
#include <stdexcept>

namespace lisan_al_gaib::sim {

namespace {

protocol::ParamEntry make_int_entry(std::string key, std::int64_t v) {
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::Int64, v};
}

protocol::ParamEntry make_double_entry(std::string key, double v) {
    const WireNumeric wn = to_wire_numeric(v);
    if (wn.tag == protocol::ParamTag::Int64) {
        return protocol::ParamEntry{std::move(key), protocol::ParamTag::Int64, wn.int_val};
    }
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::F64, wn.f64_val};
}

void set_default_params(HeteroPlayer& hp, const ServerParams& sp) {
    hp.player_speed_max = sp.player_speed_max;
    hp.stamina_inc_max = sp.stamina_inc_max;
    hp.player_decay = sp.player_decay;
    hp.inertia_moment = sp.inertia_moment;
    hp.dash_power_rate = sp.dash_power_rate;
    hp.player_size = sp.player_size;
    hp.kickable_margin = sp.kickable_margin;
    hp.kick_rand = sp.kick_rand;
    hp.extra_stamina = sp.extra_stamina;
    hp.effort_max = sp.effort_init;
    hp.effort_min = sp.effort_min;

    hp.kick_power_rate = sp.kick_power_rate;
    hp.foul_detect_probability = sp.foul_detect_probability;
    hp.catchable_area_l_stretch = 1.0;

    const double max_dist = std::sqrt(std::pow(kPitchLength, 2) + std::pow(kPitchWidth, 2));
    hp.unum_far_length = 20.0;
    hp.unum_too_far_length = 40.0;
    hp.team_far_length = max_dist;
    hp.team_too_far_length = max_dist;
    hp.player_max_observation_length = max_dist;
    hp.ball_vel_far_length = 20.0;
    hp.ball_vel_too_far_length = 40.0;
    hp.ball_max_observation_length = max_dist;
    hp.land_vel_far_length = 20.0;
    hp.land_vel_too_far_length = 40.0;
    hp.flag_max_observation_length = max_dist;

    hp.dist_noise_rate = sp.dist_noise_rate;
    hp.focus_dist_noise_rate = sp.focus_dist_noise_rate;
    hp.land_dist_noise_rate = sp.land_dist_noise_rate;
    hp.land_focus_dist_noise_rate = sp.land_focus_dist_noise_rate;
}

} // namespace

protocol::ObsPlayerType HeteroPlayer::to_obs_player_type(int version) const {
    protocol::ObsPlayerType out;
    auto& e = out.entries;
    e.reserve(30);

    e.push_back(make_int_entry("id", id));
    e.push_back(make_double_entry("player_speed_max", player_speed_max));
    e.push_back(make_double_entry("stamina_inc_max", stamina_inc_max));
    e.push_back(make_double_entry("player_decay", player_decay));
    e.push_back(make_double_entry("inertia_moment", inertia_moment));
    e.push_back(make_double_entry("dash_power_rate", dash_power_rate));
    e.push_back(make_double_entry("player_size", player_size));
    e.push_back(make_double_entry("kickable_margin", kickable_margin));
    e.push_back(make_double_entry("kick_rand", kick_rand));
    e.push_back(make_double_entry("extra_stamina", extra_stamina));
    e.push_back(make_double_entry("effort_max", effort_max));
    e.push_back(make_double_entry("effort_min", effort_min));

    if (version < 14) {
        return out;
    }

    e.push_back(make_double_entry("kick_power_rate", kick_power_rate));
    e.push_back(make_double_entry("foul_detect_probability", foul_detect_probability));
    e.push_back(make_double_entry("catchable_area_l_stretch", catchable_area_l_stretch));

    if (version < 18) {
        return out;
    }

    e.push_back(make_double_entry("unum_far_length", unum_far_length));
    e.push_back(make_double_entry("unum_too_far_length", unum_too_far_length));
    e.push_back(make_double_entry("team_far_length", team_far_length));
    e.push_back(make_double_entry("team_too_far_length", team_too_far_length));
    e.push_back(make_double_entry("player_max_observation_length", player_max_observation_length));
    e.push_back(make_double_entry("ball_vel_far_length", ball_vel_far_length));
    e.push_back(make_double_entry("ball_vel_too_far_length", ball_vel_too_far_length));
    e.push_back(make_double_entry("ball_max_observation_length", ball_max_observation_length));
    e.push_back(make_double_entry("flag_chg_far_length", land_vel_far_length));
    e.push_back(make_double_entry("flag_chg_too_far_length", land_vel_too_far_length));
    e.push_back(make_double_entry("flag_max_observation_length", flag_max_observation_length));

    if (version < 19) {
        return out;
    }

    e.push_back(make_double_entry("dist_noise_rate", dist_noise_rate));
    e.push_back(make_double_entry("focus_dist_noise_rate", focus_dist_noise_rate));
    e.push_back(make_double_entry("land_dist_noise_rate", land_dist_noise_rate));
    e.push_back(make_double_entry("land_focus_dist_noise_rate", land_focus_dist_noise_rate));

    return out;
}

std::vector<HeteroPlayer> generate_player_types(
    const ServerParams& sp,
    const PlayerParams& pp,
    std::int32_t effective_seed
) {
    if (effective_seed < 0) {
        throw std::invalid_argument("generate_player_types requires nonnegative effective_seed");
    }
    if (pp.player_types <= 0) {
        throw std::invalid_argument("player_types must be positive");
    }

    MatchRng type_rng(static_cast<std::uint32_t>(effective_seed));
    std::vector<HeteroPlayer> types;
    types.reserve(static_cast<std::size_t>(pp.player_types));

    // Type 0: default player
    {
        HeteroPlayer hp;
        hp.id = 0;
        set_default_params(hp, sp);
        types.push_back(hp);
    }

    constexpr int kMaxTrial = 1000;
    const double max_dist = std::sqrt(std::pow(kPitchLength, 2) + std::pow(kPitchWidth, 2));

    for (int id = 1; id < pp.player_types; ++id) {
        HeteroPlayer hp;
        hp.id = id;
        int trial = 0;
        while (++trial <= kMaxTrial) {
            double tmp_delta = type_rng.hetero_delta(pp.player_speed_max_delta_min, pp.player_speed_max_delta_max);
            hp.player_speed_max = sp.player_speed_max + tmp_delta;
            if (hp.player_speed_max <= 0.0) continue;
            hp.stamina_inc_max = sp.stamina_inc_max + tmp_delta * pp.stamina_inc_max_delta_factor;
            if (hp.stamina_inc_max <= 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.player_decay_delta_min, pp.player_decay_delta_max);
            hp.player_decay = sp.player_decay + tmp_delta;
            if (hp.player_decay <= 0.0) continue;
            hp.inertia_moment = sp.inertia_moment + tmp_delta * pp.inertia_moment_delta_factor;
            if (hp.inertia_moment < 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.dash_power_rate_delta_min, pp.dash_power_rate_delta_max);
            hp.dash_power_rate = sp.dash_power_rate + tmp_delta;
            if (hp.dash_power_rate <= 0.0) continue;
            hp.player_size = sp.player_size + tmp_delta * pp.player_size_delta_factor;
            if (hp.player_size <= 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.new_dash_power_rate_delta_min, pp.new_dash_power_rate_delta_max);
            hp.dash_power_rate = sp.dash_power_rate + tmp_delta;
            if (hp.dash_power_rate <= 0.0) continue;
            hp.stamina_inc_max = sp.stamina_inc_max + tmp_delta * pp.new_stamina_inc_max_delta_factor;
            if (hp.stamina_inc_max <= 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.kickable_margin_delta_min, pp.kickable_margin_delta_max);
            hp.kickable_margin = sp.kickable_margin + tmp_delta;
            if (hp.kickable_margin <= 0.0) continue;
            hp.kick_rand = sp.kick_rand + tmp_delta * pp.kick_rand_delta_factor;
            if (hp.kick_rand < 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.extra_stamina_delta_min, pp.extra_stamina_delta_max);
            hp.extra_stamina = sp.extra_stamina + tmp_delta;
            if (hp.extra_stamina < 0.0) continue;
            hp.effort_max = sp.effort_init + tmp_delta * pp.effort_max_delta_factor;
            hp.effort_min = sp.effort_min + tmp_delta * pp.effort_min_delta_factor;
            if (hp.effort_max <= 0.0) continue;
            if (hp.effort_min <= 0.0) continue;

            tmp_delta = type_rng.hetero_delta(pp.kick_power_rate_delta_min, pp.kick_power_rate_delta_max);
            hp.kick_power_rate = sp.kick_power_rate + tmp_delta;
            hp.foul_detect_probability = sp.foul_detect_probability + tmp_delta * pp.foul_detect_probability_delta_factor;

            tmp_delta = type_rng.hetero_delta(pp.catchable_area_l_stretch_min, pp.catchable_area_l_stretch_max);
            hp.catchable_area_l_stretch = tmp_delta;

            hp.unum_far_length = 20.0;
            hp.unum_too_far_length = 40.0;
            hp.team_far_length = max_dist;
            hp.team_too_far_length = max_dist;
            hp.player_max_observation_length = max_dist;
            hp.ball_vel_far_length = 20.0;
            hp.ball_vel_too_far_length = 40.0;
            hp.ball_max_observation_length = max_dist;
            hp.land_vel_far_length = 20.0;
            hp.land_vel_too_far_length = 40.0;
            hp.flag_max_observation_length = max_dist;

            hp.dist_noise_rate = sp.dist_noise_rate;
            hp.focus_dist_noise_rate = sp.focus_dist_noise_rate;
            hp.land_dist_noise_rate = sp.land_dist_noise_rate;
            hp.land_focus_dist_noise_rate = sp.land_focus_dist_noise_rate;

            const double real_speed_max =
                (sp.maxpower * hp.dash_power_rate * hp.effort_max) / (1.0 - hp.player_decay);
            if (sp.player_speed_max_min - kEps < real_speed_max &&
                real_speed_max < hp.player_speed_max + kEps) {
                break;
            }
        }
        if (trial > kMaxTrial) {
            set_default_params(hp, sp);
        }
        types.push_back(hp);
    }

    return types;
}

} // namespace lisan_al_gaib::sim
