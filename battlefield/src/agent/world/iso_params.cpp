#include "iso_params.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace lisan_al_gaib::agent::iso {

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

constexpr double kXNormFactor = 57.5;
constexpr double kYNormFactor = 39.0;
constexpr double kSpeedNormFactor = 3.0;
constexpr double kCoordStepL2 = 0.1;
constexpr double kSpeedStepL1 = 0.1;

constexpr std::int32_t kMask1 = 0x00000001;
constexpr std::int32_t kMask4 = 0x0000000F;
constexpr std::int32_t kMask5 = 0x0000001F;
constexpr std::int32_t kMask9 = 0x000001FF;
constexpr std::int32_t kMask10 = 0x000003FF;

} // namespace

// ============================================================================
// ServerParam
// ============================================================================
ServerParam::ServerParam() {
    setAdditionalParam();
}

void ServerParam::setAdditionalParam() {
    M_catchable_area = std::sqrt(
        std::pow(M_catchable_area_w * 0.5, 2) + std::pow(M_catchable_area_l, 2)
    );
    const double accel = M_max_dash_power * M_dash_power_rate * M_effort_init;
    M_real_speed_max = accel / (1.0 - M_player_decay);
    if (M_real_speed_max > M_player_speed_max) {
        M_real_speed_max = M_player_speed_max;
    }
}

void ServerParam::apply(const protocol::ObsServerParam& obs) {
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "goal_width") M_goal_width = param_as_double(e);
        else if (k == "inertia_moment") M_inertia_moment = param_as_double(e);
        else if (k == "player_size") M_player_size = param_as_double(e);
        else if (k == "player_decay") M_player_decay = param_as_double(e);
        else if (k == "player_rand") M_player_rand = param_as_double(e);
        else if (k == "player_weight") M_player_weight = param_as_double(e);
        else if (k == "player_speed_max") M_player_speed_max = param_as_double(e);
        else if (k == "player_accel_max") M_player_accel_max = param_as_double(e);
        else if (k == "stamina_max") M_stamina_max = param_as_double(e);
        else if (k == "stamina_inc_max") M_stamina_inc_max = param_as_double(e);
        else if (k == "recover_init") M_recover_init = param_as_double(e);
        else if (k == "recover_dec_thr") M_recover_dec_thr = param_as_double(e);
        else if (k == "recover_min") M_recover_min = param_as_double(e);
        else if (k == "recover_dec") M_recover_dec = param_as_double(e);
        else if (k == "effort_init") M_effort_init = param_as_double(e);
        else if (k == "effort_dec_thr") M_effort_dec_thr = param_as_double(e);
        else if (k == "effort_min") M_effort_min = param_as_double(e);
        else if (k == "effort_dec") M_effort_dec = param_as_double(e);
        else if (k == "effort_inc_thr") M_effort_inc_thr = param_as_double(e);
        else if (k == "effort_inc") M_effort_inc = param_as_double(e);
        else if (k == "kick_rand") M_kick_rand = param_as_double(e);
        else if (k == "ball_size") M_ball_size = param_as_double(e);
        else if (k == "ball_decay") M_ball_decay = param_as_double(e);
        else if (k == "ball_rand") M_ball_rand = param_as_double(e);
        else if (k == "ball_weight") M_ball_weight = param_as_double(e);
        else if (k == "ball_speed_max") M_ball_speed_max = param_as_double(e);
        else if (k == "ball_accel_max") M_ball_accel_max = param_as_double(e);
        else if (k == "dash_power_rate") M_dash_power_rate = param_as_double(e);
        else if (k == "kick_power_rate") M_kick_power_rate = param_as_double(e);
        else if (k == "kickable_margin") M_kickable_margin = param_as_double(e);
        else if (k == "catch_probability") M_catch_probability = param_as_double(e);
        else if (k == "catchable_area_l") M_catchable_area_l = param_as_double(e);
        else if (k == "catchable_area_w") M_catchable_area_w = param_as_double(e);
        else if (k == "catch_ban_cycle") M_catch_ban_cycle = param_as_int(e);
        else if (k == "max_catch_angle") M_max_catch_angle = param_as_double(e);
        else if (k == "min_catch_angle") M_min_catch_angle = param_as_double(e);
        else if (k == "maxpower") M_max_power = param_as_double(e);
        else if (k == "minpower") M_min_power = param_as_double(e);
        else if (k == "maxmoment") M_max_moment = param_as_double(e);
        else if (k == "minmoment") M_min_moment = param_as_double(e);
        else if (k == "maxneckmoment") M_max_neck_moment = param_as_double(e);
        else if (k == "minneckmoment") M_min_neck_moment = param_as_double(e);
        else if (k == "maxneckang") M_max_neck_angle = param_as_double(e);
        else if (k == "minneckang") M_min_neck_angle = param_as_double(e);
        else if (k == "visible_angle") M_visible_angle = param_as_double(e);
        else if (k == "visible_distance") M_visible_distance = param_as_double(e);
        else if (k == "audio_cut_dist") M_audio_cut_dist = param_as_double(e);
        else if (k == "quantize_step") M_quantize_step = param_as_double(e);
        else if (k == "quantize_step_l") M_quantize_step_l = param_as_double(e);
        else if (k == "ckick_margin") M_corner_kick_margin = param_as_double(e);
        else if (k == "use_offside") M_use_offside = param_as_bool(e);
        else if (k == "kickoff_offside") M_kickoff_offside = param_as_bool(e);
        else if (k == "wind_dir") M_wind_dir = param_as_double(e);
        else if (k == "wind_force") M_wind_force = param_as_double(e);
        else if (k == "wind_rand") M_wind_rand = param_as_double(e);
        else if (k == "wind_weight") M_wind_weight = param_as_double(e);
        else if (k == "wind_none") M_wind_none = param_as_bool(e);
        else if (k == "wind_random") M_wind_random = param_as_bool(e);
        else if (k == "half_time") M_half_time = param_as_int(e);
        else if (k == "extra_half_time") M_extra_half_time = param_as_int(e);
        else if (k == "nr_normal_halfs") M_nr_normal_halfs = param_as_int(e);
        else if (k == "nr_extra_halfs") M_nr_extra_halfs = param_as_int(e);
        else if (k == "simulator_step") M_simulator_step = param_as_int(e);
        else if (k == "sense_body_step") M_sense_body_step = param_as_int(e);
        else if (k == "send_step") M_send_step = param_as_int(e);
        else if (k == "synch_mode") M_synch_mode = param_as_bool(e);
        else if (k == "synch_offset") M_synch_offset = param_as_int(e);
        else if (k == "synch_see_offset") M_synch_see_offset = param_as_int(e);
        else if (k == "slow_down_factor") M_slow_down_factor = param_as_int(e);
        else if (k == "say_msg_size") M_say_msg_size = param_as_int(e);
        else if (k == "say_coach_cnt_max") M_say_coach_cnt_max = param_as_int(e);
        else if (k == "say_coach_msg_size") M_say_coach_msg_size = param_as_int(e);
        else if (k == "freeform_wait_period") M_freeform_wait_period = param_as_int(e);
        else if (k == "freeform_send_period") M_freeform_send_period = param_as_int(e);
        else if (k == "drop_ball_time") M_drop_ball_time = param_as_int(e);
        else if (k == "point_to_ban") M_point_to_ban = param_as_int(e);
        else if (k == "point_to_duration") M_point_to_duration = param_as_int(e);
        else if (k == "keepaway") M_keepaway = param_as_bool(e);
        else if (k == "keepaway_length") M_keepaway_length = param_as_double(e);
        else if (k == "keepaway_width") M_keepaway_width = param_as_double(e);
        else if (k == "tackle_dist") M_tackle_dist = param_as_double(e);
        else if (k == "tackle_back_dist") M_tackle_back_dist = param_as_double(e);
        else if (k == "tackle_width") M_tackle_width = param_as_double(e);
        else if (k == "tackle_exponent") M_tackle_exponent = param_as_double(e);
        else if (k == "tackle_cycles") M_tackle_cycles = param_as_int(e);
        else if (k == "tackle_power_rate") M_tackle_power_rate = param_as_double(e);
        else if (k == "max_tackle_power") M_max_tackle_power = param_as_double(e);
        else if (k == "max_back_tackle_power") M_max_back_tackle_power = param_as_double(e);
        else if (k == "tackle_rand_factor") M_tackle_rand_factor = param_as_double(e);
        else if (k == "foul_detect_probability") M_foul_detect_probability = param_as_double(e);
        else if (k == "foul_exponent") M_foul_exponent = param_as_double(e);
        else if (k == "foul_cycles") M_foul_cycles = param_as_int(e);
        else if (k == "pen_ready_wait") M_pen_ready_wait = param_as_int(e);
        else if (k == "pen_taken_wait") M_pen_taken_wait = param_as_int(e);
        else if (k == "pen_dist_x") M_pen_dist_x = param_as_double(e);
        else if (k == "pen_allow_mult_kicks") M_pen_allow_mult_kicks = param_as_bool(e);
        else if (k == "pen_max_goalie_dist_x") M_pen_max_goalie_dist_x = param_as_double(e);
        else if (k == "stamina_capacity") M_stamina_capacity = param_as_double(e);
        else if (k == "max_dash_angle") M_max_dash_angle = param_as_double(e);
        else if (k == "min_dash_angle") M_min_dash_angle = param_as_double(e);
        else if (k == "dash_angle_step") M_dash_angle_step = param_as_double(e);
        else if (k == "side_dash_rate") M_side_dash_rate = param_as_double(e);
        else if (k == "back_dash_rate") M_back_dash_rate = param_as_double(e);
        else if (k == "max_dash_power") M_max_dash_power = param_as_double(e);
        else if (k == "min_dash_power") M_min_dash_power = param_as_double(e);
        else if (k == "extra_stamina") M_extra_stamina = param_as_double(e);
        else if (k == "player_speed_max_min") M_player_speed_max_min = param_as_double(e);
        else if (k == "dist_noise_rate") M_dist_noise_rate = param_as_double(e);
        else if (k == "focus_dist_noise_rate") M_focus_dist_noise_rate = param_as_double(e);
        else if (k == "land_dist_noise_rate") M_land_dist_noise_rate = param_as_double(e);
        else if (k == "land_focus_dist_noise_rate") M_land_focus_dist_noise_rate = param_as_double(e);
        else if (k == "max_focus_point_dist") M_max_focus_point_dist = param_as_double(e);
        else if (k == "max_focus_point_angle") M_max_focus_point_angle = param_as_double(e);
    }
    setAdditionalParam();
}

