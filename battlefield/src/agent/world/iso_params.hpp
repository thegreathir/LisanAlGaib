#pragma once

#include "iso_common.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lisan_al_gaib::agent::iso {

// ============================================================================
// Instance-owned ServerParam (ZERO singletons, ZERO s-expression parsing)
// ============================================================================
class ServerParam {
public:
    static constexpr double DEFAULT_PITCH_LENGTH = 105.0;
    static constexpr double DEFAULT_PITCH_WIDTH = 68.0;
    static constexpr double DEFAULT_PITCH_MARGIN = 5.0;
    static constexpr double DEFAULT_CENTER_CIRCLE_R = 9.15;
    static constexpr double DEFAULT_PENALTY_AREA_LENGTH = 16.5;
    static constexpr double DEFAULT_PENALTY_AREA_WIDTH = 40.32;
    static constexpr double DEFAULT_GOAL_AREA_LENGTH = 5.5;
    static constexpr double DEFAULT_GOAL_AREA_WIDTH = 18.32;
    static constexpr double DEFAULT_GOAL_WIDTH = 14.02;
    static constexpr double DEFAULT_GOAL_DEPTH = 2.44;
    static constexpr double DEFAULT_GOAL_POST_RADIUS = 0.06;
    static constexpr double DEFAULT_STAMINA_MAX = 8000.0;
    static constexpr double DEFAULT_EFFORT_INIT = 1.0;
    static constexpr double DEFAULT_RECOVER_INIT = 1.0;

    ServerParam();
    void apply(const protocol::ObsServerParam& obs);

    // Raw & derived getters matching librcsc::ServerParam
    [[nodiscard]] double goalWidth() const noexcept { return M_goal_width; }
    [[nodiscard]] double goalHalfWidth() const noexcept { return M_goal_width * 0.5; }
    [[nodiscard]] double goalDepth() const noexcept { return DEFAULT_GOAL_DEPTH; }
    [[nodiscard]] double goalPostRadius() const noexcept { return DEFAULT_GOAL_POST_RADIUS; }
    [[nodiscard]] double pitchLength() const noexcept { return DEFAULT_PITCH_LENGTH; }
    [[nodiscard]] double pitchWidth() const noexcept { return DEFAULT_PITCH_WIDTH; }
    [[nodiscard]] double pitchHalfLength() const noexcept { return DEFAULT_PITCH_LENGTH * 0.5; }
    [[nodiscard]] double pitchHalfWidth() const noexcept { return DEFAULT_PITCH_WIDTH * 0.5; }
    [[nodiscard]] double pitchMargin() const noexcept { return DEFAULT_PITCH_MARGIN; }
    [[nodiscard]] double centerCircleR() const noexcept { return DEFAULT_CENTER_CIRCLE_R; }
    [[nodiscard]] double penaltyAreaLength() const noexcept { return DEFAULT_PENALTY_AREA_LENGTH; }
    [[nodiscard]] double penaltyAreaWidth() const noexcept { return DEFAULT_PENALTY_AREA_WIDTH; }
    [[nodiscard]] double penaltyAreaHalfWidth() const noexcept { return DEFAULT_PENALTY_AREA_WIDTH * 0.5; }
    [[nodiscard]] double goalAreaLength() const noexcept { return DEFAULT_GOAL_AREA_LENGTH; }
    [[nodiscard]] double goalAreaWidth() const noexcept { return DEFAULT_GOAL_AREA_WIDTH; }
    [[nodiscard]] double goalAreaHalfWidth() const noexcept { return DEFAULT_GOAL_AREA_WIDTH * 0.5; }
    [[nodiscard]] double ourPenaltyAreaLineX() const noexcept { return -pitchHalfLength() + penaltyAreaLength(); }
    [[nodiscard]] double theirPenaltyAreaLineX() const noexcept { return pitchHalfLength() - penaltyAreaLength(); }
    [[nodiscard]] double ourTeamGoalLineX() const noexcept { return -pitchHalfLength(); }
    [[nodiscard]] double theirTeamGoalLineX() const noexcept { return pitchHalfLength(); }
    [[nodiscard]] Vector2D ourTeamGoalPos() const noexcept { return Vector2D(-pitchHalfLength(), 0.0); }
    [[nodiscard]] Vector2D theirTeamGoalPos() const noexcept { return Vector2D(pitchHalfLength(), 0.0); }
    [[nodiscard]] Line2D ourPenaltyAreaLine() const noexcept {
        return Line2D(Vector2D(ourPenaltyAreaLineX(), -10.0), Vector2D(ourPenaltyAreaLineX(), 10.0));
    }

    [[nodiscard]] double defaultInertiaMoment() const noexcept { return M_inertia_moment; }
    [[nodiscard]] double defaultPlayerSize() const noexcept { return M_player_size; }
    [[nodiscard]] double defaultPlayerDecay() const noexcept { return M_player_decay; }
    [[nodiscard]] double playerRand() const noexcept { return M_player_rand; }
    [[nodiscard]] double playerWeight() const noexcept { return M_player_weight; }
    [[nodiscard]] double defaultPlayerSpeedMax() const noexcept { return M_player_speed_max; }
    [[nodiscard]] double playerAccelMax() const noexcept { return M_player_accel_max; }
    [[nodiscard]] double staminaMax() const noexcept { return M_stamina_max; }
    [[nodiscard]] double defaultStaminaIncMax() const noexcept { return M_stamina_inc_max; }
    [[nodiscard]] double recoverInit() const noexcept { return M_recover_init; }
    [[nodiscard]] double recoverDecThr() const noexcept { return M_recover_dec_thr; }
    [[nodiscard]] double recoverMin() const noexcept { return M_recover_min; }
    [[nodiscard]] double recoverDec() const noexcept { return M_recover_dec; }
    [[nodiscard]] double effortInit() const noexcept { return M_effort_init; }
    [[nodiscard]] double defaultEffortMax() const noexcept { return M_effort_init; }
    [[nodiscard]] double effortDecThr() const noexcept { return M_effort_dec_thr; }
    [[nodiscard]] double defaultEffortMin() const noexcept { return M_effort_min; }
    [[nodiscard]] double effortDec() const noexcept { return M_effort_dec; }
    [[nodiscard]] double effortIncThr() const noexcept { return M_effort_inc_thr; }
    [[nodiscard]] double effortInc() const noexcept { return M_effort_inc; }
    [[nodiscard]] double defaultKickRand() const noexcept { return M_kick_rand; }

