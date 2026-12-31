#include "lisan_al_gaib/agent/client_params.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lisan_al_gaib::agent {

namespace {

double param_as_double(const protocol::ParamEntry& e) noexcept {
    if (const auto* d = std::get_if<double>(&e.value)) return *d;
    if (const auto* i = std::get_if<std::int64_t>(&e.value)) return static_cast<double>(*i);
    if (const auto* b = std::get_if<bool>(&e.value)) return *b ? 1.0 : 0.0;
    return 0.0;
}

int param_as_int(const protocol::ParamEntry& e) noexcept {
    if (const auto* i = std::get_if<std::int64_t>(&e.value)) return static_cast<int>(*i);
    if (const auto* d = std::get_if<double>(&e.value)) return static_cast<int>(*d);
    if (const auto* b = std::get_if<bool>(&e.value)) return *b ? 1 : 0;
    return 0;
}

bool param_as_bool(const protocol::ParamEntry& e) noexcept {
    if (const auto* b = std::get_if<bool>(&e.value)) return *b;
    if (const auto* i = std::get_if<std::int64_t>(&e.value)) return *i != 0;
    if (const auto* d = std::get_if<double>(&e.value)) return *d != 0.0;
    return false;
}

} // namespace

void AgentServerParams::apply(const protocol::ObsServerParam& obs) {
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "goal_width") goal_width = param_as_double(e);
        else if (k == "inertia_moment") inertia_moment = param_as_double(e);
        else if (k == "player_size") player_size = param_as_double(e);
        else if (k == "player_decay") player_decay = param_as_double(e);
        else if (k == "player_rand") player_rand = param_as_double(e);
        else if (k == "player_weight") player_weight = param_as_double(e);
        else if (k == "player_speed_max") player_speed_max = param_as_double(e);
        else if (k == "player_accel_max") player_accel_max = param_as_double(e);
        else if (k == "stamina_max") stamina_max = param_as_double(e);
        else if (k == "stamina_inc_max") stamina_inc_max = param_as_double(e);
        else if (k == "recover_init") recover_init = param_as_double(e);
        else if (k == "recover_dec_thr") recover_dec_thr = param_as_double(e);
        else if (k == "recover_min") recover_min = param_as_double(e);
        else if (k == "recover_dec") recover_dec = param_as_double(e);
        else if (k == "effort_init") effort_init = param_as_double(e);
        else if (k == "effort_dec_thr") effort_dec_thr = param_as_double(e);
        else if (k == "effort_min") effort_min = param_as_double(e);
        else if (k == "effort_dec") effort_dec = param_as_double(e);
        else if (k == "effort_inc_thr") effort_inc_thr = param_as_double(e);
        else if (k == "effort_inc") effort_inc = param_as_double(e);
        else if (k == "kick_rand") kick_rand = param_as_double(e);
        else if (k == "ball_size") ball_size = param_as_double(e);
        else if (k == "ball_decay") ball_decay = param_as_double(e);
        else if (k == "ball_rand") ball_rand = param_as_double(e);
        else if (k == "ball_weight") ball_weight = param_as_double(e);
        else if (k == "ball_speed_max") ball_speed_max = param_as_double(e);
        else if (k == "ball_accel_max") ball_accel_max = param_as_double(e);
        else if (k == "dash_power_rate") dash_power_rate = param_as_double(e);
        else if (k == "kick_power_rate") kick_power_rate = param_as_double(e);
        else if (k == "kickable_margin") kickable_margin = param_as_double(e);
        else if (k == "catch_probability") catch_probability = param_as_double(e);
        else if (k == "catchable_area_l") catchable_area_l = param_as_double(e);
        else if (k == "catchable_area_w") catchable_area_w = param_as_double(e);
        else if (k == "catch_ban_cycle") catch_ban_cycle = param_as_int(e);
        else if (k == "max_catch_angle") max_catch_angle = param_as_double(e);
        else if (k == "min_catch_angle") min_catch_angle = param_as_double(e);
        else if (k == "maxpower") max_power = param_as_double(e);
        else if (k == "minpower") min_power = param_as_double(e);
        else if (k == "maxmoment") max_moment = param_as_double(e);
        else if (k == "minmoment") min_moment = param_as_double(e);
        else if (k == "maxneckmoment") max_neck_moment = param_as_double(e);
        else if (k == "minneckmoment") min_neck_moment = param_as_double(e);
        else if (k == "maxneckang") max_neck_angle = param_as_double(e);
        else if (k == "minneckang") min_neck_angle = param_as_double(e);
        else if (k == "visible_angle") visible_angle = param_as_double(e);
        else if (k == "visible_distance") visible_distance = param_as_double(e);
        else if (k == "audio_cut_dist") audio_cut_dist = param_as_double(e);
        else if (k == "quantize_step") quantize_step = param_as_double(e);
        else if (k == "quantize_step_l") quantize_step_l = param_as_double(e);
        else if (k == "half_time") half_time = param_as_int(e);
        else if (k == "extra_half_time") extra_half_time = param_as_int(e);
        else if (k == "simulator_step") simulator_step = param_as_int(e);
        else if (k == "sense_body_step") sense_body_step = param_as_int(e);
        else if (k == "send_step") send_step = param_as_int(e);
        else if (k == "nr_normal_halfs") nr_normal_halfs = param_as_int(e);
        else if (k == "nr_extra_halfs") nr_extra_halfs = param_as_int(e);
        else if (k == "synch_mode") synch_mode = param_as_bool(e);
        else if (k == "slow_down_factor") slow_down_factor = param_as_int(e);
        else if (k == "say_msg_size") say_msg_size = param_as_int(e);
        else if (k == "hear_max") hear_max = param_as_int(e);
        else if (k == "hear_inc") hear_inc = param_as_int(e);
        else if (k == "hear_decay") hear_decay = param_as_int(e);
        else if (k == "say_coach_cnt_max") say_coach_cnt_max = param_as_int(e);
        else if (k == "say_coach_msg_size") say_coach_msg_size = param_as_int(e);
        else if (k == "freeform_wait_period") freeform_wait_period = param_as_int(e);
        else if (k == "freeform_send_period") freeform_send_period = param_as_int(e);
        else if (k == "clang_win_size") clang_win_size = param_as_int(e);
        else if (k == "clang_define_win") clang_define_win = param_as_int(e);
        else if (k == "clang_meta_win") clang_meta_win = param_as_int(e);
        else if (k == "clang_advice_win") clang_advice_win = param_as_int(e);
        else if (k == "clang_info_win") clang_info_win = param_as_int(e);
        else if (k == "clang_del_win") clang_del_win = param_as_int(e);
        else if (k == "clang_rule_win") clang_rule_win = param_as_int(e);
        else if (k == "tackle_dist") tackle_dist = param_as_double(e);
        else if (k == "tackle_back_dist") tackle_back_dist = param_as_double(e);
        else if (k == "tackle_width") tackle_width = param_as_double(e);
        else if (k == "tackle_exponent") tackle_exponent = param_as_double(e);
        else if (k == "tackle_cycles") tackle_cycles = param_as_int(e);
        else if (k == "tackle_power_rate") tackle_power_rate = param_as_double(e);
        else if (k == "max_tackle_power") max_tackle_power = param_as_double(e);
        else if (k == "max_back_tackle_power") max_back_tackle_power = param_as_double(e);
        else if (k == "tackle_rand_factor") tackle_rand_factor = param_as_double(e);
        else if (k == "foul_detect_probability") foul_detect_probability = param_as_double(e);
        else if (k == "foul_exponent") foul_exponent = param_as_double(e);
        else if (k == "foul_cycles") foul_cycles = param_as_int(e);
        else if (k == "stamina_capacity") stamina_capacity = param_as_double(e);
        else if (k == "max_dash_angle") max_dash_angle = param_as_double(e);
        else if (k == "min_dash_angle") min_dash_angle = param_as_double(e);
        else if (k == "dash_angle_step") dash_angle_step = param_as_double(e);
        else if (k == "side_dash_rate") side_dash_rate = param_as_double(e);
        else if (k == "back_dash_rate") back_dash_rate = param_as_double(e);
        else if (k == "max_dash_power") max_dash_power = param_as_double(e);
        else if (k == "min_dash_power") min_dash_power = param_as_double(e);
        else if (k == "extra_stamina") extra_stamina = param_as_double(e);
        else if (k == "player_speed_max_min") player_speed_max_min = param_as_double(e);
        else if (k == "offside_active_area_size") offside_active_area_size = param_as_double(e);
        else if (k == "offside_kick_margin") offside_kick_margin = param_as_double(e);
        else if (k == "goalie_max_moves") goalie_max_moves = param_as_double(e);
        else if (k == "drop_ball_time") drop_ball_time = param_as_int(e);
        else if (k == "stop_ball_eps") stop_ball_eps = param_as_double(e);
        else if (k == "dist_noise_rate") dist_noise_rate = param_as_double(e);
        else if (k == "focus_dist_noise_rate") focus_dist_noise_rate = param_as_double(e);
        else if (k == "land_dist_noise_rate") land_dist_noise_rate = param_as_double(e);
        else if (k == "land_focus_dist_noise_rate") land_focus_dist_noise_rate = param_as_double(e);
        else if (k == "max_focus_point_dist") max_focus_point_dist = param_as_double(e);
        else if (k == "max_focus_point_angle") max_focus_point_angle = param_as_double(e);
    }
}