AgentServerParams ServerParam::to_agent_server_params() const noexcept {
    AgentServerParams out;
    out.player_size = M_player_size;
    out.kickable_margin = M_kickable_margin;
    out.ball_size = M_ball_size;
    out.ball_decay = M_ball_decay;
    out.ball_speed_max = M_ball_speed_max;
    out.ball_accel_max = M_ball_accel_max;
    out.max_power = M_max_power;
    out.kick_power_rate = M_kick_power_rate;
    out.player_speed_max = M_player_speed_max;
    out.player_decay = M_player_decay;
    out.dash_power_rate = M_dash_power_rate;
    out.effort_init = M_effort_init;
    out.effort_min = M_effort_min;
    out.stamina_max = M_stamina_max;
    out.stamina_inc_max = M_stamina_inc_max;
    out.stamina_capacity = M_stamina_capacity;
    out.max_dash_power = M_max_dash_power;
    out.min_dash_power = M_min_dash_power;
    out.catchable_area_l = M_catchable_area_l;
    out.catchable_area_w = M_catchable_area_w;
    return out;
}

// ============================================================================
// PlayerParam
// ============================================================================
void PlayerParam::apply(const protocol::ObsPlayerParam& obs) {
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "player_types") M_player_types = param_as_int(e);
        else if (k == "subs_max") M_subs_max = param_as_int(e);
        else if (k == "pt_max") M_pt_max = param_as_int(e);
        else if (k == "allow_mult_default_type") M_allow_mult_default_type = param_as_bool(e);
        else if (k == "kickable_margin_delta_min") M_kickable_margin_delta_min = param_as_double(e);
        else if (k == "kickable_margin_delta_max") M_kickable_margin_delta_max = param_as_double(e);
    }
}

AgentPlayerParams PlayerParam::to_agent_player_params() const noexcept {
    AgentPlayerParams out;
    out.player_types = M_player_types;
    out.subs_max = M_subs_max;
    out.pt_max = M_pt_max;
    out.allow_mult_default_type = M_allow_mult_default_type;
    out.kickable_margin_delta_min = M_kickable_margin_delta_min;
    out.kickable_margin_delta_max = M_kickable_margin_delta_max;
    return out;
}

// ============================================================================
// StaminaModel
// ============================================================================
void StaminaModel::init(const PlayerType& player_type) {
    const ServerParam& SP = player_type.sp();
    M_sp = &SP;
    M_stamina = SP.staminaMax();
    M_effort = player_type.effortMax();
    M_recovery = SP.recoverInit();
    M_capacity = SP.staminaCapacity();
}

void StaminaModel::updateBySenseBody(
    double sensed_stamina,
    double sensed_effort,
    double sensed_capacity,
    const GameTime& current,
    const ServerParam& SP
) {
    M_sp = &SP;
    M_stamina = sensed_stamina;
    M_effort = sensed_effort;
    M_capacity = sensed_capacity;

    const int half_time = SP.actualHalfTime();
    const int normal_time = half_time * SP.nrNormalHalfs();
    if (half_time >= 0
        && SP.nrNormalHalfs() >= 0
        && current.cycle() < normal_time
        && current.cycle() % half_time == 1) {
        M_recovery = SP.recoverInit();
    }
}

void StaminaModel::simulateWait(const PlayerType& player_type) {
    const ServerParam& SP = player_type.sp();
    if (M_stamina <= SP.recoverDecThrValue()) {
        if (M_recovery > SP.recoverMin()) {
            M_recovery -= SP.recoverDec();
            M_recovery = std::max(M_recovery, SP.recoverMin());
        }
    }
    if (M_stamina <= SP.effortDecThrValue()) {
        if (M_effort > player_type.effortMin()) {
            M_effort -= SP.effortDec();
            M_effort = std::max(M_effort, player_type.effortMin());
        }
    } else if (M_stamina >= SP.effortIncThrValue()) {
        if (M_effort < player_type.effortMax()) {
            M_effort += SP.effortInc();
            M_effort = std::min(M_effort, player_type.effortMax());
        }
    }

    const double stamina_inc = std::min(player_type.staminaIncMax() * M_recovery, SP.staminaMax() - M_stamina);
    if (SP.staminaCapacity() >= 0.0) {
        M_stamina += std::min(stamina_inc, M_capacity);
        M_capacity -= stamina_inc;
        M_capacity = std::max(0.0, M_capacity);
    } else {
        M_stamina += stamina_inc;
    }
    M_stamina = std::min(M_stamina, SP.staminaMax());
}

void StaminaModel::simulateWaits(const PlayerType& player_type, int n_wait) {
    for (int i = 0; i < n_wait; ++i) {
        simulateWait(player_type);
    }
}

void StaminaModel::simulateDash(const PlayerType& player_type, const double& dash_power) {
    M_stamina -= (dash_power >= 0.0 ? dash_power : dash_power * -2.0);
    M_stamina = std::max(0.0, M_stamina);
    simulateWait(player_type);
}

void StaminaModel::simulateDash(
    const PlayerType& player_type,
    double left_dash_power,
    double right_dash_power
) {
    const double left_stamina = (left_dash_power < 0.0 ? -left_dash_power : left_dash_power * 0.5);
    const double right_stamina = (right_dash_power < 0.0 ? -right_dash_power : right_dash_power * 0.5);
    M_stamina -= (left_stamina + right_stamina);
    M_stamina = std::max(0.0, M_stamina);
    simulateWait(player_type);
}

void StaminaModel::simulateDashes(const PlayerType& player_type, int n_dash, const double& dash_power) {
    const double consumption = (dash_power >= 0.0 ? dash_power : dash_power * -2.0);
    for (int i = 0; i < n_dash; ++i) {
        M_stamina -= consumption;
        M_stamina = std::max(0.0, M_stamina);
        simulateWait(player_type);
    }
}

void StaminaModel::simulate(const PlayerType& player_type, int n_wait, int n_dash, const double& dash_power) {
    simulateWaits(player_type, n_wait);
    simulateDashes(player_type, n_dash, dash_power);
}

double StaminaModel::getSafetyDashPower(
    const PlayerType& player_type,
    double dash_power,
    double stamina_buffer
) const {
    const ServerParam& SP = player_type.sp();
    const double normalized_power = SP.normalizeDashPower(dash_power);
    const double required_stamina = (normalized_power > 0.0 ? normalized_power : normalized_power * -2.0);

    const double threshold = (capacityIsEmpty()
        ? -player_type.extraStamina()
        : SP.recoverDecThrValue() + std::max(stamina_buffer, 1.0));
    const double safety_stamina = stamina() - threshold;
    const double available_stamina = std::max(0.0, safety_stamina);
    double result_power = std::min(required_stamina, available_stamina);

    if (normalized_power < 0.0) {
        result_power *= -0.5;
    }
    if (std::fabs(result_power) > std::fabs(normalized_power)) {
        return normalized_power;
    }
    return result_power;
}