    [[nodiscard]] double ballSize() const noexcept { return M_ball_size; }
    [[nodiscard]] double ballDecay() const noexcept { return M_ball_decay; }
    [[nodiscard]] double ballRand() const noexcept { return M_ball_rand; }
    [[nodiscard]] double ballWeight() const noexcept { return M_ball_weight; }
    [[nodiscard]] double ballSpeedMax() const noexcept { return M_ball_speed_max; }
    [[nodiscard]] double ballAccelMax() const noexcept { return M_ball_accel_max; }

    [[nodiscard]] double defaultDashPowerRate() const noexcept { return M_dash_power_rate; }
    [[nodiscard]] double kickPowerRate() const noexcept { return M_kick_power_rate; }
    [[nodiscard]] double defaultKickableMargin() const noexcept { return M_kickable_margin; }
    [[nodiscard]] double defaultKickableArea() const noexcept { return M_player_size + M_kickable_margin + M_ball_size; }
    [[nodiscard]] double defaultRealSpeedMax() const noexcept { return M_real_speed_max; }
    [[nodiscard]] double catchProbability() const noexcept { return M_catch_probability; }
    [[nodiscard]] double catchAreaLength() const noexcept { return M_catchable_area_l; }
    [[nodiscard]] double catchAreaWidth() const noexcept { return M_catchable_area_w; }
    [[nodiscard]] double catchableArea() const noexcept { return M_catchable_area; }
    [[nodiscard]] int catchBanCycle() const noexcept { return M_catch_ban_cycle; }
    [[nodiscard]] double maxCatchAngle() const noexcept { return M_max_catch_angle; }
    [[nodiscard]] double minCatchAngle() const noexcept { return M_min_catch_angle; }

    [[nodiscard]] double maxPower() const noexcept { return M_max_power; }
    [[nodiscard]] double minPower() const noexcept { return M_min_power; }
    [[nodiscard]] double maxMoment() const noexcept { return M_max_moment; }
    [[nodiscard]] double minMoment() const noexcept { return M_min_moment; }
    [[nodiscard]] double maxNeckMoment() const noexcept { return M_max_neck_moment; }
    [[nodiscard]] double minNeckMoment() const noexcept { return M_min_neck_moment; }
    [[nodiscard]] double maxNeckAngle() const noexcept { return M_max_neck_angle; }
    [[nodiscard]] double minNeckAngle() const noexcept { return M_min_neck_angle; }

    [[nodiscard]] double visibleAngle() const noexcept { return M_visible_angle; }
    [[nodiscard]] double visibleDistance() const noexcept { return M_visible_distance; }
    [[nodiscard]] double audioCutDist() const noexcept { return M_audio_cut_dist; }
    [[nodiscard]] double distQuantizeStep() const noexcept { return M_quantize_step; }
    [[nodiscard]] double landmarkDistQuantizeStep() const noexcept { return M_quantize_step_l; }
    [[nodiscard]] double cornerKickMargin() const noexcept { return M_corner_kick_margin; }
    [[nodiscard]] bool useOffside() const noexcept { return M_use_offside; }
    [[nodiscard]] bool kickoffOffside() const noexcept { return M_kickoff_offside; }

    [[nodiscard]] double windDir() const noexcept { return M_wind_dir; }
    [[nodiscard]] double windForce() const noexcept { return M_wind_force; }
    [[nodiscard]] double windRand() const noexcept { return M_wind_rand; }
    [[nodiscard]] double windWeight() const noexcept { return M_wind_weight; }
    [[nodiscard]] bool windNone() const noexcept { return M_wind_none; }
    [[nodiscard]] bool useWindRandom() const noexcept { return M_wind_random; }

    [[nodiscard]] int halfTime() const noexcept { return M_half_time; }
    [[nodiscard]] int extraHalfTime() const noexcept { return M_extra_half_time; }
    [[nodiscard]] int actualHalfTime() const noexcept { return M_half_time * 10; }
    [[nodiscard]] int actualExtraHalfTime() const noexcept { return M_extra_half_time * 10; }
    [[nodiscard]] int nrNormalHalfs() const noexcept { return M_nr_normal_halfs; }
    [[nodiscard]] int nrExtraHalfs() const noexcept { return M_nr_extra_halfs; }
    [[nodiscard]] int simulatorStep() const noexcept { return M_simulator_step; }
    [[nodiscard]] int senseBodyStep() const noexcept { return M_sense_body_step; }
    [[nodiscard]] int sendStep() const noexcept { return M_send_step; }
    [[nodiscard]] bool synchMode() const noexcept { return M_synch_mode; }
    [[nodiscard]] int synchOffset() const noexcept { return M_synch_offset; }
    [[nodiscard]] int synchSeeOffset() const noexcept { return M_synch_see_offset; }
    [[nodiscard]] int slowDownFactor() const noexcept { return M_slow_down_factor; }

    [[nodiscard]] int playerSayMsgSize() const noexcept { return M_say_msg_size; }
    [[nodiscard]] int coachSayMsgSize() const noexcept { return M_say_coach_msg_size; }
    [[nodiscard]] int coachSayCountMax() const noexcept { return M_say_coach_cnt_max; }
    [[nodiscard]] int freeformWaitPeriod() const noexcept { return M_freeform_wait_period; }
    [[nodiscard]] int freeformSendPeriod() const noexcept { return M_freeform_send_period; }

    [[nodiscard]] int dropBallTime() const noexcept { return M_drop_ball_time; }
    [[nodiscard]] int pointToBan() const noexcept { return M_point_to_ban; }
    [[nodiscard]] int pointToDuration() const noexcept { return M_point_to_duration; }

    [[nodiscard]] bool keepawayMode() const noexcept { return M_keepaway; }
    [[nodiscard]] double keepawayLength() const noexcept { return M_keepaway_length; }
    [[nodiscard]] double keepawayWidth() const noexcept { return M_keepaway_width; }

    [[nodiscard]] double tackleDist() const noexcept { return M_tackle_dist; }
    [[nodiscard]] double tackleBackDist() const noexcept { return M_tackle_back_dist; }
    [[nodiscard]] double tackleWidth() const noexcept { return M_tackle_width; }
    [[nodiscard]] double tackleExponent() const noexcept { return M_tackle_exponent; }
    [[nodiscard]] int tackleCycles() const noexcept { return M_tackle_cycles; }
    [[nodiscard]] double tacklePowerRate() const noexcept { return M_tackle_power_rate; }
    [[nodiscard]] double maxTacklePower() const noexcept { return M_max_tackle_power; }
    [[nodiscard]] double maxBackTacklePower() const noexcept { return M_max_back_tackle_power; }
    [[nodiscard]] double tackleRandFactor() const noexcept { return M_tackle_rand_factor; }
    [[nodiscard]] double foulDetectProbability() const noexcept { return M_foul_detect_probability; }
    [[nodiscard]] double foulExponent() const noexcept { return M_foul_exponent; }
    [[nodiscard]] int foulCycles() const noexcept { return M_foul_cycles; }

