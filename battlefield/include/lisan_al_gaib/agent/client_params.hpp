#pragma once

#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/protocol/types.hpp"

#include <rcsc/geom/angle_deg.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/soccer_math.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lisan_al_gaib::agent {

inline constexpr int kHeteroUnknown = -1;
inline constexpr int kHeteroDefault = 0;
inline constexpr int kUnumUnknown = -1;
inline constexpr int kMaxPlayer = 11;

enum class SideId : std::int8_t {
    Left = 1,
    Neutral = 0,
    Right = -1,
};

[[nodiscard]] constexpr SideId to_side_id(protocol::Side s) noexcept {
    return (s == protocol::Side::Left) ? SideId::Left : SideId::Right;
}

[[nodiscard]] constexpr SideId opposite_side(SideId s) noexcept {
    return (s == SideId::Left) ? SideId::Right
         : (s == SideId::Right) ? SideId::Left
                                : SideId::Neutral;
}

enum class CardType : std::uint8_t {
    NoCard = 0,
    Yellow = 1,
    Red = 2,
};

struct GameTime {
    std::int64_t cycle = 0;
    std::int64_t stopped = 0;

    constexpr GameTime() = default;
    constexpr GameTime(std::int64_t c, std::int64_t s) : cycle(c), stopped(s) {}

    void assign(std::int64_t c, std::int64_t s) noexcept {
        cycle = c;
        stopped = s;
    }

    [[nodiscard]] constexpr bool operator==(const GameTime& o) const noexcept {
        return cycle == o.cycle && stopped == o.stopped;
    }
    [[nodiscard]] constexpr bool operator!=(const GameTime& o) const noexcept {
        return !(*this == o);
    }
};

struct AgentServerParams {
    // Field geometry & default physics (matching rcsc::ServerParam defaults)
    static constexpr double kDefaultPitchLength = 105.0;
    static constexpr double kDefaultPitchWidth = 68.0;
    static constexpr double kDefaultPitchMargin = 5.0;
    static constexpr double kDefaultCenterCircleR = 9.15;
    static constexpr double kDefaultPenaltyAreaLength = 16.5;
    static constexpr double kDefaultPenaltyAreaWidth = 40.32;
    static constexpr double kDefaultGoalAreaLength = 5.5;
    static constexpr double kDefaultGoalAreaWidth = 18.32;
    static constexpr double kDefaultGoalDepth = 2.44;
    static constexpr double kDefaultGoalPostRadius = 0.06;

    double goal_width = 14.02;
    double inertia_moment = 5.0;
    double player_size = 0.3;
    double player_decay = 0.4;
    double player_rand = 0.1;
    double player_weight = 60.0;
    double player_speed_max = 1.05;
    double player_accel_max = 1.0;

    double stamina_max = 8000.0;
    double stamina_inc_max = 45.0;
    double recover_init = 1.0;
    double recover_dec_thr = 0.3;
    double recover_min = 0.5;
    double recover_dec = 0.002;
    double effort_init = 1.0;
    double effort_dec_thr = 0.3;
    double effort_min = 0.6;
    double effort_dec = 0.005;
    double effort_inc_thr = 0.6;
    double effort_inc = 0.01;
    double kick_rand = 0.1;

    double ball_size = 0.085;
    double ball_decay = 0.94;
    double ball_rand = 0.05;
    double ball_weight = 0.2;
    double ball_speed_max = 3.0;
    double ball_accel_max = 2.7;

    double dash_power_rate = 0.006;
    double kick_power_rate = 0.027;
    double kickable_margin = 0.7;
    double catch_probability = 1.0;
    double catchable_area_l = 1.2;
    double catchable_area_w = 1.0;
    int catch_ban_cycle = 5;
    double max_catch_angle = 90.0;
    double min_catch_angle = -90.0;