void AgentPlayerParams::apply(const protocol::ObsPlayerParam& obs) {
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "player_types") player_types = param_as_int(e);
        else if (k == "subs_max") subs_max = param_as_int(e);
        else if (k == "pt_max") pt_max = param_as_int(e);
        else if (k == "allow_mult_default_type") allow_mult_default_type = param_as_bool(e);
        else if (k == "player_speed_max_delta_min") player_speed_max_delta_min = param_as_double(e);
        else if (k == "player_speed_max_delta_max") player_speed_max_delta_max = param_as_double(e);
        else if (k == "stamina_inc_max_delta_factor") stamina_inc_max_delta_factor = param_as_double(e);
        else if (k == "player_decay_delta_min") player_decay_delta_min = param_as_double(e);
        else if (k == "player_decay_delta_max") player_decay_delta_max = param_as_double(e);
        else if (k == "inertia_moment_delta_factor") inertia_moment_delta_factor = param_as_double(e);
        else if (k == "dash_power_rate_delta_min") dash_power_rate_delta_min = param_as_double(e);
        else if (k == "dash_power_rate_delta_max") dash_power_rate_delta_max = param_as_double(e);
        else if (k == "player_size_delta_factor") player_size_delta_factor = param_as_double(e);
        else if (k == "kickable_margin_delta_min") kickable_margin_delta_min = param_as_double(e);
        else if (k == "kickable_margin_delta_max") kickable_margin_delta_max = param_as_double(e);
        else if (k == "kick_rand_delta_factor") kick_rand_delta_factor = param_as_double(e);
        else if (k == "extra_stamina_delta_min") extra_stamina_delta_min = param_as_double(e);
        else if (k == "extra_stamina_delta_max") extra_stamina_delta_max = param_as_double(e);
        else if (k == "effort_max_delta_factor") effort_max_delta_factor = param_as_double(e);
        else if (k == "effort_min_delta_factor") effort_min_delta_factor = param_as_double(e);
        else if (k == "new_dash_power_rate_delta_min") new_dash_power_rate_delta_min = param_as_double(e);
        else if (k == "new_dash_power_rate_delta_max") new_dash_power_rate_delta_max = param_as_double(e);
        else if (k == "new_stamina_inc_max_delta_factor") new_stamina_inc_max_delta_factor = param_as_double(e);
        else if (k == "kick_power_rate_delta_min") kick_power_rate_delta_min = param_as_double(e);
        else if (k == "kick_power_rate_delta_max") kick_power_rate_delta_max = param_as_double(e);
        else if (k == "foul_detect_probability_delta_factor") foul_detect_probability_delta_factor = param_as_double(e);
        else if (k == "catchable_area_l_stretch_min") catchable_area_l_stretch_min = param_as_double(e);
        else if (k == "catchable_area_l_stretch_max") catchable_area_l_stretch_max = param_as_double(e);
    }
}