    [[nodiscard]] int penReadyWait() const noexcept { return M_pen_ready_wait; }
    [[nodiscard]] int penTakenWait() const noexcept { return M_pen_taken_wait; }
    [[nodiscard]] double penDistX() const noexcept { return M_pen_dist_x; }
    [[nodiscard]] bool penAllowMultKicks() const noexcept { return M_pen_allow_mult_kicks; }
    [[nodiscard]] double penMaxGoalieDistX() const noexcept { return M_pen_max_goalie_dist_x; }

    [[nodiscard]] double staminaCapacity() const noexcept { return M_stamina_capacity; }
    [[nodiscard]] double maxDashAngle() const noexcept { return M_max_dash_angle; }
    [[nodiscard]] double minDashAngle() const noexcept { return M_min_dash_angle; }
    [[nodiscard]] double dashAngleStep() const noexcept { return M_dash_angle_step; }
    [[nodiscard]] double sideDashRate() const noexcept { return M_side_dash_rate; }
    [[nodiscard]] double backDashRate() const noexcept { return M_back_dash_rate; }
    [[nodiscard]] double maxDashPower() const noexcept { return M_max_dash_power; }
    [[nodiscard]] double minDashPower() const noexcept { return M_min_dash_power; }
    [[nodiscard]] double defaultExtraStamina() const noexcept { return M_extra_stamina; }
    [[nodiscard]] double playerSpeedMaxMin() const noexcept { return M_player_speed_max_min; }

    [[nodiscard]] double distNoiseRate() const noexcept { return M_dist_noise_rate; }
    [[nodiscard]] double focusDistNoiseRate() const noexcept { return M_focus_dist_noise_rate; }
    [[nodiscard]] double landDistNoiseRate() const noexcept { return M_land_dist_noise_rate; }
    [[nodiscard]] double landFocusDistNoiseRate() const noexcept { return M_land_focus_dist_noise_rate; }
    [[nodiscard]] double maxFocusPointDist() const noexcept { return M_max_focus_point_dist; }
    [[nodiscard]] double maxFocusPointAngle() const noexcept { return M_max_focus_point_angle; }

    [[nodiscard]] double recoverDecThrValue() const noexcept { return M_recover_dec_thr * M_stamina_max; }
    [[nodiscard]] double effortDecThrValue() const noexcept { return M_effort_dec_thr * M_stamina_max; }
    [[nodiscard]] double effortIncThrValue() const noexcept { return M_effort_inc_thr * M_stamina_max; }

    [[nodiscard]] double normalizePower(const double& power) const noexcept {
        if (power < M_min_power) return M_min_power;
        if (power > M_max_power) return M_max_power;
        return power;
    }
    [[nodiscard]] double normalizeDashPower(const double& power) const noexcept {
        if (power < M_min_dash_power) return M_min_dash_power;
        if (power > M_max_dash_power) return M_max_dash_power;
        return power;
    }
    [[nodiscard]] double normalizeDashAngle(const double& dir) const noexcept {
        if (dir < M_min_dash_angle) return M_min_dash_angle;
        if (dir > M_max_dash_angle) return M_max_dash_angle;
        return dir;
    }
    [[nodiscard]] double discretizeDashAngle(const double& dir) const noexcept {
        return (M_dash_angle_step < 1.0e-10) ? dir : M_dash_angle_step * std::rint(dir / M_dash_angle_step);
    }
    [[nodiscard]] double dashDirRate(const double& dir) const noexcept {
        const double d = discretizeDashAngle(normalizeDashAngle(dir));
        const double r = (std::fabs(d) > 90.0
            ? M_back_dash_rate - ((M_back_dash_rate - M_side_dash_rate) * (1.0 - (std::fabs(d) - 90.0) / 90.0))
            : M_side_dash_rate + ((1.0 - M_side_dash_rate) * (1.0 - std::fabs(d) / 90.0)));
        return min_max(0.0, r, 1.0);
    }
    [[nodiscard]] double normalizeMoment(const double& moment) const noexcept {
        if (moment < M_min_moment) return M_min_moment;
        if (moment > M_max_moment) return M_max_moment;
        return moment;
    }
    [[nodiscard]] double normalizeNeckMoment(const double& moment) const noexcept {
        if (moment < M_min_neck_moment) return M_min_neck_moment;
        if (moment > M_max_neck_moment) return M_max_neck_moment;
        return moment;
    }
    [[nodiscard]] double normalizeNeckAngle(const double& angle) const noexcept {
        if (angle < M_min_neck_angle) return M_min_neck_angle;
        if (angle > M_max_neck_angle) return M_max_neck_angle;
        return angle;
    }
    [[nodiscard]] int ballMoveStep(const double& first_ball_speed, const double& ball_move_dist) const noexcept {
        return static_cast<int>(std::ceil(calc_length_geom_series(first_ball_speed, ball_move_dist, M_ball_decay)));
    }
    [[nodiscard]] double firstBallSpeed(const double& ball_move_dist, const int total_step) const noexcept {
        return calc_first_term_geom_series(ball_move_dist, M_ball_decay, total_step);
    }

    // Conversion to AgentServerParams (for KickTableData creation)
    [[nodiscard]] AgentServerParams to_agent_server_params() const noexcept;

private:
    void setAdditionalParam();

    double M_goal_width = 14.02;
    double M_inertia_moment = 5.0;
    double M_player_size = 0.3;
    double M_player_decay = 0.4;
    double M_player_rand = 0.1;
    double M_player_weight = 60.0;
    double M_player_speed_max = 1.05;
    double M_player_accel_max = 1.0;

    double M_stamina_max = 8000.0;
    double M_stamina_inc_max = 45.0;
    double M_recover_init = 1.0;
    double M_recover_dec_thr = 0.3;
    double M_recover_min = 0.5;
    double M_recover_dec = 0.002;
    double M_effort_init = 1.0;
    double M_effort_dec_thr = 0.3;
    double M_effort_min = 0.6;
    double M_effort_dec = 0.005;
    double M_effort_inc_thr = 0.6;
    double M_effort_inc = 0.01;
    double M_kick_rand = 0.1;

    double M_ball_size = 0.085;
    double M_ball_decay = 0.94;
    double M_ball_rand = 0.05;
    double M_ball_weight = 0.2;
    double M_ball_speed_max = 3.0;
    double M_ball_accel_max = 2.7;

    double M_dash_power_rate = 0.006;
    double M_kick_power_rate = 0.027;
    double M_kickable_margin = 0.7;
    double M_catch_probability = 1.0;
    double M_catchable_area_l = 1.2;
    double M_catchable_area_w = 1.0;
    int M_catch_ban_cycle = 5;
    double M_max_catch_angle = 90.0;
    double M_min_catch_angle = -90.0;