// ============================================================================
// PlayerType
// ============================================================================
PlayerType::PlayerType(const ServerParam* sp) : M_sp(sp), M_id(Hetero_Default) {
    if (M_sp) {
        setDefault(*M_sp);
        initAdditionalParams();
    }
}

PlayerType::PlayerType(const PlayerType& other, int id) : PlayerType(other) {
    M_id = id;
}

void PlayerType::setDefault(const ServerParam& sp) {
    M_sp = &sp;
    M_player_speed_max = sp.defaultPlayerSpeedMax();
    M_stamina_inc_max = sp.defaultStaminaIncMax();
    M_player_decay = sp.defaultPlayerDecay();
    M_inertia_moment = sp.defaultInertiaMoment();
    M_dash_power_rate = sp.defaultDashPowerRate();
    M_player_size = sp.defaultPlayerSize();
    M_kickable_margin = sp.defaultKickableMargin();
    M_kick_rand = sp.defaultKickRand();
    M_extra_stamina = sp.defaultExtraStamina();
    M_effort_max = sp.defaultEffortMax();
    M_effort_min = sp.defaultEffortMin();
    M_kick_power_rate = sp.kickPowerRate();
    M_foul_detect_probability = sp.foulDetectProbability();
    M_catchable_area_l_stretch = 1.0;

    const double max_dist = std::sqrt(
        std::pow(ServerParam::DEFAULT_PITCH_LENGTH, 2) + std::pow(ServerParam::DEFAULT_PITCH_WIDTH, 2)
    );
    M_unum_far_length = 20.0;
    M_unum_too_far_length = 40.0;
    M_team_far_length = max_dist;
    M_team_too_far_length = max_dist;
    M_player_max_observation_length = max_dist;
    M_ball_vel_far_length = 20.0;
    M_ball_vel_too_far_length = 40.0;
    M_ball_max_observation_length = max_dist;
    M_flag_chg_far_length = 20.0;
    M_flag_chg_too_far_length = 40.0;
    M_flag_max_observation_length = max_dist;

    M_dist_noise_rate = sp.distNoiseRate();
    M_focus_dist_noise_rate = sp.focusDistNoiseRate();
    M_land_dist_noise_rate = sp.landDistNoiseRate();
    M_land_focus_dist_noise_rate = sp.landFocusDistNoiseRate();
}

void PlayerType::apply(const protocol::ObsPlayerType& obs, const ServerParam& sp) {
    M_id = Hetero_Unknown;
    setDefault(sp);
    for (const auto& e : obs.entries) {
        const std::string_view k = e.key;
        if (k == "id") M_id = param_as_int(e);
        else if (k == "player_speed_max") M_player_speed_max = param_as_double(e);
        else if (k == "stamina_inc_max") M_stamina_inc_max = param_as_double(e);
        else if (k == "player_decay") M_player_decay = param_as_double(e);
        else if (k == "inertia_moment") M_inertia_moment = param_as_double(e);
        else if (k == "dash_power_rate") M_dash_power_rate = param_as_double(e);
        else if (k == "player_size") M_player_size = param_as_double(e);
        else if (k == "kickable_margin") M_kickable_margin = param_as_double(e);
        else if (k == "kick_rand") M_kick_rand = param_as_double(e);
        else if (k == "extra_stamina") M_extra_stamina = param_as_double(e);
        else if (k == "effort_max") M_effort_max = param_as_double(e);
        else if (k == "effort_min") M_effort_min = param_as_double(e);
        else if (k == "kick_power_rate") M_kick_power_rate = param_as_double(e);
        else if (k == "foul_detect_probability") M_foul_detect_probability = param_as_double(e);
        else if (k == "catchable_area_l_stretch") M_catchable_area_l_stretch = param_as_double(e);
        else if (k == "unum_far_length") M_unum_far_length = param_as_double(e);
        else if (k == "unum_too_far_length") M_unum_too_far_length = param_as_double(e);
        else if (k == "team_far_length") M_team_far_length = param_as_double(e);
        else if (k == "team_too_far_length") M_team_too_far_length = param_as_double(e);
        else if (k == "player_max_observation_length") M_player_max_observation_length = param_as_double(e);
        else if (k == "ball_vel_far_length") M_ball_vel_far_length = param_as_double(e);
        else if (k == "ball_vel_too_far_length") M_ball_vel_too_far_length = param_as_double(e);
        else if (k == "ball_max_observation_length") M_ball_max_observation_length = param_as_double(e);
        else if (k == "flag_chg_far_length") M_flag_chg_far_length = param_as_double(e);
        else if (k == "flag_chg_too_far_length") M_flag_chg_too_far_length = param_as_double(e);
        else if (k == "flag_max_observation_length") M_flag_max_observation_length = param_as_double(e);
        else if (k == "dist_noise_rate") M_dist_noise_rate = param_as_double(e);
        else if (k == "focus_dist_noise_rate") M_focus_dist_noise_rate = param_as_double(e);
        else if (k == "land_dist_noise_rate") M_land_dist_noise_rate = param_as_double(e);
        else if (k == "land_focus_dist_noise_rate") M_land_focus_dist_noise_rate = param_as_double(e);
    }
    initAdditionalParams();
}

void PlayerType::initAdditionalParams() {
    const ServerParam& SP = *M_sp;
    M_kickable_area = playerSize() + kickableMargin() + SP.ballSize();

    const double catch_length_min_x = reliableCatchLength();
    const double catch_length_max_x = maxCatchLength();
    const double catch_half_width2 = std::pow(SP.catchAreaWidth() / 2.0, 2);
    M_reliable_catchable_dist = std::sqrt(std::pow(catch_length_min_x, 2) + catch_half_width2);
    M_max_catchable_dist = std::sqrt(std::pow(catch_length_max_x, 2) + catch_half_width2);

    double accel = SP.maxDashPower() * dashPowerRate() * effortMax();
    M_real_speed_max = accel / (1.0 - playerDecay());
    if (M_real_speed_max > playerSpeedMax()) {
        M_real_speed_max = playerSpeedMax();
    }

    M_player_speed_max2 = playerSpeedMax() * playerSpeedMax();
    M_real_speed_max2 = realSpeedMax() * realSpeedMax();

    double speed = 0.0;
    double dash_power = SP.maxDashPower();
    StaminaModel stamina_model(&SP);
    stamina_model.init(*this);

    double reach_dist = 0.0;
    M_cycles_to_reach_max_speed = -1;
    M_dash_distance_table.clear();
    M_dash_distance_table.reserve(50);

    for (int counter = 1; counter <= 50; ++counter) {
        if (speed + accel > playerSpeedMax()) {
            accel = playerSpeedMax() - speed;
            dash_power = std::min(SP.maxDashPower(), accel / (dashPowerRate() * stamina_model.effort()));
        }
        speed += accel;
        reach_dist += speed;
        M_dash_distance_table.push_back(reach_dist);
        if (M_cycles_to_reach_max_speed < 0 && speed >= realSpeedMax() - 0.01) {
            M_cycles_to_reach_max_speed = counter;
        }
        speed *= playerDecay();
        stamina_model.simulateDash(*this, dash_power);
        if (stamina_model.stamina() <= 0.0) {
            break;
        }
    }
}

double PlayerType::reliableCatchableDist(double prob) const {
    if (prob > 1.0) return reliableCatchableDist();
    if (prob < 0.0) return maxCatchableDist();
    const ServerParam& SP = *M_sp;
    const double target_prob = prob / SP.catchProbability();
    if (target_prob > 1.0) return 0.0;
    const double catch_stretch_length_x = (catchAreaLengthStretch() - 1.0) * SP.catchAreaLength();
    const double catch_length_min_x = reliableCatchLength();
    const double dist_x = catch_length_min_x + (catch_stretch_length_x * 2.0 * (1.0 - target_prob));
    return std::sqrt(std::pow(dist_x, 2) + std::pow(SP.catchAreaWidth() / 2.0, 2));
}