void AgentStaminaModel::init(const AgentPlayerType& pt, const AgentServerParams& sp) noexcept {
    stamina = sp.stamina_max;
    effort = pt.effort_max;
    recovery = sp.recover_init;
    capacity = sp.stamina_capacity;
}

void AgentStaminaModel::simulate_wait(const AgentPlayerType& pt, const AgentServerParams& sp) noexcept {
    if (stamina <= sp.recover_dec_thr_value()) {
        if (recovery > sp.recover_min) {
            recovery -= sp.recover_dec;
            recovery = std::max(recovery, sp.recover_min);
        }
    }

    if (stamina <= sp.effort_dec_thr_value()) {
        if (effort > pt.effort_min) {
            effort -= sp.effort_dec;
            effort = std::max(effort, pt.effort_min);
        }
    } else if (stamina >= sp.effort_inc_thr_value()) {
        if (effort < pt.effort_max) {
            effort += sp.effort_inc;
            effort = std::min(effort, pt.effort_max);
        }
    }

    const double stamina_inc = std::min(pt.stamina_inc_max * recovery, sp.stamina_max - stamina);
    if (sp.stamina_capacity >= 0.0) {
        stamina += std::min(stamina_inc, capacity);
        capacity -= stamina_inc;
        capacity = std::max(0.0, capacity);
    } else {
        stamina += stamina_inc;
    }
    stamina = std::min(stamina, sp.stamina_max);
}

void AgentStaminaModel::simulate_dash(
    const AgentPlayerType& pt,
    const AgentServerParams& sp,
    double dash_power
) noexcept {
    stamina -= (dash_power >= 0.0 ? dash_power : dash_power * -2.0);
    stamina = std::max(0.0, stamina);
    simulate_wait(pt, sp);
}