    double max_power = 100.0;
    double min_power = -100.0;
    double max_moment = 180.0;
    double min_moment = -180.0;
    double max_neck_moment = 180.0;
    double min_neck_moment = -180.0;
    double max_neck_angle = 90.0;
    double min_neck_angle = -90.0;

    double visible_angle = 90.0;
    double visible_distance = 3.0;
    double audio_cut_dist = 50.0;
    double quantize_step = 0.1;
    double quantize_step_l = 0.01;

    int half_time = 300;
    int extra_half_time = 100;
    int simulator_step = 100;
    int sense_body_step = 100;
    int send_step = 150;
    int nr_normal_halfs = 2;
    int nr_extra_halfs = 2;
    bool synch_mode = false;
    int slow_down_factor = 1;

    int say_msg_size = 10;
    int hear_max = 1;
    int hear_inc = 1;
    int hear_decay = 1;
    int say_coach_cnt_max = 128;
    int say_coach_msg_size = 128;
    int freeform_wait_period = 600;
    int freeform_send_period = 20;

    int clang_win_size = 300;
    int clang_define_win = 1;
    int clang_meta_win = 1;
    int clang_advice_win = 1;
    int clang_info_win = 1;
    int clang_del_win = 1;
    int clang_rule_win = 1;

    double tackle_dist = 2.0;
    double tackle_back_dist = 0.0;
    double tackle_width = 1.25;
    double tackle_exponent = 6.0;
    int tackle_cycles = 10;
    double tackle_power_rate = 0.027;
    double max_tackle_power = 100.0;
    double max_back_tackle_power = 0.0;
    double tackle_rand_factor = 2.0;

    double foul_detect_probability = 0.5;
    double foul_exponent = 10.0;
    int foul_cycles = 5;

    double stamina_capacity = 130600.0;
    double max_dash_angle = 180.0;
    double min_dash_angle = -180.0;
    double dash_angle_step = 1.0;
    double side_dash_rate = 0.4;
    double back_dash_rate = 0.6;
    double max_dash_power = 100.0;
    double min_dash_power = -100.0;

    double extra_stamina = 50.0;
    double player_speed_max_min = 0.75;
    double offside_active_area_size = 2.5;
    double offside_kick_margin = 9.15;
    double goalie_max_moves = 2.0;
    int drop_ball_time = 100;
    double stop_ball_eps = 0.0;

    double dist_noise_rate = 0.0125;
    double focus_dist_noise_rate = 0.0125;
    double land_dist_noise_rate = 0.00125;
    double land_focus_dist_noise_rate = 0.00125;
    double max_focus_point_dist = 40.0;
    double max_focus_point_angle = 45.0;

    void apply(const protocol::ObsServerParam& obs);

    [[nodiscard]] double pitch_half_length() const noexcept { return kDefaultPitchLength * 0.5; }
    [[nodiscard]] double pitch_half_width() const noexcept { return kDefaultPitchWidth * 0.5; }
    [[nodiscard]] double goal_half_width() const noexcept { return goal_width * 0.5; }
    [[nodiscard]] double penalty_area_length() const noexcept { return kDefaultPenaltyAreaLength; }
    [[nodiscard]] double penalty_area_width() const noexcept { return kDefaultPenaltyAreaWidth; }
    [[nodiscard]] double goal_post_radius() const noexcept { return kDefaultGoalPostRadius; }