    double M_max_power = 100.0;
    double M_min_power = -100.0;
    double M_max_moment = 180.0;
    double M_min_moment = -180.0;
    double M_max_neck_moment = 180.0;
    double M_min_neck_moment = -180.0;
    double M_max_neck_angle = 90.0;
    double M_min_neck_angle = -90.0;

    double M_visible_angle = 90.0;
    double M_visible_distance = 3.0;
    double M_audio_cut_dist = 50.0;
    double M_quantize_step = 0.1;
    double M_quantize_step_l = 0.01;
    double M_corner_kick_margin = 1.0;
    bool M_use_offside = true;
    bool M_kickoff_offside = true;

    double M_wind_dir = 0.0;
    double M_wind_force = 0.0;
    double M_wind_rand = 0.0;
    double M_wind_weight = 10000.0;
    bool M_wind_none = false;
    bool M_wind_random = false;

    int M_half_time = 300;
    int M_extra_half_time = 100;
    int M_nr_normal_halfs = 2;
    int M_nr_extra_halfs = 2;
    int M_simulator_step = 100;
    int M_sense_body_step = 100;
    int M_send_step = 150;
    bool M_synch_mode = false;
    int M_synch_offset = 60;
    int M_synch_see_offset = 0;
    int M_slow_down_factor = 1;

    int M_say_msg_size = 10;
    int M_say_coach_cnt_max = 128;
    int M_say_coach_msg_size = 128;
    int M_freeform_wait_period = 600;
    int M_freeform_send_period = 20;

    int M_drop_ball_time = 100;
    int M_point_to_ban = 5;
    int M_point_to_duration = 20;

    bool M_keepaway = false;
    double M_keepaway_length = 20.0;
    double M_keepaway_width = 20.0;

    double M_tackle_dist = 2.0;
    double M_tackle_back_dist = 0.0;
    double M_tackle_width = 1.25;
    double M_tackle_exponent = 6.0;
    int M_tackle_cycles = 10;
    double M_tackle_power_rate = 0.027;
    double M_max_tackle_power = 100.0;
    double M_max_back_tackle_power = 0.0;
    double M_tackle_rand_factor = 2.0;
    double M_foul_detect_probability = 0.5;
    double M_foul_exponent = 10.0;
    int M_foul_cycles = 5;

    int M_pen_ready_wait = 10;
    int M_pen_taken_wait = 150;
    double M_pen_dist_x = 42.5;
    bool M_pen_allow_mult_kicks = true;
    double M_pen_max_goalie_dist_x = 14.0;

    double M_stamina_capacity = 130600.0;
    double M_max_dash_angle = 180.0;
    double M_min_dash_angle = -180.0;
    double M_dash_angle_step = 1.0;
    double M_side_dash_rate = 0.4;
    double M_back_dash_rate = 0.6;
    double M_max_dash_power = 100.0;
    double M_min_dash_power = -100.0;
    double M_extra_stamina = 50.0;
    double M_player_speed_max_min = 0.75;

    double M_dist_noise_rate = 0.0125;
    double M_focus_dist_noise_rate = 0.0125;
    double M_land_dist_noise_rate = 0.00125;
    double M_land_focus_dist_noise_rate = 0.00125;
    double M_max_focus_point_dist = 40.0;
    double M_max_focus_point_angle = 45.0;

    // Derived
    double M_catchable_area = 0.0;
    double M_real_speed_max = 1.0;
};

// ============================================================================
// Instance-owned PlayerParam (ZERO singletons, ZERO s-expression parsing)
// ============================================================================
class PlayerParam {
public:
    PlayerParam() = default;
    void apply(const protocol::ObsPlayerParam& obs);

    [[nodiscard]] int playerTypes() const noexcept { return M_player_types; }
    [[nodiscard]] int subsMax() const noexcept { return M_subs_max; }
    [[nodiscard]] int ptMax() const noexcept { return M_pt_max; }
    [[nodiscard]] bool allowMultDefaultType() const noexcept { return M_allow_mult_default_type; }
    [[nodiscard]] double kickableMarginDeltaMin() const noexcept { return M_kickable_margin_delta_min; }
    [[nodiscard]] double kickableMarginDeltaMax() const noexcept { return M_kickable_margin_delta_max; }

    [[nodiscard]] AgentPlayerParams to_agent_player_params() const noexcept;

private:
    int M_player_types = 18;
    int M_subs_max = 3;
    int M_pt_max = 1;
    bool M_allow_mult_default_type = false;
    double M_kickable_margin_delta_min = -0.1;
    double M_kickable_margin_delta_max = 0.1;
};

class PlayerType;

// ============================================================================
// Instance-owned StaminaModel (ZERO singletons — uses PlayerType's ServerParam*)
// ============================================================================
class StaminaModel {
public:
    explicit StaminaModel(const ServerParam* sp = nullptr) noexcept
        : M_sp(sp),
          M_stamina(ServerParam::DEFAULT_STAMINA_MAX),
          M_effort(ServerParam::DEFAULT_EFFORT_INIT),
          M_recovery(ServerParam::DEFAULT_RECOVER_INIT),
          M_capacity(-1.0) {}

    void setServerParam(const ServerParam* sp) noexcept { M_sp = sp; }
    void init(const PlayerType& player_type);

    [[nodiscard]] double stamina() const noexcept { return M_stamina; }
    [[nodiscard]] double recovery() const noexcept { return M_recovery; }
    [[nodiscard]] double effort() const noexcept { return M_effort; }
    [[nodiscard]] double capacity() const noexcept { return M_capacity; }
    [[nodiscard]] bool capacityIsEmpty() const noexcept {
        return M_capacity <= 1.0e-5 && M_capacity >= 0.0;
    }

    void updateBySenseBody(
        double sensed_stamina,
        double sensed_effort,
        double sensed_capacity,
        const GameTime& current,
        const ServerParam& SP
    );

    const StaminaModel& setValues(double s, double e, double r, double c) noexcept {
        M_stamina = s;
        M_effort = e;
        M_recovery = r;
        M_capacity = c;
        return *this;
    }
    const StaminaModel& setStamina(double s) noexcept { M_stamina = s; return *this; }
    const StaminaModel& setEffort(double e) noexcept { M_effort = e; return *this; }
    const StaminaModel& setRecovery(double r) noexcept { M_recovery = r; return *this; }
    const StaminaModel& setCapacity(double c) noexcept { M_capacity = c; return *this; }