void AgentPlayerType::set_default(const AgentServerParams& sp) {
    player_speed_max = sp.player_speed_max;
    stamina_inc_max = sp.stamina_inc_max;
    player_decay = sp.player_decay;
    inertia_moment = sp.inertia_moment;
    dash_power_rate = sp.dash_power_rate;
    player_size = sp.player_size;
    kickable_margin = sp.kickable_margin;
    kick_rand = sp.kick_rand;
    extra_stamina = sp.extra_stamina;
    effort_max = sp.effort_init;
    effort_min = sp.effort_min;
    kick_power_rate = sp.kick_power_rate;
    foul_detect_probability = sp.foul_detect_probability;
    catchable_area_l_stretch = 1.0;

    const double max_dist = std::sqrt(
        std::pow(AgentServerParams::kDefaultPitchLength, 2)
        + std::pow(AgentServerParams::kDefaultPitchWidth, 2)
    );
    unum_far_length = 20.0;
    unum_too_far_length = 40.0;
    team_far_length = max_dist;
    team_too_far_length = max_dist;
    player_max_observation_length = max_dist;
    ball_vel_far_length = 20.0;
    ball_vel_too_far_length = 40.0;
    ball_max_observation_length = max_dist;
    flag_chg_far_length = 20.0;
    flag_chg_too_far_length = 40.0;
    flag_max_observation_length = max_dist;

    dist_noise_rate = sp.dist_noise_rate;
    focus_dist_noise_rate = sp.focus_dist_noise_rate;
    land_dist_noise_rate = sp.land_dist_noise_rate;
    land_focus_dist_noise_rate = sp.land_focus_dist_noise_rate;
}

void AgentPlayerType::apply(const protocol::ObsPlayerType& obs, const AgentServerParams& sp) {
    id = kHeteroUnknown;
    set_default(sp);
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "id") id = param_as_int(e);
        else if (k == "player_speed_max") player_speed_max = param_as_double(e);
        else if (k == "stamina_inc_max") stamina_inc_max = param_as_double(e);
        else if (k == "player_decay") player_decay = param_as_double(e);
        else if (k == "inertia_moment") inertia_moment = param_as_double(e);
        else if (k == "dash_power_rate") dash_power_rate = param_as_double(e);
        else if (k == "player_size") player_size = param_as_double(e);
        else if (k == "kickable_margin") kickable_margin = param_as_double(e);
        else if (k == "kick_rand") kick_rand = param_as_double(e);
        else if (k == "extra_stamina") extra_stamina = param_as_double(e);
        else if (k == "effort_max") effort_max = param_as_double(e);
        else if (k == "effort_min") effort_min = param_as_double(e);
        else if (k == "kick_power_rate") kick_power_rate = param_as_double(e);
        else if (k == "foul_detect_probability") foul_detect_probability = param_as_double(e);
        else if (k == "catchable_area_l_stretch") catchable_area_l_stretch = param_as_double(e);
        else if (k == "unum_far_length") unum_far_length = param_as_double(e);
        else if (k == "unum_too_far_length") unum_too_far_length = param_as_double(e);
        else if (k == "team_far_length") team_far_length = param_as_double(e);
        else if (k == "team_too_far_length") team_too_far_length = param_as_double(e);
        else if (k == "player_max_observation_length") player_max_observation_length = param_as_double(e);
        else if (k == "ball_vel_far_length") ball_vel_far_length = param_as_double(e);
        else if (k == "ball_vel_too_far_length") ball_vel_too_far_length = param_as_double(e);
        else if (k == "ball_max_observation_length") ball_max_observation_length = param_as_double(e);
        else if (k == "flag_chg_far_length") flag_chg_far_length = param_as_double(e);
        else if (k == "flag_chg_too_far_length") flag_chg_too_far_length = param_as_double(e);
        else if (k == "flag_max_observation_length") flag_max_observation_length = param_as_double(e);
        else if (k == "dist_noise_rate") dist_noise_rate = param_as_double(e);
        else if (k == "focus_dist_noise_rate") focus_dist_noise_rate = param_as_double(e);
        else if (k == "land_dist_noise_rate") land_dist_noise_rate = param_as_double(e);
        else if (k == "land_focus_dist_noise_rate") land_focus_dist_noise_rate = param_as_double(e);
    }
    init_additional_params(sp);
}