    [[nodiscard]] int actual_half_time() const noexcept {
        return half_time * 10;
    }
    [[nodiscard]] double recover_dec_thr_value() const noexcept {
        return recover_dec_thr * stamina_max;
    }
    [[nodiscard]] double effort_dec_thr_value() const noexcept {
        return effort_dec_thr * stamina_max;
    }
    [[nodiscard]] double effort_inc_thr_value() const noexcept {
        return effort_inc_thr * stamina_max;
    }
    [[nodiscard]] double default_kickable_area() const noexcept {
        return player_size + kickable_margin + ball_size;
    }
    [[nodiscard]] double catchable_area() const noexcept {
        return std::sqrt(std::pow(catchable_area_w * 0.5, 2) + std::pow(catchable_area_l, 2));
    }
    [[nodiscard]] double normalize_dash_power(double power) const noexcept {
        if (power < min_dash_power) return min_dash_power;
        if (power > max_dash_power) return max_dash_power;
        return power;
    }
    [[nodiscard]] double normalize_dash_angle(double dir) const noexcept {
        if (dir < min_dash_angle) return min_dash_angle;
        if (dir > max_dash_angle) return max_dash_angle;
        return dir;
    }
    [[nodiscard]] double discretize_dash_angle(double dir) const noexcept {
        return (dash_angle_step < 1.0e-10)
             ? dir
             : dash_angle_step * std::rint(dir / dash_angle_step);
    }
    [[nodiscard]] double dash_dir_rate(double dir) const noexcept {
        double d = discretize_dash_angle(normalize_dash_angle(dir));
        double r = (std::fabs(d) > 90.0
                    ? back_dash_rate - ((back_dash_rate - side_dash_rate)
                                        * (1.0 - (std::fabs(d) - 90.0) / 90.0))
                    : side_dash_rate + ((1.0 - side_dash_rate)
                                        * (1.0 - std::fabs(d) / 90.0)));
        if (r > 1.0) return 1.0;
        if (r < 0.0) return 0.0;
        return r;
    }
};

struct AgentPlayerParams {
    int player_types = 18;
    int subs_max = 3;
    int pt_max = 1;
    bool allow_mult_default_type = false;

    double player_speed_max_delta_min = 0.0;
    double player_speed_max_delta_max = 0.0;
    double stamina_inc_max_delta_factor = 0.0;
    double player_decay_delta_min = -0.1;
    double player_decay_delta_max = 0.1;
    double inertia_moment_delta_factor = 25.0;
    double dash_power_rate_delta_min = 0.0;
    double dash_power_rate_delta_max = 0.0;
    double player_size_delta_factor = -100.0;
    double kickable_margin_delta_min = -0.1;
    double kickable_margin_delta_max = 0.1;
    double kick_rand_delta_factor = 1.0;
    double extra_stamina_delta_min = 0.0;
    double extra_stamina_delta_max = 50.0;
    double effort_max_delta_factor = -0.004;
    double effort_min_delta_factor = -0.004;
    double new_dash_power_rate_delta_min = -0.0012;
    double new_dash_power_rate_delta_max = 0.0008;
    double new_stamina_inc_max_delta_factor = -6000.0;
    double kick_power_rate_delta_min = 0.0;
    double kick_power_rate_delta_max = 0.0;
    double foul_detect_probability_delta_factor = 0.0;
    double catchable_area_l_stretch_min = 1.0;
    double catchable_area_l_stretch_max = 1.3;

    void apply(const protocol::ObsPlayerParam& obs);
};

struct AgentPlayerType;

struct AgentStaminaModel {
    double stamina = 8000.0;
    double effort = 1.0;
    double recovery = 1.0;
    double capacity = -1.0;

    void init(const AgentPlayerType& pt, const AgentServerParams& sp) noexcept;
    void set_values(double s, double e, double r, double c) noexcept {
        stamina = s;
        effort = e;
        recovery = r;
        capacity = c;
    }
    void simulate_wait(const AgentPlayerType& pt, const AgentServerParams& sp) noexcept;
    void simulate_dash(const AgentPlayerType& pt, const AgentServerParams& sp, double dash_power) noexcept;
    [[nodiscard]] bool capacity_is_empty(const AgentServerParams& sp) const noexcept {
        return sp.stamina_capacity >= 0.0 && capacity <= 1.0e-5;
    }
};

struct AgentPlayerType {
    int id = kHeteroDefault;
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
    double kick_power_rate = 0.027;
    double foul_detect_probability = 0.5;
    double catchable_area_l_stretch = 1.0;