double PlayerType::getCatchProbability(double dist) const {
    const ServerParam& SP = *M_sp;
    if (dist < M_reliable_catchable_dist) return SP.catchProbability();
    if (dist > M_max_catchable_dist) return 0.0;
    const double catch_stretch_length_x = (catchAreaLengthStretch() - 1.0) * SP.catchAreaLength();
    const double catch_length_min_x = SP.catchAreaLength() - catch_stretch_length_x;
    const double dist_x = std::sqrt(std::pow(dist, 2) - std::pow(SP.catchAreaWidth() / 2.0, 2));
    const double fail_prob = (dist_x - catch_length_min_x) / (catch_stretch_length_x * 2.0);
    return (1.0 - fail_prob) * SP.catchProbability();
}

double PlayerType::getCatchProbability(
    const Vector2D& player_pos,
    const AngleDeg& player_body,
    const Vector2D& ball_pos,
    double dist_buf,
    double dir_buf
) const {
    const ServerParam& SP = *M_sp;
    const Vector2D ball_rel = (ball_pos - player_pos).rotatedVector(-player_body);
    const double ball_dist = ball_rel.r();
    const AngleDeg ball_dir = ball_rel.th();

    {
        const double reliable_diagonal_angle = AngleDeg::atan2_deg(SP.catchAreaWidth() * 0.5, reliableCatchLength());
        const double reliable_max_angle = SP.maxCatchAngle() + reliable_diagonal_angle;
        if (reliable_max_angle > 180.0) {
            return getCatchProbability(ball_dist + dist_buf);
        }
        if (-reliable_max_angle + dir_buf < ball_dir.degree()
            && ball_dir.degree() < reliable_max_angle - dir_buf
            && ball_dist < reliableCatchableDist() - dist_buf) {
            return SP.catchProbability();
        }
    }
    {
        const Vector2D ball_rel_min_angle = ball_rel.rotatedVector(-SP.minCatchAngle());
        if (0.0 <= ball_rel_min_angle.x
            && ball_rel_min_angle.x < reliableCatchLength() - dist_buf
            && ball_rel_min_angle.absY() < SP.catchAreaWidth() * 0.5 - dist_buf) {
            return SP.catchProbability();
        }
    }
    {
        const Vector2D ball_rel_max_angle = ball_rel.rotatedVector(-SP.maxCatchAngle());
        if (0.0 <= ball_rel_max_angle.x
            && ball_rel_max_angle.x < reliableCatchLength() - dist_buf
            && ball_rel_max_angle.absY() < SP.catchAreaWidth() * 0.5 - dist_buf) {
            return SP.catchProbability();
        }
    }
    {
        const double unreliable_diagonal_angle = AngleDeg::atan2_deg(SP.catchAreaWidth() * 0.5, maxCatchLength());
        const double unreliable_max_angle = SP.maxCatchAngle() + unreliable_diagonal_angle;
        if (unreliable_max_angle > 180.0) {
            return getCatchProbability(ball_dist + dist_buf);
        }
        if (-unreliable_max_angle + dir_buf < ball_dir.degree()
            && ball_dir.degree() < unreliable_max_angle - dir_buf
            && ball_dist < maxCatchableDist() - dist_buf) {
            return getCatchProbability(ball_dist + dist_buf);
        }
    }
    {
        const Vector2D ball_rel_min_angle = ball_rel.rotatedVector(-SP.minCatchAngle());
        if (0.0 <= ball_rel_min_angle.x
            && ball_rel_min_angle.x < maxCatchLength() - dist_buf
            && ball_rel_min_angle.absY() < SP.catchAreaWidth() * 0.5 - dist_buf) {
            const double catch_stretch_length_x = (catchAreaLengthStretch() - 1.0) * SP.catchAreaLength();
            const double catch_length_min_x = SP.catchAreaLength() - catch_stretch_length_x;
            const double fail_prob = (ball_rel_min_angle.x - catch_length_min_x + dist_buf) / (catch_stretch_length_x * 2.0);
            return (fail_prob < 0.0 ? SP.catchProbability()
                  : fail_prob > 1.0 ? 0.0
                  : (1.0 - fail_prob) * SP.catchProbability());
        }
    }
    {
        const Vector2D ball_rel_max_angle = ball_rel.rotatedVector(-SP.maxCatchAngle());
        if (0.0 <= ball_rel_max_angle.x
            && ball_rel_max_angle.x < maxCatchLength() - dist_buf
            && ball_rel_max_angle.absY() < SP.catchAreaWidth() * 0.5 - dist_buf) {
            const double catch_stretch_length_x = (catchAreaLengthStretch() - 1.0) * SP.catchAreaLength();
            const double catch_length_min_x = SP.catchAreaLength() - catch_stretch_length_x;
            const double fail_prob = (ball_rel_max_angle.x - catch_length_min_x) / (catch_stretch_length_x * 2.0);
            return (fail_prob < 0.0 ? SP.catchProbability()
                  : fail_prob > 1.0 ? 0.0
                  : (1.0 - fail_prob) * SP.catchProbability());
        }
    }
    return 0.0;
}

int PlayerType::getMaxDashCyclesSavingRecovery(
    const double& dash_power,
    const double& current_stamina,
    const double& current_recovery
) const {
    double available_stamina = current_stamina - M_sp->recoverDecThrValue() - 1.0;
    const double used_stamina = (dash_power > 0.0 ? dash_power : dash_power * -2.0);
    available_stamina -= used_stamina;
    if (available_stamina < 0.0) return 0;
    const double one_cycle_consumption = used_stamina - (staminaIncMax() * current_recovery);
    return static_cast<int>(std::floor(available_stamina / one_cycle_consumption));
}

int PlayerType::cyclesToReachMaxSpeed(const double& dash_power) const {
    const double accel = std::fabs(dash_power) * dashPowerRate() * effortMax();
    double speed_max = accel / (1.0 - playerDecay());
    if (speed_max > playerSpeedMax()) speed_max = playerSpeedMax();
    const double decn = 1.0 - ((speed_max - 0.01) * (1.0 - playerDecay()) / accel);
    return static_cast<int>(std::ceil(std::log(decn) / std::log(playerDecay())));
}

int PlayerType::cyclesToReachDistance(double dash_dist) const {
    if (dash_dist <= 0.001) return 0;
    const auto it = std::lower_bound(M_dash_distance_table.begin(), M_dash_distance_table.end(), dash_dist - 0.001);
    if (it != M_dash_distance_table.end()) {
        return static_cast<int>(std::distance(M_dash_distance_table.begin(), it)) + 1;
    }
    const double rest_dist = dash_dist - M_dash_distance_table.back();
    int cycle = static_cast<int>(M_dash_distance_table.size());
    cycle += static_cast<int>(std::ceil(rest_dist / realSpeedMax()));
    return cycle;
}

double PlayerType::timeToReachDistance(double dash_dist) const {
    if (dash_dist <= 0.001) return 0.0;
    const int n = cyclesToReachDistance(dash_dist);
    if (n <= 0) return 0.0;
    const double dist_n_prev = getMovableDistance(static_cast<std::size_t>(n - 1));
    const double dist_n = getMovableDistance(static_cast<std::size_t>(n));
    if (dist_n_prev > dash_dist || dist_n < dash_dist) {
        return static_cast<double>(n);
    }
    return n - 1.0 + (dash_dist - dist_n_prev) / (dist_n - dist_n_prev);
}

double PlayerType::getMovableDistance(std::size_t step) const {
    if (step == 0) return 0.0;
    const std::size_t index = step - 1;
    if (index >= M_dash_distance_table.size()) {
        return M_dash_distance_table.back() + realSpeedMax() * static_cast<double>(index - M_dash_distance_table.size() + 1);
    }
    return M_dash_distance_table[index];
}

double PlayerType::getDashPowerToKeepMaxSpeed(const double& effort) const {
    double required_power = playerSpeedMax() * (1.0 - playerDecay());
    required_power /= (effort * dashPowerRate());
    return std::min(required_power, M_sp->maxDashPower());
}

double PlayerType::kickRate(const double& ball_dist, const double& dir_diff) const {
    return kickPowerRate() * (
        1.0
        - 0.25 * std::fabs(dir_diff) / 180.0
        - (0.25 * (ball_dist - M_sp->ballSize() - playerSize()) / kickableMargin())
    );
}

double PlayerType::dashRate(const double& effort, const double& rel_dir) const {
    return dashRate(effort) * M_sp->dashDirRate(rel_dir);
}