void AgentPlayerType::init_additional_params(const AgentServerParams& sp) {
    kickable_area = player_size + kickable_margin + sp.ball_size;

    const double catch_length_min_x = reliable_catch_length(sp);
    const double catch_length_max_x = max_catch_length(sp);
    const double catch_half_width2 = std::pow(sp.catchable_area_w / 2.0, 2);

    reliable_catchable_dist = std::sqrt(std::pow(catch_length_min_x, 2) + catch_half_width2);
    max_catchable_dist = std::sqrt(std::pow(catch_length_max_x, 2) + catch_half_width2);

    double accel = sp.max_dash_power * dash_power_rate * effort_max;
    real_speed_max = accel / (1.0 - player_decay);
    if (real_speed_max > player_speed_max) {
        real_speed_max = player_speed_max;
    }

    player_speed_max2 = player_speed_max * player_speed_max;
    real_speed_max2 = real_speed_max * real_speed_max;

    double speed = 0.0;
    double dash_power = sp.max_dash_power;
    AgentStaminaModel stamina_model;
    stamina_model.init(*this, sp);

    double reach_dist = 0.0;
    cycles_to_reach_max_speed = -1;
    dash_distance_table.clear();
    dash_distance_table.reserve(50);

    for (int counter = 1; counter <= 50; ++counter) {
        if (speed + accel > player_speed_max) {
            accel = player_speed_max - speed;
            dash_power = std::min(
                sp.max_dash_power,
                accel / (dash_power_rate * stamina_model.effort)
            );
        }

        speed += accel;
        reach_dist += speed;
        dash_distance_table.push_back(reach_dist);

        if (cycles_to_reach_max_speed < 0 && speed >= real_speed_max - 0.01) {
            cycles_to_reach_max_speed = counter;
        }

        speed *= player_decay;
        stamina_model.simulate_dash(*this, sp, dash_power);

        if (stamina_model.stamina <= 0.0) {
            break;
        }
    }
}

int AgentPlayerType::cycles_to_reach_distance(double dash_dist) const {
    if (dash_dist <= 0.001) {
        return 0;
    }
    const auto it = std::lower_bound(
        dash_distance_table.begin(),
        dash_distance_table.end(),
        dash_dist - 0.001
    );
    if (it != dash_distance_table.end()) {
        return static_cast<int>(std::distance(dash_distance_table.begin(), it)) + 1;
    }
    const double rest_dist = dash_dist - dash_distance_table.back();
    int cycle = static_cast<int>(dash_distance_table.size());
    cycle += static_cast<int>(std::ceil(rest_dist / real_speed_max));
    return cycle;
}

void AgentPlayerTypeSet::reset_default_type(const AgentServerParams& sp) {
    types_.clear();
    default_type_.id = kHeteroDefault;
    default_type_.set_default(sp);
    default_type_.init_additional_params(sp);

    dummy_type_ = default_type_;
    dummy_type_.id = kHeteroUnknown;

    types_[kHeteroDefault] = default_type_;
}

void AgentPlayerTypeSet::insert(const AgentPlayerType& pt, const AgentPlayerParams& pp) {
    types_[pt.id] = pt;
    if (static_cast<int>(types_.size()) == pp.player_types) {
        create_dummy_type();
    }
}

void AgentPlayerTypeSet::create_dummy_type() {
    for (const auto& [id, elem] : types_) {
        if (elem.real_speed_max > dummy_type_.real_speed_max) {
            dummy_type_ = elem;
            dummy_type_.id = kHeteroUnknown;
        } else if (std::fabs(elem.real_speed_max - dummy_type_.real_speed_max) < 0.01
                   && elem.cycles_to_reach_max_speed < dummy_type_.cycles_to_reach_max_speed) {
            dummy_type_ = elem;
            dummy_type_.id = kHeteroUnknown;
        }
    }
}

const AgentPlayerType* AgentPlayerTypeSet::get(int id) const noexcept {
    if (id == kHeteroUnknown) {
        return &dummy_type_;
    }
    const auto it = types_.find(id);
    if (it != types_.end()) {
        return &it->second;
    }
    return nullptr;
}