    void simulateWait(const PlayerType& player_type);
    void simulateWaits(const PlayerType& player_type, int n_wait);
    void simulateDash(const PlayerType& player_type, const double& dash_power);
    void simulateDash(const PlayerType& player_type, double left_dash_power, double right_dash_power);
    void simulateDashes(const PlayerType& player_type, int n_dash, const double& dash_power);
    void simulate(const PlayerType& player_type, int n_wait, int n_dash, const double& dash_power);

    [[nodiscard]] double getSafetyDashPower(
        const PlayerType& player_type,
        double dash_power,
        double stamina_buffer = 1.0
    ) const;

private:
    const ServerParam* M_sp = nullptr;
    double M_stamina;
    double M_effort;
    double M_recovery;
    double M_capacity;
};

// ============================================================================
// Instance-owned PlayerType (ZERO singletons — stores const ServerParam* M_sp)
// ============================================================================
class PlayerType {
public:
    explicit PlayerType(const ServerParam* sp = nullptr);
    PlayerType(const PlayerType& other, int id);

    void setServerParam(const ServerParam* sp) noexcept { M_sp = sp; }
    [[nodiscard]] const ServerParam& sp() const noexcept { return *M_sp; }

    void setDefault(const ServerParam& sp);
    void apply(const protocol::ObsPlayerType& obs, const ServerParam& sp);
    void initAdditionalParams();

    [[nodiscard]] int id() const noexcept { return M_id; }
    [[nodiscard]] double playerSpeedMax() const noexcept { return M_player_speed_max; }
    [[nodiscard]] double staminaIncMax() const noexcept { return M_stamina_inc_max; }
    [[nodiscard]] double playerDecay() const noexcept { return M_player_decay; }
    [[nodiscard]] double inertiaMoment() const noexcept { return M_inertia_moment; }
    [[nodiscard]] double dashPowerRate() const noexcept { return M_dash_power_rate; }
    [[nodiscard]] double playerSize() const noexcept { return M_player_size; }
    [[nodiscard]] double kickableMargin() const noexcept { return M_kickable_margin; }
    [[nodiscard]] double kickRand() const noexcept { return M_kick_rand; }
    [[nodiscard]] double extraStamina() const noexcept { return M_extra_stamina; }
    [[nodiscard]] double effortMax() const noexcept { return M_effort_max; }
    [[nodiscard]] double effortMin() const noexcept { return M_effort_min; }
    [[nodiscard]] double kickPowerRate() const noexcept { return M_kick_power_rate; }
    [[nodiscard]] double foulDetectProbability() const noexcept { return M_foul_detect_probability; }
    [[nodiscard]] double catchAreaLengthStretch() const noexcept { return M_catchable_area_l_stretch; }

    [[nodiscard]] double unumFarLength() const noexcept { return M_unum_far_length; }
    [[nodiscard]] double unumTooFarLength() const noexcept { return M_unum_too_far_length; }
    [[nodiscard]] double teamFarLength() const noexcept { return M_team_far_length; }
    [[nodiscard]] double teamTooFarLength() const noexcept { return M_team_too_far_length; }
    [[nodiscard]] double playerMaxObservationLength() const noexcept { return M_player_max_observation_length; }
    [[nodiscard]] double ballVelFarLength() const noexcept { return M_ball_vel_far_length; }
    [[nodiscard]] double ballVelTooFarLength() const noexcept { return M_ball_vel_too_far_length; }
    [[nodiscard]] double ballMaxObservationLength() const noexcept { return M_ball_max_observation_length; }
    [[nodiscard]] double flagChgFarLength() const noexcept { return M_flag_chg_far_length; }
    [[nodiscard]] double flagChgTooFarLength() const noexcept { return M_flag_chg_too_far_length; }
    [[nodiscard]] double flagMaxObservationLength() const noexcept { return M_flag_max_observation_length; }
    [[nodiscard]] double distNoiseRate() const noexcept { return M_dist_noise_rate; }
    [[nodiscard]] double focusDistNoiseRate() const noexcept { return M_focus_dist_noise_rate; }
    [[nodiscard]] double landDistNoiseRate() const noexcept { return M_land_dist_noise_rate; }
    [[nodiscard]] double landFocusDistNoiseRate() const noexcept { return M_land_focus_dist_noise_rate; }

    [[nodiscard]] const ServerParam& serverParam() const noexcept { return *M_sp; }
    [[nodiscard]] double kickableArea() const noexcept { return M_kickable_area; }
    [[nodiscard]] double maxCatchLength() const noexcept { return M_catchable_area_l_stretch * M_sp->catchAreaLength(); }
    [[nodiscard]] double reliableCatchLength() const noexcept { return (2.0 - M_catchable_area_l_stretch) * M_sp->catchAreaLength(); }
    [[nodiscard]] double reliableCatchableDist() const noexcept { return M_reliable_catchable_dist; }
    [[nodiscard]] double reliableCatchableDist(double prob) const;
    [[nodiscard]] double maxCatchableDist() const noexcept { return M_max_catchable_dist; }
    [[nodiscard]] double getCatchProbability(
        const Vector2D& player_pos,
        const AngleDeg& player_body,
        const Vector2D& ball_pos,
        double dist_buf = 0.055,
        double dir_buf = 0.5
    ) const;

    [[nodiscard]] double realSpeedMax() const noexcept { return M_real_speed_max; }
    [[nodiscard]] double playerSpeedMax2() const noexcept { return M_player_speed_max2; }
    [[nodiscard]] double realSpeedMax2() const noexcept { return M_real_speed_max2; }
    [[nodiscard]] const std::vector<double>& dashDistanceTable() const noexcept { return M_dash_distance_table; }