bool PlayerType::normalizeAccel(const Vector2D& velocity, const AngleDeg& accel_angle, double* accel_mag) const {
    Vector2D dash_move = velocity;
    dash_move += Vector2D::polar2vector(*accel_mag, accel_angle);
    if (dash_move.r2() > playerSpeedMax2() + 0.0001) {
        const Vector2D rel_vel = velocity.rotatedVector(-accel_angle);
        const double max_dash_x = std::sqrt(playerSpeedMax2() - rel_vel.y * rel_vel.y);
        *accel_mag = max_dash_x - rel_vel.x;
        return true;
    }
    return false;
}

bool PlayerType::normalizeAccel(const Vector2D& velocity, Vector2D* accel) const {
    if ((velocity + (*accel)).r2() > playerSpeedMax2() + 0.0001) {
        const Vector2D rel_vel = velocity.rotatedVector(-accel->th());
        const double max_dash_x = std::sqrt(playerSpeedMax2() - rel_vel.y * rel_vel.y);
        accel->setLength(max_dash_x - rel_vel.x);
        return true;
    }
    return false;
}

// ============================================================================
// PlayerTypeSet
// ============================================================================
PlayerTypeSet::PlayerTypeSet(const ServerParam* sp)
    : M_sp(sp), M_default_type(sp), M_dummy_type(sp) {
    if (M_sp) {
        resetDefaultType();
    }
}

void PlayerTypeSet::resetDefaultType() {
    M_player_type_map.clear();
    M_default_type = PlayerType(M_sp);
    M_dummy_type = PlayerType(M_default_type, Hetero_Unknown);
    M_player_type_map.emplace(Hetero_Default, M_default_type);
}

void PlayerTypeSet::insert(const PlayerType& param, int max_player_types) {
    M_player_type_map[param.id()] = param;
    if (static_cast<int>(M_player_type_map.size()) == max_player_types) {
        createDummyType();
    }
}

void PlayerTypeSet::createDummyType() {
    for (const auto& elem : M_player_type_map) {
        if (elem.second.realSpeedMax() > M_dummy_type.realSpeedMax()) {
            M_dummy_type = PlayerType(elem.second, Hetero_Unknown);
        } else if (std::fabs(elem.second.realSpeedMax() - M_dummy_type.realSpeedMax()) < 0.01
                   && elem.second.cyclesToReachMaxSpeed() < M_dummy_type.cyclesToReachMaxSpeed()) {
            M_dummy_type = PlayerType(elem.second, Hetero_Unknown);
        }
    }
}

const PlayerType* PlayerTypeSet::get(int id) const noexcept {
    if (id == Hetero_Unknown) return &M_dummy_type;
    const auto it = M_player_type_map.find(id);
    if (it != M_player_type_map.end()) return &it->second;
    return nullptr;
}

// ============================================================================
// AudioCodec
// ============================================================================
AudioCodec::AudioCodec() {
    createMap(0);
}

void AudioCodec::createMap(int shift) {
    M_char_set =
        "abcdefghijklmnopqrstuvwxyz"
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        " ().+-*/?<>_"
        "0123456789";

    const int char_size = static_cast<int>(M_char_set.size());
    M_int_to_char_map.assign(static_cast<std::size_t>(char_size), '0');
    M_char_to_int_map.clear();

    int shift_val = shift < 0 ? -shift : shift;
    for (int i = 0; i < char_size; ++i) {
        const int ch_i = (i + shift_val) % char_size;
        const char ch = M_char_set[static_cast<std::size_t>(ch_i)];
        M_char_to_int_map[ch] = i;
        M_int_to_char_map[static_cast<std::size_t>(i)] = ch;
    }
}

bool AudioCodec::encodeInt64ToStr(const std::int64_t& ival, int len, std::string& to) const {
    std::vector<int> remainder_values;
    remainder_values.reserve(static_cast<std::size_t>(len));
    std::int64_t divided = ival;
    const int char_size = static_cast<int>(M_char_set.size());

    for (int i = 0; i < len - 1; ++i) {
        remainder_values.push_back(static_cast<int>(divided % char_size));
        divided /= char_size;
    }
    if (divided >= char_size || divided < 0) return false;
    remainder_values.push_back(static_cast<int>(divided));

    for (auto it = remainder_values.rbegin(); it != remainder_values.rend(); ++it) {
        if (*it < 0 || *it >= char_size) return false;
        to += M_int_to_char_map[static_cast<std::size_t>(*it)];
    }
    return true;
}

bool AudioCodec::decodeStrToInt64(const std::string& from, std::int64_t* to) const {
    if (from.empty()) return false;
    std::int64_t rval = 0;
    int digit_count = static_cast<int>(from.length()) - 1;
    const int char_size = static_cast<int>(M_char_set.length());

    for (char ch : from) {
        const auto it = M_char_to_int_map.find(ch);
        if (it == M_char_to_int_map.end()) return false;
        rval += static_cast<std::int64_t>(it->second)
              * static_cast<std::int64_t>(std::pow(static_cast<double>(char_size), digit_count));
        --digit_count;
    }
    if (to) *to = rval;
    return true;
}

char AudioCodec::encodePercentageToChar(const double& value) const {
    if (value < -0.000001 || 1.000001 < value) return '\0';
    const int char_size = static_cast<int>(M_char_set.length());
    int ival = static_cast<int>(std::rint(value * (char_size - 1)) * 10000.0);
    ival /= 10000;
    if (ival < 0 || ival >= char_size) return '\0';
    return M_int_to_char_map[static_cast<std::size_t>(ival)];
}

double AudioCodec::decodeCharToPercentage(char ch) const {
    const auto it = M_char_to_int_map.find(ch);
    if (it == M_char_to_int_map.end()) return ERROR_VALUE;
    const int char_size = static_cast<int>(M_char_set.length());
    return static_cast<double>(it->second) / static_cast<double>(char_size - 1);
}

std::int32_t AudioCodec::posToBit18(const Vector2D& pos) const {
    std::int32_t rval = 0;
    {
        double x = min_max(-52.0, pos.x, 52.0);
        x += 52.0;
        x *= (511.0 / 104.0);
        rval |= static_cast<std::int32_t>(std::rint(x));
    }
    rval <<= 9;
    {
        double y = min_max(-34.0, pos.y, 34.0);
        y += 34.0;
        y *= (511.0 / 68.0);
        rval |= static_cast<std::int32_t>(std::rint(y));
    }
    return rval;
}

void AudioCodec::bit18ToPos(const std::int32_t& val, Vector2D* pos) const {
    const std::int32_t ix = (val >> 9) & kMask9;
    pos->x = ix * (104.0 / 511.0) - 52.0;
    const std::int32_t iy = val & kMask9;
    pos->y = iy * (68.0 / 511.0) - 34.0;
}

std::int32_t AudioCodec::posToBit19(const Vector2D& pos) const {
    std::int32_t rval = 0;
    {
        double x = min_max(-52.5, pos.x, 52.5);
        x += 52.5;
        x *= (1023.0 / 105.0);
        rval |= static_cast<std::int32_t>(std::rint(x));
    }
    rval <<= 9;
    {
        double y = min_max(-34.0, pos.y, 34.0);
        y += 34.0;
        y *= (511.0 / 68.0);
        rval |= static_cast<std::int32_t>(std::rint(y));
    }
    return rval;
}

void AudioCodec::bit19ToPos(const std::int32_t& val, Vector2D* pos) const {
    const std::int32_t ix = (val >> 9) & kMask10;
    pos->x = ix * (105.0 / 1023.0) - 52.5;
    const std::int32_t iy = val & kMask9;
    pos->y = iy * (68.0 / 511.0) - 34.0;
}

std::int32_t AudioCodec::posVelToBit31(
    const Vector2D& pos,
    const Vector2D& vel,
    const ServerParam& sp
) const {
    const double max_speed = sp.ballSpeedMax();
    std::int32_t rval = posToBit19(pos);
    {
        rval <<= 1;
        if (vel.x < 0.0) rval |= 1;
        rval <<= 5;
        double vx = std::min(vel.absX(), max_speed);
        vx *= (31.0 / max_speed);
        rval |= static_cast<std::int32_t>(std::rint(vx));
    }
    {
        rval <<= 1;
        if (vel.y < 0.0) rval |= 1;
        rval <<= 5;
        double vy = std::min(vel.absY(), max_speed);
        vy *= (31.0 / max_speed);
        rval |= static_cast<std::int32_t>(std::rint(vy));
    }
    return rval;
}