std::pair<AgentGameMode::Type, SideId> AgentGameMode::parse(std::string_view mode_str) {
    if (mode_str == "before_kick_off") return {Type::BeforeKickOff, SideId::Neutral};
    if (mode_str == "time_over") return {Type::TimeOver, SideId::Neutral};
    if (mode_str == "play_on") return {Type::PlayOn, SideId::Neutral};
    if (mode_str == "kick_off_l") return {Type::KickOff_, SideId::Left};
    if (mode_str == "kick_off_r") return {Type::KickOff_, SideId::Right};
    if (mode_str == "kick_in_l") return {Type::KickIn_, SideId::Left};
    if (mode_str == "kick_in_r") return {Type::KickIn_, SideId::Right};
    if (mode_str == "free_kick_l") return {Type::FreeKick_, SideId::Left};
    if (mode_str == "free_kick_r") return {Type::FreeKick_, SideId::Right};
    if (mode_str == "corner_kick_l") return {Type::CornerKick_, SideId::Left};
    if (mode_str == "corner_kick_r") return {Type::CornerKick_, SideId::Right};
    if (mode_str == "goal_kick_l") return {Type::GoalKick_, SideId::Left};
    if (mode_str == "goal_kick_r") return {Type::GoalKick_, SideId::Right};
    if (mode_str == "drop_ball") return {Type::PlayOn, SideId::Neutral};
    if (mode_str == "offside_l") return {Type::OffSide_, SideId::Left};
    if (mode_str == "offside_r") return {Type::OffSide_, SideId::Right};
    if (mode_str == "penalty_kick_l") return {Type::PenaltyKick_, SideId::Left};
    if (mode_str == "penalty_kick_r") return {Type::PenaltyKick_, SideId::Right};
    if (mode_str == "first_half_over") return {Type::FirstHalfOver, SideId::Neutral};
    if (mode_str == "pause") return {Type::Pause, SideId::Neutral};
    if (mode_str == "human_judge") return {Type::Human, SideId::Neutral};
    if (mode_str == "foul_charge_l") return {Type::FoulCharge_, SideId::Left};
    if (mode_str == "foul_charge_r") return {Type::FoulCharge_, SideId::Right};
    if (mode_str == "foul_push_l") return {Type::FoulPush_, SideId::Left};
    if (mode_str == "foul_push_r") return {Type::FoulPush_, SideId::Right};
    if (mode_str == "foul_multiple_attack_l") return {Type::FoulMultipleAttacker_, SideId::Left};
    if (mode_str == "foul_multiple_attack_r") return {Type::FoulMultipleAttacker_, SideId::Right};
    if (mode_str == "foul_ballout_l") return {Type::FoulBallOut_, SideId::Left};
    if (mode_str == "foul_ballout_r") return {Type::FoulBallOut_, SideId::Right};
    if (mode_str == "back_pass_l") return {Type::BackPass_, SideId::Left};
    if (mode_str == "back_pass_r") return {Type::BackPass_, SideId::Right};
    if (mode_str == "free_kick_fault_l") return {Type::FreeKickFault_, SideId::Left};
    if (mode_str == "free_kick_fault_r") return {Type::FreeKickFault_, SideId::Right};
    if (mode_str == "catch_fault_l") return {Type::CatchFault_, SideId::Left};
    if (mode_str == "catch_fault_r") return {Type::CatchFault_, SideId::Right};
    if (mode_str == "indirect_free_kick_l") return {Type::IndFreeKick_, SideId::Left};
    if (mode_str == "indirect_free_kick_r") return {Type::IndFreeKick_, SideId::Right};
    if (mode_str == "penalty_setup_l") return {Type::PenaltySetup_, SideId::Left};
    if (mode_str == "penalty_setup_r") return {Type::PenaltySetup_, SideId::Right};
    if (mode_str == "penalty_ready_l") return {Type::PenaltyReady_, SideId::Left};
    if (mode_str == "penalty_ready_r") return {Type::PenaltyReady_, SideId::Right};
    if (mode_str == "penalty_taken_l") return {Type::PenaltyTaken_, SideId::Left};
    if (mode_str == "penalty_taken_r") return {Type::PenaltyTaken_, SideId::Right};
    if (mode_str == "penalty_miss_l") return {Type::PenaltyMiss_, SideId::Left};
    if (mode_str == "penalty_miss_r") return {Type::PenaltyMiss_, SideId::Right};
    if (mode_str == "penalty_score_l") return {Type::PenaltyScore_, SideId::Left};
    if (mode_str == "penalty_score_r") return {Type::PenaltyScore_, SideId::Right};
    if (mode_str == "illegal_defense_l") return {Type::IllegalDefense_, SideId::Left};
    if (mode_str == "illegal_defense_r") return {Type::IllegalDefense_, SideId::Right};
    if (mode_str == "half_time") return {Type::FirstHalfOver, SideId::Neutral};
    if (mode_str == "time_extended") return {Type::ExtendHalf, SideId::Neutral};
    if (mode_str == "time_up_without_a_team") return {Type::TimeOver, SideId::Neutral};
    if (mode_str == "time_up") return {Type::TimeOver, SideId::Neutral};
    if (mode_str == "foul_l") return {Type::FreeKick_, SideId::Right};
    if (mode_str == "foul_r") return {Type::FreeKick_, SideId::Left};
    if (mode_str == "goalie_catch_ball_l") return {Type::GoalieCatch_, SideId::Left};
    if (mode_str == "goalie_catch_ball_r") return {Type::GoalieCatch_, SideId::Right};
    if (mode_str == "penalty_onfield_l") return {Type::PenaltyOnfield_, SideId::Left};
    if (mode_str == "penalty_onfield_r") return {Type::PenaltyOnfield_, SideId::Right};
    if (mode_str == "penalty_foul_l") return {Type::PenaltyFoul_, SideId::Left};
    if (mode_str == "penalty_foul_r") return {Type::PenaltyFoul_, SideId::Right};
    if (mode_str == "penalty_winner_l") return {Type::TimeOver, SideId::Neutral};
    if (mode_str == "penalty_winner_r") return {Type::TimeOver, SideId::Neutral};
    if (mode_str == "penalty_draw") return {Type::TimeOver, SideId::Neutral};

    if (mode_str.starts_with("goal_l")) {
        int score = 0;
        if (std::sscanf(std::string(mode_str).c_str(), "goal_l_%d", &score) == 1) {
            score_left_ = score;
        }
        return {Type::AfterGoal_, SideId::Left};
    }
    if (mode_str.starts_with("goal_r")) {
        int score = 0;
        if (std::sscanf(std::string(mode_str).c_str(), "goal_r_%d", &score) == 1) {
            score_right_ = score;
        }
        return {Type::AfterGoal_, SideId::Right};
    }
    return {Type::ModeMax, SideId::Neutral};
}