    double unum_far_length = 20.0;
    double unum_too_far_length = 40.0;
    double team_far_length = 125.0959631642844;
    double team_too_far_length = 125.0959631642844;
    double player_max_observation_length = 125.0959631642844;
    double ball_vel_far_length = 20.0;
    double ball_vel_too_far_length = 40.0;
    double ball_max_observation_length = 125.0959631642844;
    double flag_chg_far_length = 20.0;
    double flag_chg_too_far_length = 40.0;
    double flag_max_observation_length = 125.0959631642844;

    double dist_noise_rate = 0.0125;
    double focus_dist_noise_rate = 0.0125;
    double land_dist_noise_rate = 0.00125;
    double land_focus_dist_noise_rate = 0.00125;

    // Derived parameters (exact match to rcsc::PlayerType::initAdditionalParams)
    double kickable_area = 1.085;
    double reliable_catchable_dist = 0.0;
    double max_catchable_dist = 0.0;
    double real_speed_max = 1.0;
    double player_speed_max2 = 1.1025;
    double real_speed_max2 = 1.0;
    int cycles_to_reach_max_speed = -1;
    std::vector<double> dash_distance_table;

    void set_default(const AgentServerParams& sp);
    void apply(const protocol::ObsPlayerType& obs, const AgentServerParams& sp);
    void init_additional_params(const AgentServerParams& sp);

    [[nodiscard]] double max_catch_length(const AgentServerParams& sp) const noexcept {
        return catchable_area_l_stretch * sp.catchable_area_l;
    }
    [[nodiscard]] double reliable_catch_length(const AgentServerParams& sp) const noexcept {
        return (2.0 - catchable_area_l_stretch) * sp.catchable_area_l;
    }
    [[nodiscard]] double dash_rate(double effort) const noexcept {
        return effort * dash_power_rate;
    }
    [[nodiscard]] double dash_rate(double effort, double rel_dir, const AgentServerParams& sp) const noexcept {
        return dash_rate(effort) * sp.dash_dir_rate(rel_dir);
    }
    [[nodiscard]] double get_dash_power_to_keep_max_speed(const AgentServerParams& sp, double effort) const noexcept {
        double required_power = player_speed_max * (1.0 - player_decay);
        required_power /= (effort * dash_power_rate);
        return std::min(required_power, sp.max_dash_power);
    }
    [[nodiscard]] double get_dash_power_to_keep_max_speed(const AgentServerParams& sp) const noexcept {
        return get_dash_power_to_keep_max_speed(sp, effort_max);
    }
    [[nodiscard]] double get_one_step_stamina_consumption(const AgentServerParams& sp) const noexcept {
        return get_dash_power_to_keep_max_speed(sp, effort_max) - stamina_inc_max;
    }
    [[nodiscard]] double kick_rate(double ball_dist, double dir_diff, const AgentServerParams& sp) const noexcept {
        return kick_power_rate * (
            1.0
            - 0.25 * std::fabs(dir_diff) / 180.0
            - (0.25 * (ball_dist - sp.ball_size - player_size) / kickable_margin)
        );
    }
    [[nodiscard]] double effective_turn(double command_moment, double speed) const noexcept {
        return command_moment / (1.0 + inertia_moment * speed);
    }
    [[nodiscard]] rcsc::Vector2D inertia_point(
        const rcsc::Vector2D& initial_pos,
        const rcsc::Vector2D& initial_vel,
        int n_step
    ) const noexcept {
        return rcsc::inertia_n_step_point(initial_pos, initial_vel, n_step, player_decay);
    }
    [[nodiscard]] int cycles_to_reach_distance(double dash_dist) const;
};

class AgentPlayerTypeSet {
public:
    AgentPlayerTypeSet() = default;

    void reset_default_type(const AgentServerParams& sp);
    void insert(const AgentPlayerType& pt, const AgentPlayerParams& pp);
    [[nodiscard]] const AgentPlayerType* get(int id) const noexcept;
    [[nodiscard]] const AgentPlayerType& default_type() const noexcept { return default_type_; }

private:
    void create_dummy_type();