    [[nodiscard]] int getMaxDashCyclesSavingRecovery(
        const double& dash_power,
        const double& current_stamina,
        const double& current_recovery
    ) const;
    [[nodiscard]] int cyclesToReachMaxSpeed(const double& dash_power) const;
    [[nodiscard]] int cyclesToReachMaxSpeed() const noexcept { return M_cycles_to_reach_max_speed; }
    [[nodiscard]] int cyclesToReachDistance(double dash_dist) const;
    [[nodiscard]] double timeToReachDistance(double dash_dist) const;
    [[nodiscard]] double getMovableDistance(std::size_t step) const;
    [[nodiscard]] bool canOverSpeedMax(const double& dash_power, const double& effort) const noexcept {
        return std::fabs(dash_power) * dashPowerRate() * effort > playerSpeedMax() * (1.0 - playerDecay());
    }
    [[nodiscard]] double getDashPowerToKeepMaxSpeed(const double& effort) const;
    [[nodiscard]] double getDashPowerToKeepMaxSpeed() const { return getDashPowerToKeepMaxSpeed(effortMax()); }
    [[nodiscard]] double getDashPowerToKeepSpeed(const double& speed, const double& effort) const noexcept {
        return speed * ((1.0 - playerDecay()) / (dashPowerRate() * effort));
    }
    [[nodiscard]] double getOneStepStaminaComsumption() const {
        return getDashPowerToKeepMaxSpeed(effortMax()) - staminaIncMax();
    }
    [[nodiscard]] double kickRate(const double& ball_dist, const double& dir_diff) const;
    [[nodiscard]] double dashRate(const double& effort) const noexcept { return effort * dashPowerRate(); }
    [[nodiscard]] double dashRate(const double& effort, const double& rel_dir) const;
    [[nodiscard]] double effectiveTurn(const double& command_moment, const double& speed) const noexcept {
        return command_moment / (1.0 + inertiaMoment() * speed);
    }
    [[nodiscard]] double finalSpeed(const double& dash_power, const double& effort) const noexcept {
        return std::min(playerSpeedMax(), std::fabs(dash_power) * dashPowerRate() * effort / (1.0 - playerDecay()));
    }
    [[nodiscard]] double inertiaTravel(const double& initial_vel, int n_step) const noexcept {
        return inertia_n_step_distance(initial_vel, n_step, playerDecay());
    }
    [[nodiscard]] Vector2D inertiaTravel(const Vector2D& initial_vel, int n_step) const noexcept {
        return inertia_n_step_point(Vector2D(0.0, 0.0), initial_vel, n_step, playerDecay());
    }
    [[nodiscard]] Vector2D inertiaPoint(const Vector2D& initial_pos, const Vector2D& initial_vel, int n_step) const noexcept {
        return inertia_n_step_point(initial_pos, initial_vel, n_step, playerDecay());
    }
    [[nodiscard]] double inertiaFinalTravel(const double& initial_vel) const noexcept {
        return inertia_final_distance(initial_vel, playerDecay());
    }
    [[nodiscard]] Vector2D inertiaFinalPoint(const Vector2D& initial_pos, const Vector2D& initial_vel) const noexcept {
        return inertia_final_point(initial_pos, initial_vel, playerDecay());
    }
    bool normalizeAccel(const Vector2D& velocity, const AngleDeg& accel_angle, double* accel_mag) const;
    bool normalizeAccel(const Vector2D& velocity, Vector2D* accel) const;

private:
    [[nodiscard]] double getCatchProbability(double dist) const;

    const ServerParam* M_sp = nullptr;
    int M_id = Hetero_Default;
    double M_player_speed_max = 1.05;
    double M_stamina_inc_max = 45.0;
    double M_player_decay = 0.4;
    double M_inertia_moment = 5.0;
    double M_dash_power_rate = 0.006;
    double M_player_size = 0.3;
    double M_kickable_margin = 0.7;
    double M_kick_rand = 0.1;
    double M_extra_stamina = 50.0;
    double M_effort_max = 1.0;
    double M_effort_min = 0.6;
    double M_kick_power_rate = 0.027;
    double M_foul_detect_probability = 0.5;
    double M_catchable_area_l_stretch = 1.0;

    double M_unum_far_length = 20.0;
    double M_unum_too_far_length = 40.0;
    double M_team_far_length = 125.0959631642844;
    double M_team_too_far_length = 125.0959631642844;
    double M_player_max_observation_length = 125.0959631642844;
    double M_ball_vel_far_length = 20.0;
    double M_ball_vel_too_far_length = 40.0;
    double M_ball_max_observation_length = 125.0959631642844;
    double M_flag_chg_far_length = 20.0;
    double M_flag_chg_too_far_length = 40.0;
    double M_flag_max_observation_length = 125.0959631642844;

    double M_dist_noise_rate = 0.0125;
    double M_focus_dist_noise_rate = 0.0125;
    double M_land_dist_noise_rate = 0.00125;
    double M_land_focus_dist_noise_rate = 0.00125;

    double M_kickable_area = 1.085;
    double M_reliable_catchable_dist = 0.0;
    double M_max_catchable_dist = 0.0;
    double M_real_speed_max = 1.0;
    double M_player_speed_max2 = 1.1025;
    double M_real_speed_max2 = 1.0;
    int M_cycles_to_reach_max_speed = -1;
    std::vector<double> M_dash_distance_table;
};

// ============================================================================
// Instance-owned PlayerTypeSet (ZERO singletons)
// ============================================================================
class PlayerTypeSet {
public:
    using Map = std::map<int, PlayerType>;

    explicit PlayerTypeSet(const ServerParam* sp = nullptr);

    void setServerParam(const ServerParam* sp) noexcept { M_sp = sp; }
    void resetDefaultType();
    void insert(const PlayerType& param, int max_player_types);
    [[nodiscard]] const PlayerType* get(int id) const noexcept;
    [[nodiscard]] const PlayerType& defaultType() const noexcept { return M_default_type; }
    [[nodiscard]] const Map& playerTypeMap() const noexcept { return M_player_type_map; }

private:
    void createDummyType();

    const ServerParam* M_sp = nullptr;
    PlayerType M_default_type;
    PlayerType M_dummy_type;
    Map M_player_type_map;
};

// ============================================================================
// Instance-owned AudioCodec (ZERO singletons — full librcsc AudioCodec parity)
// ============================================================================
class AudioCodec {
public:
    using CharToIntCont = std::unordered_map<char, int>;
    using IntToCharCont = std::vector<char>;
    static constexpr double ERROR_VALUE = std::numeric_limits<double>::max();

    AudioCodec();
    void createMap(int shift);

    [[nodiscard]] const CharToIntCont& charToIntMap() const noexcept { return M_char_to_int_map; }
    [[nodiscard]] const IntToCharCont& intToCharMap() const noexcept { return M_int_to_char_map; }

    bool encodeInt64ToStr(const std::int64_t& ival, int len, std::string& to) const;
    bool decodeStrToInt64(const std::string& from, std::int64_t* to) const;
    char encodePercentageToChar(const double& value) const;
    double decodeCharToPercentage(char ch) const;

    bool encodePosVelToStr5(const Vector2D& pos, const Vector2D& vel, std::string& to, const ServerParam& sp) const;
    bool decodeStr5ToPosVel(const std::string& from, Vector2D* pos, Vector2D* vel, const ServerParam& sp) const;
    bool encodePosToStr3(const Vector2D& pos, std::string& to) const;
    bool decodeStr3ToPos(const std::string& from, Vector2D* pos) const;
    bool encodeUnumPosToStr4(int unum, const Vector2D& pos, std::string& to) const;
    bool decodeStr4ToUnumPos(const std::string& from, int* unum, Vector2D* pos) const;
    std::string encodeCoordToStr2(const double& xy, const double& norm_factor) const;
    double decodeStr2ToCoord(char ch1, char ch2, const double& norm_factor) const;
    std::string encodePosToStr4(const Vector2D& pos) const;
    Vector2D decodeStr4ToPos(const std::string& from) const;
    char encodeSpeedToChar(const double& xy) const;
    double decodeCharToSpeed(char ch) const;