bool AgentGameMode::update(std::string_view mode_str, const GameTime& current) {
    const auto mode_pair = parse(mode_str);
    if (mode_pair.first == Type::ModeMax) {
        return false;
    }

    if (type_ == Type::GoalieCatch_
        && mode_pair.first == Type::FreeKick_
        && side_ == mode_pair.second
        && time_ == current) {
        // keep goalie catch mode
    } else {
        type_ = mode_pair.first;
        side_ = mode_pair.second;
    }
    time_ = current;
    return true;
}

bool AgentGameMode::is_server_cycle_stopped_mode() const noexcept {
    switch (type_) {
        case Type::BeforeKickOff:
        case Type::AfterGoal_:
        case Type::OffSide_:
        case Type::FoulCharge_:
        case Type::FoulPush_:
        case Type::FreeKickFault_:
        case Type::BackPass_:
        case Type::CatchFault_:
        case Type::IllegalDefense_:
            return true;
        default:
            return false;
    }
}

bool AgentGameMode::is_penalty_kick_mode() const noexcept {
    switch (type_) {
        case Type::PenaltySetup_:
        case Type::PenaltyReady_:
        case Type::PenaltyTaken_:
        case Type::PenaltyMiss_:
        case Type::PenaltyScore_:
        case Type::PenaltyOnfield_:
        case Type::PenaltyFoul_:
            return true;
        default:
            return false;
    }
}

bool AgentGameMode::is_teams_set_play(SideId team_side) const noexcept {
    switch (type_) {
        case Type::KickOff_:
        case Type::KickIn_:
        case Type::CornerKick_:
        case Type::GoalKick_:
        case Type::FreeKick_:
        case Type::GoalieCatch_:
        case Type::IndFreeKick_:
            return team_side == side_;
        case Type::OffSide_:
        case Type::FoulCharge_:
        case Type::FoulPush_:
        case Type::FreeKickFault_:
        case Type::BackPass_:
        case Type::CatchFault_:
        case Type::IllegalDefense_:
            return team_side != side_;
        default:
            return false;
    }
}

int AgentGameMode::server_play_mode_id() const noexcept {
    // Matches rcsc::PlayMode enum ordering in rcsc/types.h
    switch (type_) {
        case Type::BeforeKickOff: return 1;
        case Type::TimeOver: return 2;
        case Type::PlayOn: return 3;
        case Type::KickOff_: return side_ == SideId::Left ? 4 : 5;
        case Type::KickIn_: return side_ == SideId::Left ? 6 : 7;
        case Type::FreeKick_: return side_ == SideId::Left ? 8 : 9;
        case Type::CornerKick_: return side_ == SideId::Left ? 10 : 11;
        case Type::GoalKick_: return side_ == SideId::Left ? 12 : 13;
        case Type::AfterGoal_: return side_ == SideId::Left ? 14 : 15;
        case Type::OffSide_: return side_ == SideId::Left ? 17 : 18;
        case Type::PenaltyKick_: return side_ == SideId::Left ? 19 : 20;
        case Type::FirstHalfOver: return 21;
        case Type::Pause: return 22;
        case Type::Human: return 23;
        case Type::FoulCharge_: return side_ == SideId::Left ? 24 : 25;
        case Type::FoulPush_: return side_ == SideId::Left ? 26 : 27;
        case Type::FoulMultipleAttacker_: return side_ == SideId::Left ? 28 : 29;
        case Type::FoulBallOut_: return side_ == SideId::Left ? 30 : 31;
        case Type::BackPass_: return side_ == SideId::Left ? 32 : 33;
        case Type::FreeKickFault_: return side_ == SideId::Left ? 34 : 35;
        case Type::CatchFault_: return side_ == SideId::Left ? 36 : 37;
        case Type::IndFreeKick_: return side_ == SideId::Left ? 38 : 39;
        case Type::PenaltySetup_: return side_ == SideId::Left ? 40 : 41;
        case Type::PenaltyReady_: return side_ == SideId::Left ? 42 : 43;
        case Type::PenaltyTaken_: return side_ == SideId::Left ? 44 : 45;
        case Type::PenaltyMiss_: return side_ == SideId::Left ? 46 : 47;
        case Type::PenaltyScore_: return side_ == SideId::Left ? 48 : 49;
        case Type::IllegalDefense_: return side_ == SideId::Left ? 50 : 51;
        case Type::GoalieCatch_: return side_ == SideId::Left ? 8 : 9;
        default: return 0;
    }
}