void AudioCodec::bit31ToPosVel(
    const std::int32_t& val,
    Vector2D* pos,
    Vector2D* vel,
    const ServerParam& sp
) const {
    const double max_speed = sp.ballSpeedMax();
    bit19ToPos(val >> 12, pos);
    {
        const std::int32_t ivx = (val >> 6) & kMask5;
        vel->x = ivx * (max_speed / 31.0);
        if ((val >> 11) & kMask1) vel->x *= -1.0;
    }
    {
        const std::int32_t ivy = val & kMask5;
        vel->y = ivy * (max_speed / 31.0);
        if ((val >> 5) & kMask1) vel->y *= -1.0;
    }
}

bool AudioCodec::encodePosVelToStr5(
    const Vector2D& pos,
    const Vector2D& vel,
    std::string& to,
    const ServerParam& sp
) const {
    const std::int64_t ival = posVelToBit31(pos, vel, sp);
    return encodeInt64ToStr(ival, 5, to);
}

bool AudioCodec::decodeStr5ToPosVel(
    const std::string& from,
    Vector2D* pos,
    Vector2D* vel,
    const ServerParam& sp
) const {
    if (from.length() != 5) return false;
    std::int64_t read_val = 0;
    if (!decodeStrToInt64(from, &read_val)) return false;
    bit31ToPosVel(static_cast<std::int32_t>(read_val), pos, vel, sp);
    return true;
}

bool AudioCodec::encodePosToStr3(const Vector2D& pos, std::string& to) const {
    return encodeInt64ToStr(static_cast<std::int64_t>(posToBit18(pos)), 3, to);
}

bool AudioCodec::decodeStr3ToPos(const std::string& from, Vector2D* pos) const {
    if (from.length() != 3) return false;
    std::int64_t read_val = 0;
    if (!decodeStrToInt64(from, &read_val)) return false;
    if (pos) bit18ToPos(static_cast<std::int32_t>(read_val), pos);
    return true;
}

bool AudioCodec::encodeUnumPosToStr4(int unum, const Vector2D& pos, std::string& to) const {
    if (unum < 1 || 11 < unum) return false;
    std::int64_t ival = posToBit19(pos);
    ival <<= 4;
    ival |= static_cast<std::int64_t>(unum);
    return encodeInt64ToStr(ival, 4, to);
}

bool AudioCodec::decodeStr4ToUnumPos(const std::string& from, int* unum, Vector2D* pos) const {
    if (from.length() != 4) return false;
    std::int64_t read_val = 0;
    if (!decodeStrToInt64(from, &read_val)) return false;
    const std::int32_t read_val32 = static_cast<std::int32_t>(read_val);
    if (unum) *unum = static_cast<int>(read_val32 & kMask4);
    if (pos) bit19ToPos(read_val32 >> 4, pos);
    return true;
}

std::string AudioCodec::encodeCoordToStr2(const double& xy, const double& norm_factor) const {
    const int char_size = static_cast<int>(M_char_set.length());
    double tmp = min_max(-norm_factor, xy, norm_factor);
    tmp += norm_factor;
    tmp /= kCoordStepL2;
    int ival = static_cast<int>(std::rint(tmp));
    const int i1 = ival % char_size;
    ival /= char_size;
    const int i2 = ival % char_size;
    if (ival >= char_size || i1 < 0 || i2 < 0) return {};
    std::string msg;
    msg.reserve(2);
    msg += M_int_to_char_map[static_cast<std::size_t>(i1)];
    msg += M_int_to_char_map[static_cast<std::size_t>(i2)];
    return msg;
}

double AudioCodec::decodeStr2ToCoord(char ch1, char ch2, const double& norm_factor) const {
    const auto it1 = M_char_to_int_map.find(ch1);
    const auto it2 = M_char_to_int_map.find(ch2);
    if (it1 == M_char_to_int_map.end() || it2 == M_char_to_int_map.end()) return ERROR_VALUE;
    const int char_size = static_cast<int>(M_char_set.length());
    return static_cast<double>(it1->second + it2->second * char_size) * kCoordStepL2 - norm_factor;
}

std::string AudioCodec::encodePosToStr4(const Vector2D& pos) const {
    std::string s = encodeCoordToStr2(pos.x, kXNormFactor) + encodeCoordToStr2(pos.y, kYNormFactor);
    if (s.length() != 4) s.clear();
    return s;
}

Vector2D AudioCodec::decodeStr4ToPos(const std::string& from) const {
    if (from.length() < 4) return Vector2D::INVALIDATED;
    Vector2D pos;
    pos.x = decodeStr2ToCoord(from[0], from[1], kXNormFactor);
    if (pos.x == ERROR_VALUE) return Vector2D::INVALIDATED;
    pos.y = decodeStr2ToCoord(from[2], from[3], kYNormFactor);
    if (pos.y == ERROR_VALUE) return Vector2D::INVALIDATED;
    return pos;
}

char AudioCodec::encodeSpeedToChar(const double& val) const {
    double tmp = min_max(-kSpeedNormFactor, val, kSpeedNormFactor);
    tmp += kSpeedNormFactor;
    tmp /= kSpeedStepL1;
    const int ival = static_cast<int>(std::rint(tmp));
    if (ival < 0 || static_cast<std::size_t>(ival) >= M_int_to_char_map.size()) return '\0';
    return M_int_to_char_map[static_cast<std::size_t>(ival)];
}

double AudioCodec::decodeCharToSpeed(char ch) const {
    const auto it = M_char_to_int_map.find(ch);
    if (it == M_char_to_int_map.end()) return ERROR_VALUE;
    return static_cast<double>(it->second) * kSpeedStepL1 - kSpeedNormFactor;
}

char AudioCodec::unum2hex(int unum) {
    if (1 <= unum && unum <= 9) return static_cast<char>('0' + unum);
    if (unum == 10) return 'A';
    if (unum == 11) return 'B';
    return '\0';
}

int AudioCodec::hex2unum(char hex) {
    if ('1' <= hex && hex <= '9') return hex - '0';
    if (hex == 'A') return 10;
    if (hex == 'B') return 11;
    return Unum_Unknown;
}

// ============================================================================
// AudioMemory
// ============================================================================
void AudioMemory::setBall(int sender, const Vector2D& pos, const Vector2D& vel, const GameTime& current) {
    if (M_ball_time != current) M_ball.clear();
    M_ball.emplace_back(sender, pos, vel);
    M_ball_time = current;
    M_time = current;
}

void AudioMemory::setPass(int sender, int receiver, const Vector2D& pos, const GameTime& current) {
    if (M_pass_time != current) M_pass.clear();
    M_pass.emplace_back(sender, receiver, pos);
    M_pass_time = current;
    M_time = current;
}

void AudioMemory::setIntercept(int sender, int interceptor, int cycle, const GameTime& current) {
    if (interceptor <= MAX_PLAYER) {
        if (M_our_intercept_time != current) M_our_intercept.clear();
        M_our_intercept.emplace_back(sender, interceptor, std::max(0, cycle - 1));
        M_our_intercept_time = current;
    } else {
        if (M_opp_intercept_time != current) M_opp_intercept.clear();
        M_opp_intercept.emplace_back(sender, interceptor - MAX_PLAYER, std::max(0, cycle - 1));
        M_opp_intercept_time = current;
    }
    M_time = current;
}

void AudioMemory::setOpponentGoalie(int sender, const Vector2D& pos, const AngleDeg& body, const GameTime& current) {
    if (M_goalie_time != current) M_goalie.clear();
    M_goalie.emplace_back(sender, pos, body);
    M_goalie_time = current;
    M_time = current;
}

void AudioMemory::setPlayer(int sender, int unum, const Vector2D& pos, const GameTime& current) {
    if (M_player_time != current) M_player.clear();
    M_player.emplace_back(sender, unum, pos);
    M_player_time = current;
    M_time = current;
    M_player_record.emplace_back(current, M_player.back());
    while (M_player_record.size() > 30) M_player_record.pop_front();
}

void AudioMemory::setPlayer(int sender, int unum, const Vector2D& pos, const double& body, const double& stamina, const GameTime& current) {
    if (M_player_time != current) M_player.clear();
    M_player.emplace_back(sender, unum, pos, body, stamina);
    M_player_time = current;
    M_time = current;
    M_player_record.emplace_back(current, M_player.back());
    while (M_player_record.size() > 30) M_player_record.pop_front();
}

void AudioMemory::setOffsideLine(int sender, const double& x, const GameTime& current) {
    if (M_offside_line_time != current) M_offside_line.clear();
    M_offside_line.emplace_back(sender, x);
    M_offside_line_time = current;
    M_time = current;
}

void AudioMemory::setDefenseLine(int sender, const double& x, const GameTime& current) {
    if (M_defense_line_time != current) M_defense_line.clear();
    M_defense_line.emplace_back(sender, x);
    M_defense_line_time = current;
    M_time = current;
}