    AgentPlayerType default_type_;
    AgentPlayerType dummy_type_;
    std::map<int, AgentPlayerType> types_;
};

class AgentGameMode {
public:
    enum class Type : std::uint8_t {
        BeforeKickOff,
        TimeOver,
        PlayOn,
        KickOff_,
        KickIn_,
        FreeKick_,
        CornerKick_,
        GoalKick_,
        AfterGoal_,
        OffSide_,
        PenaltyKick_,
        FirstHalfOver,
        Pause,
        Human,
        FoulCharge_,
        FoulPush_,
        FoulMultipleAttacker_,
        FoulBallOut_,
        BackPass_,
        FreeKickFault_,
        CatchFault_,
        IndFreeKick_,
        PenaltySetup_,
        PenaltyReady_,
        PenaltyTaken_,
        PenaltyMiss_,
        PenaltyScore_,
        IllegalDefense_,
        PenaltyOnfield_,
        PenaltyFoul_,
        GoalieCatch_,
        ExtendHalf,
        ModeMax,
    };

    AgentGameMode() = default;

    bool update(std::string_view mode_str, const GameTime& current);

    [[nodiscard]] Type type() const noexcept { return type_; }
    [[nodiscard]] SideId side() const noexcept { return side_; }
    [[nodiscard]] const GameTime& time() const noexcept { return time_; }
    [[nodiscard]] int score_left() const noexcept { return score_left_; }
    [[nodiscard]] int score_right() const noexcept { return score_right_; }

    [[nodiscard]] bool is_server_cycle_stopped_mode() const noexcept;
    [[nodiscard]] bool is_game_end_mode() const noexcept { return type_ == Type::TimeOver; }
    [[nodiscard]] bool is_penalty_kick_mode() const noexcept;
    [[nodiscard]] bool is_teams_set_play(SideId team_side) const noexcept;
    [[nodiscard]] bool is_our_set_play(SideId our_side) const noexcept {
        return is_teams_set_play(our_side);
    }
    [[nodiscard]] bool is_their_set_play(SideId our_side) const noexcept {
        return is_teams_set_play(opposite_side(our_side));
    }
    [[nodiscard]] int server_play_mode_id() const noexcept;

private:
    std::pair<Type, SideId> parse(std::string_view mode_str);

    GameTime time_{-1, 0};
    Type type_ = Type::BeforeKickOff;
    SideId side_ = SideId::Neutral;
    int score_left_ = 0;
    int score_right_ = 0;
};

class AgentAudioCodec {
public:
    static constexpr double kErrorValue = -1000.0;

    AgentAudioCodec();

    void create_map(int shift);

    [[nodiscard]] bool decode_str_to_int64(std::string_view from, std::int64_t* to) const;
    [[nodiscard]] double decode_char_to_percentage(char ch) const;
    [[nodiscard]] bool decode_str5_to_pos_vel(
        std::string_view from,
        rcsc::Vector2D* pos,
        rcsc::Vector2D* vel
    ) const;
    [[nodiscard]] bool decode_str4_to_unum_pos(
        std::string_view from,
        int* unum,
        rcsc::Vector2D* pos
    ) const;

    [[nodiscard]] const std::unordered_map<char, int>& char_to_int_map() const noexcept {
        return char_to_int_;
    }
    [[nodiscard]] const std::vector<char>& int_to_char_map() const noexcept {
        return int_to_char_;
    }

private:
    [[nodiscard]] bool bit18_to_pos(std::int32_t bit18, rcsc::Vector2D* pos) const;
    [[nodiscard]] bool bit10_to_vel(std::int32_t bit10, rcsc::Vector2D* vel) const;

    std::string char_set_;
    std::unordered_map<char, int> char_to_int_;
    std::vector<char> int_to_char_;
};

} // namespace lisan_al_gaib::agent