    static char unum2hex(int unum);
    static int hex2unum(char hex);

private:
    std::int32_t posToBit18(const Vector2D& pos) const;
    void bit18ToPos(const std::int32_t& val, Vector2D* pos) const;
    std::int32_t posToBit19(const Vector2D& pos) const;
    void bit19ToPos(const std::int32_t& val, Vector2D* pos) const;
    std::int32_t posVelToBit31(const Vector2D& pos, const Vector2D& vel, const ServerParam& sp) const;
    void bit31ToPosVel(const std::int32_t& val, Vector2D* pos, Vector2D* vel, const ServerParam& sp) const;

    std::string M_char_set;
    CharToIntCont M_char_to_int_map;
    IntToCharCont M_int_to_char_map;
};

// ============================================================================
// Instance-owned AudioMemory (exact librcsc::AudioMemory parity)
// ============================================================================
class AudioMemory {
public:
    struct Ball {
        int sender_;
        Vector2D pos_;
        Vector2D vel_;
        Ball(int sender, const Vector2D& pos, const Vector2D& vel)
            : sender_(sender), pos_(pos), vel_(vel) {}
    };
    struct Pass {
        int sender_;
        int receiver_;
        Vector2D receive_pos_;
        Pass(int sender, int receiver, const Vector2D& pos)
            : sender_(sender), receiver_(receiver), receive_pos_(pos) {}
    };
    struct OurIntercept {
        int sender_;
        int interceptor_;
        int cycle_;
        OurIntercept(int sender, int interceptor, int cycle)
            : sender_(sender), interceptor_(interceptor), cycle_(cycle) {}
    };
    struct OppIntercept {
        int sender_;
        int interceptor_;
        int cycle_;
        OppIntercept(int sender, int interceptor, int cycle)
            : sender_(sender), interceptor_(interceptor), cycle_(cycle) {}
    };
    struct Goalie {
        int sender_;
        Vector2D pos_;
        AngleDeg body_;
        Goalie(int sender, const Vector2D& pos, const AngleDeg& body)
            : sender_(sender), pos_(pos), body_(body) {}
    };
    struct Player {
        int sender_;
        int unum_;
        Vector2D pos_;
        double body_;
        double stamina_;
        Player(int sender, int unum, const Vector2D& pos, const double& body = -360.0, const double& stamina = -1.0)
            : sender_(sender), unum_(unum), pos_(pos), body_(body), stamina_(stamina) {}
    };
    struct OffsideLine {
        int sender_;
        double x_;
        OffsideLine(int sender, const double& x) : sender_(sender), x_(x) {}
    };
    struct DefenseLine {
        int sender_;
        double x_;
        DefenseLine(int sender, const double& x) : sender_(sender), x_(x) {}
    };
    struct WaitRequest {
        int sender_;
        explicit WaitRequest(int sender) : sender_(sender) {}
    };
    struct Setplay {
        int sender_;
        int wait_step_;
        Setplay(int sender, int wait_step) : sender_(sender), wait_step_(wait_step) {}
    };
    struct PassRequest {
        int sender_;
        Vector2D pos_;
        PassRequest(int sender, const Vector2D& pos) : sender_(sender), pos_(pos) {}
    };
    struct RunRequest {
        int sender_;
        int runner_;
        Vector2D pos_;
        RunRequest(int sender, int runner, const Vector2D& pos) : sender_(sender), runner_(runner), pos_(pos) {}
    };
    struct Stamina {
        int sender_;
        double rate_;
        Stamina(int sender, const double& rate) : sender_(sender), rate_(rate) {}
    };
    struct Recovery {
        int sender_;
        double rate_;
        Recovery(int sender, const double& rate) : sender_(sender), rate_(rate) {}
    };
    struct StaminaCapacity {
        int sender_;
        double rate_;
        StaminaCapacity(int sender, const double& rate) : sender_(sender), rate_(rate) {}
    };
    struct Dribble {
        int sender_;
        Vector2D target_;
        int queue_count_;
        Dribble(int sender, const Vector2D& target, int queue_count)
            : sender_(sender), target_(target), queue_count_(queue_count) {}
    };
    struct FreeMessage {
        int sender_;
        std::string message_;
        FreeMessage(int sender, const std::string& message) : sender_(sender), message_(message) {}
    };

    using PlayerRecord = std::deque<std::pair<GameTime, Player>>;

    AudioMemory() = default;

    [[nodiscard]] const GameTime& time() const noexcept { return M_time; }
    [[nodiscard]] const std::vector<Ball>& ball() const noexcept { return M_ball; }
    [[nodiscard]] const GameTime& ballTime() const noexcept { return M_ball_time; }
    [[nodiscard]] const std::vector<Pass>& pass() const noexcept { return M_pass; }
    [[nodiscard]] const GameTime& passTime() const noexcept { return M_pass_time; }
    [[nodiscard]] const std::vector<OurIntercept>& ourIntercept() const noexcept { return M_our_intercept; }
    [[nodiscard]] const GameTime& ourInterceptTime() const noexcept { return M_our_intercept_time; }
    [[nodiscard]] const std::vector<OppIntercept>& oppIntercept() const noexcept { return M_opp_intercept; }
    [[nodiscard]] const GameTime& oppInterceptTime() const noexcept { return M_opp_intercept_time; }
    [[nodiscard]] const std::vector<Goalie>& goalie() const noexcept { return M_goalie; }
    [[nodiscard]] const GameTime& goalieTime() const noexcept { return M_goalie_time; }
    [[nodiscard]] const std::vector<Player>& player() const noexcept { return M_player; }
    [[nodiscard]] const GameTime& playerTime() const noexcept { return M_player_time; }
    [[nodiscard]] const std::vector<OffsideLine>& offsideLine() const noexcept { return M_offside_line; }
    [[nodiscard]] const GameTime& offsideLineTime() const noexcept { return M_offside_line_time; }
    [[nodiscard]] const std::vector<DefenseLine>& defenseLine() const noexcept { return M_defense_line; }
    [[nodiscard]] const GameTime& defenseLineTime() const noexcept { return M_defense_line_time; }
    [[nodiscard]] const std::vector<WaitRequest>& waitRequest() const noexcept { return M_wait_request; }
    [[nodiscard]] const GameTime& waitRequestTime() const noexcept { return M_wait_request_time; }
    [[nodiscard]] const std::vector<Setplay>& setplay() const noexcept { return M_setplay; }
    [[nodiscard]] const GameTime& setplayTime() const noexcept { return M_setplay_time; }
    [[nodiscard]] const std::vector<PassRequest>& passRequest() const noexcept { return M_pass_request; }
    [[nodiscard]] const GameTime& passRequestTime() const noexcept { return M_pass_request_time; }
    [[nodiscard]] const std::vector<RunRequest>& runRequest() const noexcept { return M_run_request; }
    [[nodiscard]] const GameTime& runRequestTime() const noexcept { return M_run_request_time; }
    [[nodiscard]] const std::vector<Stamina>& stamina() const noexcept { return M_stamina; }
    [[nodiscard]] const GameTime& staminaTime() const noexcept { return M_stamina_time; }
    [[nodiscard]] const std::vector<Recovery>& recovery() const noexcept { return M_recovery; }
    [[nodiscard]] const GameTime& recoveryTime() const noexcept { return M_recovery_time; }
    [[nodiscard]] const std::vector<StaminaCapacity>& staminaCapacity() const noexcept { return M_stamina_capacity; }
    [[nodiscard]] const GameTime& staminaCapacityTime() const noexcept { return M_stamina_capacity_time; }
    [[nodiscard]] const std::vector<Dribble>& dribble() const noexcept { return M_dribble; }
    [[nodiscard]] const GameTime& dribbleTime() const noexcept { return M_dribble_time; }
    [[nodiscard]] const std::vector<FreeMessage>& freeMessage() const noexcept { return M_free_message; }
    [[nodiscard]] const GameTime& freeMessageTime() const noexcept { return M_free_message_time; }
    [[nodiscard]] const PlayerRecord& playerRecord() const noexcept { return M_player_record; }