void AudioMemory::setWaitRequest(int sender, const GameTime& current) {
    if (M_wait_request_time != current) M_wait_request.clear();
    M_wait_request.emplace_back(sender);
    M_wait_request_time = current;
    M_time = current;
}

void AudioMemory::setSetplay(int sender, int wait_step, const GameTime& current) {
    if (M_setplay_time != current) M_setplay.clear();
    M_setplay.emplace_back(sender, wait_step);
    M_setplay_time = current;
    M_time = current;
}

void AudioMemory::setPassRequest(int sender, const Vector2D& pos, const GameTime& current) {
    if (M_pass_request_time != current) M_pass_request.clear();
    M_pass_request.emplace_back(sender, pos);
    M_pass_request_time = current;
    M_time = current;
}

void AudioMemory::setRunRequest(int sender, int runner, const Vector2D& pos, const GameTime& current) {
    if (M_run_request_time != current) M_run_request.clear();
    M_run_request.emplace_back(sender, runner, pos);
    M_run_request_time = current;
    M_time = current;
}

void AudioMemory::setStamina(int sender, const double& rate, const GameTime& current) {
    if (M_stamina_time != current) M_stamina.clear();
    M_stamina.emplace_back(sender, rate);
    M_stamina_time = current;
    M_time = current;
}

void AudioMemory::setRecovery(int sender, const double& rate, const GameTime& current) {
    if (M_recovery_time != current) M_recovery.clear();
    M_recovery.emplace_back(sender, rate);
    M_recovery_time = current;
    M_time = current;
}

void AudioMemory::setStaminaCapacity(int sender, const double& rate, const GameTime& current) {
    if (M_stamina_capacity_time != current) M_stamina_capacity.clear();
    M_stamina_capacity.emplace_back(sender, rate);
    M_stamina_capacity_time = current;
    M_time = current;
}

void AudioMemory::setDribbleTarget(int sender, const Vector2D& pos, int queue_count, const GameTime& current) {
    if (M_dribble_time != current) M_dribble.clear();
    M_dribble.emplace_back(sender, pos, queue_count);
    M_dribble_time = current;
    M_time = current;
}

void AudioMemory::setFreeMessage(int sender, const std::string& msg, const GameTime& current) {
    if (M_free_message_time != current) M_free_message.clear();
    M_free_message.emplace_back(sender, msg);
    M_free_message_time = current;
    M_time = current;
}

// ============================================================================
// Standard 20 HELIOS Base SayMessageParsers (ZERO singletons)
// ============================================================================
namespace {

class BaseSayParser : public SayMessageParser {
protected:
    std::shared_ptr<AudioMemory> M_memory;
    const ServerParam* M_sp;
    const AudioCodec* M_codec;
public:
    BaseSayParser(std::shared_ptr<AudioMemory> mem, const ServerParam* sp, const AudioCodec* codec)
        : M_memory(std::move(mem)), M_sp(sp), M_codec(codec) {}
};

class BallSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'b'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'b') return 0;
        if (static_cast<int>(std::strlen(msg)) < 6) return -1;
        Vector2D bp, bv;
        if (!M_codec->decodeStr5ToPosVel(std::string(msg + 1, 5), &bp, &bv, *M_sp)) return -1;
        M_memory->setBall(sender, bp, bv, current);
        return 6;
    }
};

class PassSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'p'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'p') return 0;
        if (static_cast<int>(std::strlen(msg)) < 10) return -1;
        int recv = 0;
        Vector2D rp, bp, bv;
        if (!M_codec->decodeStr4ToUnumPos(std::string(msg + 1, 4), &recv, &rp)) return -1;
        if (!M_codec->decodeStr5ToPosVel(std::string(msg + 5, 5), &bp, &bv, *M_sp)) return -1;
        M_memory->setPass(sender, recv, rp, current);
        M_memory->setBall(sender, bp, bv, current);
        return 10;
    }
};

class InterceptSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'i'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'i') return 0;
        if (static_cast<int>(std::strlen(msg)) < 3) return -1;
        const auto& cmap = M_codec->charToIntMap();
        const auto u_it = cmap.find(msg[1]);
        const auto c_it = cmap.find(msg[2]);
        if (u_it == cmap.end() || u_it->second <= 0 || MAX_PLAYER * 2 < u_it->second || c_it == cmap.end()) return -1;
        M_memory->setIntercept(sender, u_it->second, c_it->second, current);
        return 3;
    }
};

class GoalieSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'g'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'g') return 0;
        if (static_cast<int>(std::strlen(msg)) < 5) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 4), &ival)) return -1;
        const AngleDeg gbody = static_cast<double>(ival % 360 - 180);
        ival /= 360;
        Vector2D gpos;
        gpos.y = (ival % 400) * 0.1 - 20.0;
        ival /= 400;
        gpos.x = (ival % 160) * 0.1 + (53.0 - 16.0);
        M_memory->setOpponentGoalie(sender, gpos, gbody, current);
        return 5;
    }
};

class GoalieAndPlayerSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'e'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'e') return 0;
        if (static_cast<int>(std::strlen(msg)) < 8) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 7), &ival)) return -1;
        Vector2D ppos;
        ppos.y = (ival % 124) * 0.555 - 34.0;
        ival /= 124;
        ppos.x = (ival % 191) * 0.555 - 52.5;
        ival /= 191;
        const int punum = static_cast<int>(ival % 22) + 1;
        ival /= 22;
        const AngleDeg gbody = static_cast<double>(ival % 360 - 180);
        ival /= 360;
        Vector2D gpos;
        gpos.y = (ival % 400) * 0.1 - 20.0;
        ival /= 400;
        gpos.x = (ival % 160) * 0.1 + (53.0 - 16.0);
        M_memory->setOpponentGoalie(sender, gpos, gbody, current);
        M_memory->setPlayer(sender, punum, ppos, current);
        return 8;
    }
};

class OffsideLineSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'o'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'o') return 0;
        if (static_cast<int>(std::strlen(msg)) < 2) return -1;
        const double rate = M_codec->decodeCharToPercentage(msg[1]);
        if (rate == AudioCodec::ERROR_VALUE) return -1;
        M_memory->setOffsideLine(sender, 10.0 + (52.0 - 10.0) * rate, current);
        return 2;
    }
};

class DefenseLineSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'd'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'd') return 0;
        if (static_cast<int>(std::strlen(msg)) < 2) return -1;
        const double rate = M_codec->decodeCharToPercentage(msg[1]);
        if (rate == AudioCodec::ERROR_VALUE) return -1;
        M_memory->setDefenseLine(sender, 52.0 + (-10.0 + 52.0) * rate, current);
        return 2;
    }
};

class WaitRequestSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'w'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'w') return 0;
        M_memory->setWaitRequest(sender, current);
        return 1;
    }
};

class PassRequestSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'h'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'h') return 0;
        if (static_cast<int>(std::strlen(msg)) < 4) return -1;
        Vector2D pos;
        if (!M_codec->decodeStr3ToPos(std::string(msg + 1, 3), &pos)) return -1;
        M_memory->setPassRequest(sender, pos, current);
        return 4;
    }
};

class DribbleSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'D'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'D') return 0;
        if (static_cast<int>(std::strlen(msg)) < 4) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 3), &ival)) return -1;
        const int count = static_cast<int>(ival % 10) + 1;
        ival /= 10;
        const std::int64_t div = static_cast<std::int64_t>(std::ceil(68.0 / 0.5));
        Vector2D pos;
        pos.y = (ival % div) * 0.5 - 34.0;
        ival /= div;
        pos.x = ival * 0.5 - 52.5;
        M_memory->setDribbleTarget(sender, pos, count, current);
        return 4;
    }
};

class BallGoalieSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'G'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'G') return 0;
        if (static_cast<int>(std::strlen(msg)) < 10) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 9), &ival)) return -1;
        const double max_speed = M_sp->ballSpeedMax();
        const double prec_speed = max_speed * 2.0 / 63.0;
        const AngleDeg gbody = static_cast<double>(ival % 360 - 180);
        ival /= 360;
        Vector2D gpos, bvel, bpos;
        gpos.y = (ival % 400) * 0.1 - 20.0;
        ival /= 400;
        gpos.x = (ival % 160) * 0.1 + (52.5 - 16.0);
        ival /= 160;
        bvel.y = (ival % 63) * prec_speed - max_speed;
        ival /= 63;
        bvel.x = (ival % 63) * prec_speed - max_speed;
        ival /= 63;
        bpos.y = (ival % 680) * 0.1 - 34.0;
        ival /= 680;
        bpos.x = (ival % 1050) * 0.1 - 52.5;
        M_memory->setBall(sender, bpos, bvel, current);
        M_memory->setOpponentGoalie(sender, gpos, gbody, current);
        return 10;
    }
};

class OnePlayerSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'P'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'P') return 0;
        if (static_cast<int>(std::strlen(msg)) < 4) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 3), &ival)) return -1;
        Vector2D p;
        p.y = (ival % 109) * 0.63 - 34.0;
        ival /= 109;
        p.x = (ival % 168) * 0.63 - 52.5;
        ival /= 168;
        const int u = static_cast<int>(ival % 22) + 1;
        M_memory->setPlayer(sender, u, p, current);
        return 4;
    }
};

class TwoPlayerSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'Q'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'Q') return 0;
        if (static_cast<int>(std::strlen(msg)) < 7) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 6), &ival)) return -1;
        Vector2D p2, p1;
        p2.y = (ival % 109) * 0.63 - 34.0; ival /= 109;
        p2.x = (ival % 168) * 0.63 - 52.5; ival /= 168;
        const int u2 = static_cast<int>(ival % 22) + 1; ival /= 22;
        p1.y = (ival % 109) * 0.63 - 34.0; ival /= 109;
        p1.x = (ival % 168) * 0.63 - 52.5; ival /= 168;
        const int u1 = static_cast<int>(ival % 22) + 1;
        M_memory->setPlayer(sender, u1, p1, current);
        M_memory->setPlayer(sender, u2, p2, current);
        return 7;
    }
};

class ThreePlayerSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'R'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'R') return 0;
        if (static_cast<int>(std::strlen(msg)) < 10) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 9), &ival)) return -1;
        Vector2D p3, p2, p1;
        p3.y = (ival % 109) * 0.63 - 34.0; ival /= 109;
        p3.x = (ival % 168) * 0.63 - 52.5; ival /= 168;
        const int u3 = static_cast<int>(ival % 22) + 1; ival /= 22;
        p2.y = (ival % 109) * 0.63 - 34.0; ival /= 109;
        p2.x = (ival % 168) * 0.63 - 52.5; ival /= 168;
        const int u2 = static_cast<int>(ival % 22) + 1; ival /= 22;
        p1.y = (ival % 109) * 0.63 - 34.0; ival /= 109;
        p1.x = (ival % 168) * 0.63 - 52.5; ival /= 168;
        const int u1 = static_cast<int>(ival % 22) + 1;
        M_memory->setPlayer(sender, u1, p1, current);
        M_memory->setPlayer(sender, u2, p2, current);
        M_memory->setPlayer(sender, u3, p3, current);
        return 10;
    }
};

class SelfSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'S'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'S') return 0;
        if (static_cast<int>(std::strlen(msg)) < 5) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 4), &ival)) return -1;
        const double stamina = M_sp->staminaMax() * static_cast<double>(ival % 11) / 10.0;
        ival /= 11;
        const AngleDeg pbody = (ival % 60) * 6.0 - 180.0;
        ival /= 60;
        Vector2D ppos;
        ppos.y = (ival % 171) * 0.4 - 34.0;
        ival /= 171;
        ppos.x = (ival % 264) * 0.4 - 52.5;
        M_memory->setPlayer(sender, sender, ppos, pbody.degree(), stamina, current);
        return 5;
    }
};

class TeammateSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'T'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'T') return 0;
        if (static_cast<int>(std::strlen(msg)) < 5) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 4), &ival)) return -1;
        const AngleDeg pbody = static_cast<double>((ival % 180) * 2 - 180);
        ival /= 180;
        Vector2D ppos;
        ppos.y = (ival % 98) * 0.7 - 34.0;
        ival /= 98;
        ppos.x = (ival % 151) * 0.7 - 52.5;
        ival /= 151;
        const int punum = static_cast<int>(ival % 11) + 1;
        M_memory->setPlayer(sender, punum, ppos, pbody.degree(), -1.0, current);
        return 5;
    }
};

class OpponentSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'O'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'O') return 0;
        if (static_cast<int>(std::strlen(msg)) < 5) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 1, 4), &ival)) return -1;
        const AngleDeg pbody = static_cast<double>((ival % 180) * 2 - 180);
        ival /= 180;
        Vector2D ppos;
        ppos.y = (ival % 98) * 0.7 - 34.0;
        ival /= 98;
        ppos.x = (ival % 151) * 0.7 - 52.5;
        ival /= 151;
        const int punum = static_cast<int>(ival % 11) + 1;
        M_memory->setPlayer(sender, punum + 11, ppos, pbody.degree(), -1.0, current);
        return 5;
    }
};

class BallPlayerSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'B'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'B') return 0;
        if (static_cast<int>(std::strlen(msg)) < 10) return -1;
        Vector2D bpos, bvel;
        if (!M_codec->decodeStr5ToPosVel(std::string(msg + 1, 5), &bpos, &bvel, *M_sp)) return -1;
        std::int64_t ival = 0;
        if (!M_codec->decodeStrToInt64(std::string(msg + 6, 4), &ival)) return -1;
        const AngleDeg pbody = static_cast<double>((ival % 180) * 2 - 180);
        ival /= 180;
        Vector2D ppos;
        ppos.y = (ival % 69) * 1.0 - 34.0;
        ival /= 69;
        ppos.x = (ival % 106) * 1.0 - 52.5;
        ival /= 106;
        const int punum = static_cast<int>(ival % 22) + 1;
        M_memory->setBall(sender, bpos, bvel, current);
        M_memory->setPlayer(sender, punum, ppos, pbody.degree(), -1.0, current);
        return 10;
    }
};

class StaminaSayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 's'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 's') return 0;
        if (static_cast<int>(std::strlen(msg)) < 2) return -1;
        const double rate = M_codec->decodeCharToPercentage(msg[1]);
        if (rate < 0.0 || 1.00001 < rate) return -1;
        M_memory->setStamina(sender, rate, current);
        return 2;
    }
};

class RecoverySayParser final : public BaseSayParser {
public:
    using BaseSayParser::BaseSayParser;
    char header() const override { return 'r'; }
    int parse(int sender, const double&, const char* msg, const GameTime& current) override {
        if (*msg != 'r') return 0;
        if (static_cast<int>(std::strlen(msg)) < 2) return -1;
        const double rate = M_codec->decodeCharToPercentage(msg[1]);
        if (rate == AudioCodec::ERROR_VALUE) return -1;
        M_memory->setRecovery(sender, rate, current);
        return 2;
    }
};

} // namespace

void register_standard_say_parsers(
    std::unordered_map<char, SayMessageParser::Ptr>& parsers,
    std::shared_ptr<AudioMemory> memory,
    const ServerParam* sp,
    const AudioCodec* codec
) {
    auto add = [&](SayMessageParser::Ptr p) {
        parsers[p->header()] = std::move(p);
    };
    add(std::make_shared<BallSayParser>(memory, sp, codec));
    add(std::make_shared<PassSayParser>(memory, sp, codec));
    add(std::make_shared<InterceptSayParser>(memory, sp, codec));
    add(std::make_shared<GoalieSayParser>(memory, sp, codec));
    add(std::make_shared<GoalieAndPlayerSayParser>(memory, sp, codec));
    add(std::make_shared<OffsideLineSayParser>(memory, sp, codec));
    add(std::make_shared<DefenseLineSayParser>(memory, sp, codec));
    add(std::make_shared<WaitRequestSayParser>(memory, sp, codec));
    add(std::make_shared<PassRequestSayParser>(memory, sp, codec));
    add(std::make_shared<DribbleSayParser>(memory, sp, codec));
    add(std::make_shared<BallGoalieSayParser>(memory, sp, codec));
    add(std::make_shared<OnePlayerSayParser>(memory, sp, codec));
    add(std::make_shared<TwoPlayerSayParser>(memory, sp, codec));
    add(std::make_shared<ThreePlayerSayParser>(memory, sp, codec));
    add(std::make_shared<SelfSayParser>(memory, sp, codec));
    add(std::make_shared<TeammateSayParser>(memory, sp, codec));
    add(std::make_shared<OpponentSayParser>(memory, sp, codec));
    add(std::make_shared<BallPlayerSayParser>(memory, sp, codec));
    add(std::make_shared<StaminaSayParser>(memory, sp, codec));
    add(std::make_shared<RecoverySayParser>(memory, sp, codec));
}

} // namespace lisan_al_gaib::agent::iso