AgentAudioCodec::AgentAudioCodec() {
    create_map(0);
}

void AgentAudioCodec::create_map(int shift) {
    char_set_ =
        "abcdefghijklmnopqrstuvwxyz"
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        " ().+-*/?<>_"
        "0123456789";

    const int char_size = static_cast<int>(char_set_.size());
    int_to_char_.assign(static_cast<std::size_t>(char_size), '0');
    char_to_int_.clear();

    int shift_val = shift < 0 ? -shift : shift;
    for (int i = 0; i < char_size; ++i) {
        const int ch_i = (i + shift_val) % char_size;
        const char ch = char_set_[static_cast<std::size_t>(ch_i)];
        char_to_int_[ch] = i;
        int_to_char_[static_cast<std::size_t>(i)] = ch;
    }
}

bool AgentAudioCodec::decode_str_to_int64(std::string_view from, std::int64_t* to) const {
    if (from.empty()) return false;
    std::int64_t rval = 0;
    int digit_count = static_cast<int>(from.size()) - 1;
    const int char_size = static_cast<int>(char_set_.size());

    for (char ch : from) {
        const auto it = char_to_int_.find(ch);
        if (it == char_to_int_.end()) return false;
        rval += static_cast<std::int64_t>(it->second)
              * static_cast<std::int64_t>(std::pow(static_cast<double>(char_size), digit_count));
        --digit_count;
    }
    if (to) *to = rval;
    return true;
}

double AgentAudioCodec::decode_char_to_percentage(char ch) const {
    const auto it = char_to_int_.find(ch);
    if (it == char_to_int_.end()) return kErrorValue;
    const int char_size = static_cast<int>(char_set_.size());
    return static_cast<double>(it->second) / static_cast<double>(char_size - 1);
}

bool AgentAudioCodec::bit18_to_pos(std::int32_t bit18, rcsc::Vector2D* pos) const {
    if (!pos) return false;
    const int ix = (bit18 >> 9) & 0x1FF;
    const int iy = bit18 & 0x1FF;
    pos->x = static_cast<double>(ix) * (104.0 / 511.0) - 52.0;
    pos->y = static_cast<double>(iy) * (68.0 / 511.0) - 34.0;
    return true;
}

bool AgentAudioCodec::bit10_to_vel(std::int32_t bit10, rcsc::Vector2D* vel) const {
    if (!vel) return false;
    const int ix = (bit10 >> 5) & 0x1F;
    const int iy = bit10 & 0x1F;
    vel->x = static_cast<double>(ix) * (6.0 / 31.0) - 3.0;
    vel->y = static_cast<double>(iy) * (6.0 / 31.0) - 3.0;
    return true;
}

bool AgentAudioCodec::decode_str5_to_pos_vel(
    std::string_view from,
    rcsc::Vector2D* pos,
    rcsc::Vector2D* vel
) const {
    if (from.size() != 5) return false;
    std::int64_t ival = 0;
    if (!decode_str_to_int64(from, &ival)) return false;
    if (pos && !bit18_to_pos(static_cast<std::int32_t>(ival >> 10), pos)) return false;
    if (vel && !bit10_to_vel(static_cast<std::int32_t>(ival & 0x3FF), vel)) return false;
    return true;
}

bool AgentAudioCodec::decode_str4_to_unum_pos(
    std::string_view from,
    int* unum,
    rcsc::Vector2D* pos
) const {
    if (from.size() != 4) return false;
    std::int64_t ival = 0;
    if (!decode_str_to_int64(from, &ival)) return false;
    if (unum) *unum = static_cast<int>((ival >> 18) & 0x1F);
    if (pos && !bit18_to_pos(static_cast<std::int32_t>(ival & 0x3FFFF), pos)) return false;
    return true;
}

} // namespace lisan_al_gaib::agent
