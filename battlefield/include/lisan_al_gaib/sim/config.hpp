#pragma once

#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace lisan_al_gaib::sim {

inline constexpr double kEps = 1.0e-10;
inline constexpr double kPitchLength = 105.0;
inline constexpr double kPitchWidth = 68.0;
inline constexpr double kPitchMargin = 5.0;
inline constexpr double kCenterCircleR = 9.15;
inline constexpr double kPenaltyAreaLength = 16.5;
inline constexpr double kPenaltyAreaWidth = 40.32;
inline constexpr double kGoalAreaLength = 5.5;
inline constexpr double kGoalAreaWidth = 18.32;
inline constexpr double kGoalDepth = 2.44;
inline constexpr double kPenaltySpotDist = 11.0;
inline constexpr double kCornerArcR = 1.0;
inline constexpr double kKickOffClearDistance = kCenterCircleR;
inline constexpr int kTimeDeltaMs = 10;

// Wire-conversion fidelity helper: formats double with 6 significant digits
// matching std::ostream default precision and parses back to exact IEEE-754 double,
// also returning whether wire representation had no decimal point / exponent (ParamTag::Int64).
struct WireNumeric {
    protocol::ParamTag tag = protocol::ParamTag::F64;
    std::int64_t int_val = 0;
    double f64_val = 0.0;
};

[[nodiscard]] WireNumeric to_wire_numeric(double v);
[[nodiscard]] double round_wire_f64(double v);
[[nodiscard]] std::string format_wire_double(double v);

struct ServerParams {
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
    bool team_actuator_noise = false;
    double prand_factor_l = 1.0;
    double prand_factor_r = 1.0;
    double kick_rand_factor_l = 1.0;
    double kick_rand_factor_r = 1.0;

    double ball_size = 0.085;
    double ball_decay = 0.94;
    double ball_rand = 0.05;
    double ball_weight = 0.2;
    double ball_speed_max = 3.0;
    double ball_accel_max = 2.7;

    double dash_power_rate = 0.006;
    double kick_power_rate = 0.027;
    double kickable_margin = 0.7;
    double control_radius = 2.0;

    double catch_probability = 1.0;
    double catchable_area_l = 1.2;
    double catchable_area_w = 1.0;
    int goalie_max_moves = 2;

    double maxpower = 100.0;
    double minpower = -100.0;
    double maxmoment = 180.0;
    double minmoment = -180.0;
    double maxneckmoment = 180.0;
    double minneckmoment = -180.0;
    double maxneckang = 90.0;
    double minneckang = -90.0;

    double visible_angle = 90.0;
    double visible_distance = 3.0;
    double audio_cut_dist = 50.0;

    double quantize_step = 0.1;
    double quantize_step_l = 0.01;

    double ckick_margin = 1.0;
    double wind_dir = 0.0;
    double wind_force = 0.0;
    double wind_ang = 0.0;
    double wind_rand = 0.0;
    bool wind_none = false;
    bool wind_random = false;

    int half_time = 300; // in seconds; raw cycles = half_time * 10
    int drop_ball_time = 100;
    int port = 6000;
    int coach_port = 6001;
    int olcoach_port = 6002;
    int say_coach_cnt_max = 128;
    int say_coach_msg_size = 128;
    int clang_win_size = 300;
    int clang_define_win = 1;
    int clang_meta_win = 1;
    int clang_advice_win = 1;
    int clang_info_win = 1;
    int clang_mess_delay = 50;
    int clang_mess_per_cycle = 1;

    int hear_max = 1;
    int hear_inc = 1;
    int hear_decay = 1;

    int catch_ban_cycle = 5;
    int slow_down_factor = 1;

    bool use_offside = true;
    bool forbid_kick_off_offside = true;
    double offside_kick_margin = 9.15;

    bool coach = false;
    bool coach_w_referee = false;
    bool old_coach_hear = false;

    int send_vi_step = 100;
    int start_goal_l = 0;
    int start_goal_r = 0;
    bool fullstate_l = false;
    bool fullstate_r = false;

    double slowness_on_top_for_left_team = 1.0;
    double slowness_on_top_for_right_team = 1.0;

    bool keepaway = false;
    double keepaway_length = 20.0;
    double keepaway_width = 20.0;

    bool keepaway_logging = true;
    std::string keepaway_log_dir = "./";
    std::string keepaway_log_fixed_name = "rcssserver";
    bool keepaway_log_fixed = false;
    bool keepaway_log_dated = true;
    int keepaway_start = -1;

    int nr_normal_halfs = 2;
    int nr_extra_halfs = 2;
    bool penalty_shoot_outs = true;

    int pen_before_setup_wait = 10;
    int pen_setup_wait = 70;
    int pen_ready_wait = 10;
    int pen_taken_wait = 150;
    int pen_nr_kicks = 5;
    int pen_max_extra_kicks = 5;
    double pen_dist_x = 42.5;
    bool pen_random_winner = false;
    double pen_max_goalie_dist_x = 14.0;
    bool pen_allow_mult_kicks = true;
    bool pen_coach_moves_players = true;