    void setBall(int sender, const Vector2D& pos, const Vector2D& vel, const GameTime& current);
    void setPass(int sender, int receiver, const Vector2D& pos, const GameTime& current);
    void setIntercept(int sender, int interceptor, int cycle, const GameTime& current);
    void setOpponentGoalie(int sender, const Vector2D& pos, const AngleDeg& body, const GameTime& current);
    void setPlayer(int sender, int unum, const Vector2D& pos, const GameTime& current);
    void setPlayer(int sender, int unum, const Vector2D& pos, const double& body, const double& stamina, const GameTime& current);
    void setOffsideLine(int sender, const double& offside_line_x, const GameTime& current);
    void setDefenseLine(int sender, const double& defense_line_x, const GameTime& current);
    void setWaitRequest(int sender, const GameTime& current);
    void setSetplay(int sender, int wait_step, const GameTime& current);
    void setPassRequest(int sender, const Vector2D& pos, const GameTime& current);
    void setRunRequest(int sender, int runner, const Vector2D& pos, const GameTime& current);
    void setStamina(int sender, const double& rate, const GameTime& current);
    void setRecovery(int sender, const double& rate, const GameTime& current);
    void setStaminaCapacity(int sender, const double& rate, const GameTime& current);
    void setDribbleTarget(int sender, const Vector2D& pos, int queue_count, const GameTime& current);
    void setFreeMessage(int sender, const std::string& msg, const GameTime& current);

private:
    void setPlayerRecord(int sender, int unum, const Vector2D& pos, const double& body, const double& stamina, const GameTime& current);

    GameTime M_time{-1, 0};
    std::vector<Ball> M_ball;
    GameTime M_ball_time{-1, 0};
    std::vector<Pass> M_pass;
    GameTime M_pass_time{-1, 0};
    std::vector<OurIntercept> M_our_intercept;
    GameTime M_our_intercept_time{-1, 0};
    std::vector<OppIntercept> M_opp_intercept;
    GameTime M_opp_intercept_time{-1, 0};
    std::vector<Goalie> M_goalie;
    GameTime M_goalie_time{-1, 0};
    std::vector<Player> M_player;
    GameTime M_player_time{-1, 0};
    std::vector<OffsideLine> M_offside_line;
    GameTime M_offside_line_time{-1, 0};
    std::vector<DefenseLine> M_defense_line;
    GameTime M_defense_line_time{-1, 0};
    std::vector<WaitRequest> M_wait_request;
    GameTime M_wait_request_time{-1, 0};
    std::vector<Setplay> M_setplay;
    GameTime M_setplay_time{-1, 0};
    std::vector<PassRequest> M_pass_request;
    GameTime M_pass_request_time{-1, 0};
    std::vector<RunRequest> M_run_request;
    GameTime M_run_request_time{-1, 0};
    std::vector<Stamina> M_stamina;
    GameTime M_stamina_time{-1, 0};
    std::vector<Recovery> M_recovery;
    GameTime M_recovery_time{-1, 0};
    std::vector<StaminaCapacity> M_stamina_capacity;
    GameTime M_stamina_capacity_time{-1, 0};
    std::vector<Dribble> M_dribble;
    GameTime M_dribble_time{-1, 0};
    std::vector<FreeMessage> M_free_message;
    GameTime M_free_message_time{-1, 0};
    PlayerRecord M_player_record;
};

// ============================================================================
// SayMessage base class (instance-owned, ZERO singletons)
// ============================================================================
class SayMessage {
public:
    using Ptr = std::shared_ptr<SayMessage>;
    virtual ~SayMessage() = default;
    [[nodiscard]] virtual char header() const = 0;
    [[nodiscard]] virtual int length() const = 0;
    virtual bool appendTo(std::string& to, const ServerParam& sp, const AudioCodec& codec) const = 0;
    virtual std::ostream& printDebug(std::ostream& os) const = 0;
};

// ============================================================================
// SayMessageParser & FreeformMessageParser (instance-owned, ZERO singletons)
// ============================================================================
class SayMessageParser {
public:
    using Ptr = std::shared_ptr<SayMessageParser>;
    virtual ~SayMessageParser() = default;
    [[nodiscard]] virtual char header() const = 0;
    virtual int parse(int sender, const double& dir, const char* msg, const GameTime& current) = 0;
};

class FreeformMessageParser {
public:
    using Ptr = std::shared_ptr<FreeformMessageParser>;
    explicit FreeformMessageParser(const std::string& type) : M_type(type) {}
    virtual ~FreeformMessageParser() = default;
    [[nodiscard]] const std::string& type() const noexcept { return M_type; }
    virtual int parse(const char* msg) = 0;
private:
    std::string M_type;
};

// Registers all 20 standard HELIOS Base SayMessageParsers into target map (using instance-owned sp & codec)
void register_standard_say_parsers(
    std::unordered_map<char, SayMessageParser::Ptr>& parsers,
    std::shared_ptr<AudioMemory> memory,
    const ServerParam* sp,
    const AudioCodec* codec
);

} // namespace lisan_al_gaib::agent::iso