    double tackle_dist = 2.0;
    double tackle_back_dist = 0.0;
    double tackle_width = 1.25;
    double tackle_exponent = 6.0;
    int tackle_cycles = 10;
    double tackle_power_rate = 0.027;

    int freeform_wait_period = 600;
    int freeform_send_period = 20;

    bool free_kick_faults = true;
    bool back_passes = true;

    bool proper_goal_kicks = false;
    double stopped_ball_vel = 0.01;
    int max_goal_kicks = 3;

    int clang_del_win = 1;
    int clang_rule_win = 1;

    bool auto_mode = false;
    int kick_off_wait = 100;
    int connect_wait = 300;
    int game_over_wait = 100;
    std::string team_l_start;
    std::string team_r_start;

    int simulator_step = 100;
    int send_step = 150;
    int recv_step = 10;
    int sense_body_step = 100;

    int say_msg_size = 10;
    bool send_comms = false;
    bool text_logging = true;
    bool game_logging = true;
    int game_log_version = 6;
    std::string text_log_dir = "./";
    std::string game_log_dir = "./";
    std::string text_log_fixed_name = "rcssserver";
    std::string game_log_fixed_name = "rcssserver";
    bool text_log_fixed = false;
    bool game_log_fixed = false;
    bool text_log_dated = true;
    bool game_log_dated = true;
    std::string log_date_format = "%Y%m%d%H%M%S-";
    bool log_times = false;
    bool record_messages = false;
    int text_log_compression = 0;
    int game_log_compression = 0;
    bool profile = false;

    int point_to_ban = 5;
    int point_to_duration = 20;

    double offside_active_area_size = 2.5;
    std::string landmark_file = "~/.rcssserver-landmark.xml";
    bool verbose = false;
    bool synch_mode = false;
    int synch_offset = 60;
    int synch_micro_sleep = 1;

    double ball_stuck_area = 3.0;
    std::string coach_msg_file;

    double max_tackle_power = 100.0;
    double max_back_tackle_power = 0.0;
    double player_speed_max_min = 0.75;
    double extra_stamina = 50.0;
    int synch_see_offset = 0;
    int max_monitors = -1;

    int extra_half_time = 100;
    double stamina_capacity = 130600.0;
    double max_dash_angle = 180.0;
    double min_dash_angle = -180.0;
    double dash_angle_step = 1.0;
    double side_dash_rate = 0.4;
    double back_dash_rate = 0.7;
    double max_dash_power = 100.0;
    double min_dash_power = 0.0;

    double tackle_rand_factor = 2.0;
    double foul_detect_probability = 0.5;
    double foul_exponent = 10.0;
    int foul_cycles = 5;
    bool golden_goal = false;

    double red_card_probability = 0.0;

    int illegal_defense_duration = 20;
    int illegal_defense_number = 0;
    double illegal_defense_dist_x = 16.5;
    double illegal_defense_width = 40.32;
    std::string fixed_teamname_l;
    std::string fixed_teamname_r;

    double max_catch_angle = 90.0;
    double min_catch_angle = -90.0;

    // v19 Gaussian observation params
    double dist_noise_rate = 0.0125;
    double focus_dist_noise_rate = 0.0125;
    double land_dist_noise_rate = 0.00125;
    double land_focus_dist_noise_rate = 0.00125;

    // Internal/long-kick defaults
    double long_kick_power_factor = 2.0;
    int long_kick_delay = 2;

    // Profile E1 deterministic reference options (version 1000)
    int random_seed = -1;
    bool deterministic_mode = true;

    // Derived accessors matching rcssserver ServerParam
    [[nodiscard]] int half_time_cycles() const noexcept { return half_time * 10; }
    [[nodiscard]] int extra_half_time_cycles() const noexcept { return extra_half_time * 10; }
    [[nodiscard]] int lcm_step() const noexcept;
    [[nodiscard]] double kickable_area() const noexcept { return player_size + kickable_margin + ball_size; }
    [[nodiscard]] double control_radius_width() const noexcept { return control_radius - player_size; }

    [[nodiscard]] protocol::ObsServerParam to_obs_server_param(int version = 18) const;
};

struct PlayerParams {
    int player_types = 18;
    int subs_max = 3;
    int pt_max = 1;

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

    int random_seed = -1;

    double new_dash_power_rate_delta_min = -0.0012;
    double new_dash_power_rate_delta_max = 0.0008;
    double new_stamina_inc_max_delta_factor = -6000.0;

    bool allow_mult_default_type = false;

    double kick_power_rate_delta_min = 0.0;
    double kick_power_rate_delta_max = 0.0;
    double foul_detect_probability_delta_factor = 0.0;

    double catchable_area_l_stretch_min = 1.0;
    double catchable_area_l_stretch_max = 1.3;

    [[nodiscard]] protocol::ObsPlayerParam to_obs_player_param(int version = 18) const;
};

struct MatchConfig {
    ServerParams server;
    PlayerParams player;
    std::int32_t seed = 0;

    // Applies server_d_e1.conf style overlay text (`server::key = val`, `player::key = val`)
    void apply_overlay_text(std::string_view conf_text);

    // Validates Profile E1 competition-legal invariants and seed bounds [0, 2147483647]
    void validate_competition_legal() const;
};

} // namespace lisan_al_gaib::sim
