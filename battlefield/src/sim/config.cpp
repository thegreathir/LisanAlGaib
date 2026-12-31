#include "lisan_al_gaib/sim/config.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace lisan_al_gaib::sim {

namespace {

std::string trim(std::string_view sv) {
    std::size_t s = 0;
    while (s < sv.size() && (sv[s] == ' ' || sv[s] == '\t' || sv[s] == '\r' || sv[s] == '\n')) {
        ++s;
    }
    std::size_t e = sv.size();
    while (e > s && (sv[e - 1] == ' ' || sv[e - 1] == '\t' || sv[e - 1] == '\r' || sv[e - 1] == '\n')) {
        --e;
    }
    return std::string(sv.substr(s, e - s));
}

std::string strip_c_comments(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool in_block = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (in_block) {
            if (i + 1 < text.size() && text[i] == '*' && text[i + 1] == '/') {
                in_block = false;
                ++i;
            }
            continue;
        }
        if (i + 1 < text.size() && text[i] == '/' && text[i + 1] == '*') {
            in_block = true;
            ++i;
            continue;
        }
        if (text[i] == '#') {
            while (i < text.size() && text[i] != '\n') ++i;
            if (i < text.size()) out.push_back('\n');
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

bool parse_bool_val(const std::string& val) {
    if (val == "true" || val == "on" || val == "1") return true;
    if (val == "false" || val == "off" || val == "0") return false;
    throw std::runtime_error("Invalid boolean value in server config: " + val);
}

std::string unquote_str(const std::string& val) {
    if (val.size() >= 2 &&
        ((val.front() == '\'' && val.back() == '\'') ||
         (val.front() == '"' && val.back() == '"'))) {
        return val.substr(1, val.size() - 2);
    }
    return val;
}

protocol::ParamEntry make_int_entry(std::string key, std::int64_t v) {
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::Int64, v};
}

// In rcssserver v8+ s-expression wire format, booleans are serialized as 0 or 1 (integers)
protocol::ParamEntry make_bool_as_int_entry(std::string key, bool v) {
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::Int64, std::int64_t{v ? 1 : 0}};
}

protocol::ParamEntry make_double_entry(std::string key, double v) {
    const WireNumeric wn = to_wire_numeric(v);
    if (wn.tag == protocol::ParamTag::Int64) {
        return protocol::ParamEntry{std::move(key), protocol::ParamTag::Int64, wn.int_val};
    }
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::F64, wn.f64_val};
}

protocol::ParamEntry make_str_entry(std::string key, std::string v) {
    return protocol::ParamEntry{std::move(key), protocol::ParamTag::Str, std::move(v)};
}

} // namespace

std::string format_wire_double(double v) {
    // Matches C++ std::ostream default precision (6 significant digits, general format, C locale)
    char buf[64];
    const int n = std::snprintf(buf, sizeof(buf), "%.6g", v);
    if (n <= 0 || static_cast<std::size_t>(n) >= sizeof(buf)) {
        throw std::runtime_error("format_wire_double snprintf failed");
    }
    return std::string(buf, static_cast<std::size_t>(n));
}

WireNumeric to_wire_numeric(double v) {
    const std::string s = format_wire_double(v);
    const bool has_float_syntax = (s.find('.') != std::string::npos) ||
                                  (s.find('e') != std::string::npos) ||
                                  (s.find('E') != std::string::npos);
    if (!has_float_syntax) {
        std::int64_t iv = 0;
        const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), iv);
        if (ec == std::errc{} && ptr == s.data() + s.size()) {
            // Preserve -0 as f64 if string is "-0"
            if (s != "-0") {
                return WireNumeric{protocol::ParamTag::Int64, iv, static_cast<double>(iv)};
            }
        }
    }
    char* end = nullptr;
    const double parsed = std::strtod(s.c_str(), &end);
    return WireNumeric{protocol::ParamTag::F64, 0, parsed};
}

double round_wire_f64(double v) {
    return to_wire_numeric(v).f64_val;
}

int ServerParams::lcm_step() const noexcept {
    // Matches ServerParam::setSlowDownFactor():
    // lcm(sim_step, lcm(send_step, lcm(recv_step, lcm(sense_body_step, lcm(send_vi_step, 1000)))))?
    // Actually rcssserver computes lcm(sim, send, recv, sense_body, send_vi)
    int v = std::lcm(simulator_step, send_step);
    v = std::lcm(v, recv_step);
    v = std::lcm(v, sense_body_step);
    v = std::lcm(v, send_vi_step);
    return v;
}

protocol::ObsServerParam ServerParams::to_obs_server_param(int version) const {
    // Exact lexicographical key order matching rcssserver ServerParam::verMap() (std::map<std::string, unsigned int>)
    protocol::ObsServerParam out;
    auto& e = out.entries;
    e.reserve(172);

    e.push_back(make_double_entry("audio_cut_dist", audio_cut_dist));
    e.push_back(make_bool_as_int_entry("auto_mode", auto_mode));
    e.push_back(make_double_entry("back_dash_rate", back_dash_rate));
    e.push_back(make_bool_as_int_entry("back_passes", back_passes));
    e.push_back(make_double_entry("ball_accel_max", ball_accel_max));
    e.push_back(make_double_entry("ball_decay", ball_decay));
    e.push_back(make_double_entry("ball_rand", ball_rand));
    e.push_back(make_double_entry("ball_size", ball_size));
    e.push_back(make_double_entry("ball_speed_max", ball_speed_max));
    e.push_back(make_double_entry("ball_stuck_area", ball_stuck_area));
    e.push_back(make_double_entry("ball_weight", ball_weight));
    e.push_back(make_int_entry("catch_ban_cycle", catch_ban_cycle));
    e.push_back(make_double_entry("catch_probability", catch_probability));
    e.push_back(make_double_entry("catchable_area_l", catchable_area_l));
    e.push_back(make_double_entry("catchable_area_w", catchable_area_w));
    e.push_back(make_double_entry("ckick_margin", ckick_margin));
    e.push_back(make_int_entry("clang_advice_win", clang_advice_win));
    e.push_back(make_int_entry("clang_define_win", clang_define_win));
    e.push_back(make_int_entry("clang_del_win", clang_del_win));
    e.push_back(make_int_entry("clang_info_win", clang_info_win));
    e.push_back(make_int_entry("clang_mess_delay", clang_mess_delay));
    e.push_back(make_int_entry("clang_mess_per_cycle", clang_mess_per_cycle));
    e.push_back(make_int_entry("clang_meta_win", clang_meta_win));
    e.push_back(make_int_entry("clang_rule_win", clang_rule_win));
    e.push_back(make_int_entry("clang_win_size", clang_win_size));
    e.push_back(make_bool_as_int_entry("coach", coach));
    if (version >= 999) {
        e.push_back(make_str_entry("coach_msg_file", coach_msg_file));
    }
    e.push_back(make_int_entry("coach_port", coach_port));
    e.push_back(make_bool_as_int_entry("coach_w_referee", coach_w_referee));
    e.push_back(make_int_entry("connect_wait", connect_wait));
    e.push_back(make_double_entry("control_radius", control_radius));
    e.push_back(make_double_entry("dash_angle_step", dash_angle_step));
    e.push_back(make_double_entry("dash_power_rate", dash_power_rate));
    if (version >= 19) {
        e.push_back(make_double_entry("dist_noise_rate", dist_noise_rate));
    }
    e.push_back(make_int_entry("drop_ball_time", drop_ball_time));
    e.push_back(make_double_entry("effort_dec", effort_dec));
    e.push_back(make_double_entry("effort_dec_thr", effort_dec_thr));
    e.push_back(make_double_entry("effort_inc", effort_inc));
    e.push_back(make_double_entry("effort_inc_thr", effort_inc_thr));
    e.push_back(make_double_entry("effort_init", effort_init));
    e.push_back(make_double_entry("effort_min", effort_min));
    e.push_back(make_int_entry("extra_half_time", extra_half_time));
    e.push_back(make_double_entry("extra_stamina", extra_stamina));
    e.push_back(make_str_entry("fixed_teamname_l", fixed_teamname_l));
    e.push_back(make_str_entry("fixed_teamname_r", fixed_teamname_r));
    if (version >= 19) {
        e.push_back(make_double_entry("focus_dist_noise_rate", focus_dist_noise_rate));
    }
    e.push_back(make_bool_as_int_entry("forbid_kick_off_offside", forbid_kick_off_offside));
    e.push_back(make_int_entry("foul_cycles", foul_cycles));
    e.push_back(make_double_entry("foul_detect_probability", foul_detect_probability));
    e.push_back(make_double_entry("foul_exponent", foul_exponent));
    e.push_back(make_bool_as_int_entry("free_kick_faults", free_kick_faults));
    e.push_back(make_int_entry("freeform_send_period", freeform_send_period));
    e.push_back(make_int_entry("freeform_wait_period", freeform_wait_period));
    e.push_back(make_bool_as_int_entry("fullstate_l", fullstate_l));
    e.push_back(make_bool_as_int_entry("fullstate_r", fullstate_r));
    e.push_back(make_int_entry("game_log_compression", game_log_compression));
    e.push_back(make_bool_as_int_entry("game_log_dated", game_log_dated));
    e.push_back(make_str_entry("game_log_dir", game_log_dir));
    e.push_back(make_bool_as_int_entry("game_log_fixed", game_log_fixed));
    e.push_back(make_str_entry("game_log_fixed_name", game_log_fixed_name));
    e.push_back(make_int_entry("game_log_version", game_log_version));
    e.push_back(make_bool_as_int_entry("game_logging", game_logging));
    e.push_back(make_int_entry("game_over_wait", game_over_wait));
    e.push_back(make_double_entry("goal_width", goal_width));
    e.push_back(make_int_entry("goalie_max_moves", goalie_max_moves));
    e.push_back(make_bool_as_int_entry("golden_goal", golden_goal));
    e.push_back(make_int_entry("half_time", half_time));
    e.push_back(make_int_entry("hear_decay", hear_decay));
    e.push_back(make_int_entry("hear_inc", hear_inc));
    e.push_back(make_int_entry("hear_max", hear_max));
    e.push_back(make_double_entry("illegal_defense_dist_x", illegal_defense_dist_x));
    e.push_back(make_int_entry("illegal_defense_duration", illegal_defense_duration));
    e.push_back(make_int_entry("illegal_defense_number", illegal_defense_number));
    e.push_back(make_double_entry("illegal_defense_width", illegal_defense_width));
    e.push_back(make_double_entry("inertia_moment", inertia_moment));
    e.push_back(make_bool_as_int_entry("keepaway", keepaway));
    e.push_back(make_double_entry("keepaway_length", keepaway_length));
    e.push_back(make_bool_as_int_entry("keepaway_log_dated", keepaway_log_dated));
    e.push_back(make_str_entry("keepaway_log_dir", keepaway_log_dir));
    e.push_back(make_bool_as_int_entry("keepaway_log_fixed", keepaway_log_fixed));
    e.push_back(make_str_entry("keepaway_log_fixed_name", keepaway_log_fixed_name));
    e.push_back(make_bool_as_int_entry("keepaway_logging", keepaway_logging));
    e.push_back(make_int_entry("keepaway_start", keepaway_start));
    e.push_back(make_double_entry("keepaway_width", keepaway_width));
    e.push_back(make_int_entry("kick_off_wait", kick_off_wait));
    e.push_back(make_double_entry("kick_power_rate", kick_power_rate));
    e.push_back(make_double_entry("kick_rand", kick_rand));
    e.push_back(make_double_entry("kick_rand_factor_l", kick_rand_factor_l));
    e.push_back(make_double_entry("kick_rand_factor_r", kick_rand_factor_r));
    e.push_back(make_double_entry("kickable_margin", kickable_margin));
    if (version >= 19) {
        e.push_back(make_double_entry("land_dist_noise_rate", land_dist_noise_rate));
        e.push_back(make_double_entry("land_focus_dist_noise_rate", land_focus_dist_noise_rate));
    }
    e.push_back(make_str_entry("landmark_file", landmark_file));
    e.push_back(make_str_entry("log_date_format", log_date_format));
    e.push_back(make_bool_as_int_entry("log_times", log_times));
    e.push_back(make_double_entry("max_back_tackle_power", max_back_tackle_power));
    e.push_back(make_double_entry("max_catch_angle", max_catch_angle));
    e.push_back(make_double_entry("max_dash_angle", max_dash_angle));
    e.push_back(make_double_entry("max_dash_power", max_dash_power));
    e.push_back(make_int_entry("max_goal_kicks", max_goal_kicks));
    if (version >= 999) {
        e.push_back(make_int_entry("max_monitors", max_monitors));
    }
    e.push_back(make_double_entry("max_tackle_power", max_tackle_power));
    e.push_back(make_double_entry("maxmoment", maxmoment));
    e.push_back(make_double_entry("maxneckang", maxneckang));
    e.push_back(make_double_entry("maxneckmoment", maxneckmoment));
    e.push_back(make_double_entry("maxpower", maxpower));
    e.push_back(make_double_entry("min_catch_angle", min_catch_angle));
    e.push_back(make_double_entry("min_dash_angle", min_dash_angle));
    e.push_back(make_double_entry("min_dash_power", min_dash_power));
    e.push_back(make_double_entry("minmoment", minmoment));
    e.push_back(make_double_entry("minneckang", minneckang));
    e.push_back(make_double_entry("minneckmoment", minneckmoment));
    e.push_back(make_double_entry("minpower", minpower));
    e.push_back(make_int_entry("nr_extra_halfs", nr_extra_halfs));
    e.push_back(make_int_entry("nr_normal_halfs", nr_normal_halfs));
    e.push_back(make_double_entry("offside_active_area_size", offside_active_area_size));
    e.push_back(make_double_entry("offside_kick_margin", offside_kick_margin));
    e.push_back(make_int_entry("olcoach_port", olcoach_port));
    e.push_back(make_bool_as_int_entry("old_coach_hear", old_coach_hear));
    e.push_back(make_bool_as_int_entry("pen_allow_mult_kicks", pen_allow_mult_kicks));
    e.push_back(make_int_entry("pen_before_setup_wait", pen_before_setup_wait));
    e.push_back(make_bool_as_int_entry("pen_coach_moves_players", pen_coach_moves_players));
    e.push_back(make_double_entry("pen_dist_x", pen_dist_x));
    e.push_back(make_int_entry("pen_max_extra_kicks", pen_max_extra_kicks));
    e.push_back(make_double_entry("pen_max_goalie_dist_x", pen_max_goalie_dist_x));
    e.push_back(make_int_entry("pen_nr_kicks", pen_nr_kicks));
    e.push_back(make_bool_as_int_entry("pen_random_winner", pen_random_winner));
    e.push_back(make_int_entry("pen_ready_wait", pen_ready_wait));
    e.push_back(make_int_entry("pen_setup_wait", pen_setup_wait));
    e.push_back(make_int_entry("pen_taken_wait", pen_taken_wait));
    e.push_back(make_bool_as_int_entry("penalty_shoot_outs", penalty_shoot_outs));
    e.push_back(make_double_entry("player_accel_max", player_accel_max));
    e.push_back(make_double_entry("player_decay", player_decay));
    e.push_back(make_double_entry("player_rand", player_rand));
    e.push_back(make_double_entry("player_size", player_size));
    e.push_back(make_double_entry("player_speed_max", player_speed_max));
    e.push_back(make_double_entry("player_speed_max_min", player_speed_max_min));
    e.push_back(make_double_entry("player_weight", player_weight));
    e.push_back(make_int_entry("point_to_ban", point_to_ban));
    e.push_back(make_int_entry("point_to_duration", point_to_duration));
    e.push_back(make_int_entry("port", port));
    e.push_back(make_double_entry("prand_factor_l", prand_factor_l));
    e.push_back(make_double_entry("prand_factor_r", prand_factor_r));
    e.push_back(make_bool_as_int_entry("profile", profile));
    e.push_back(make_bool_as_int_entry("proper_goal_kicks", proper_goal_kicks));
    e.push_back(make_double_entry("quantize_step", quantize_step));
    e.push_back(make_double_entry("quantize_step_l", quantize_step_l));
    e.push_back(make_bool_as_int_entry("record_messages", record_messages));
    e.push_back(make_double_entry("recover_dec", recover_dec));
    e.push_back(make_double_entry("recover_dec_thr", recover_dec_thr));
    e.push_back(make_double_entry("recover_init", recover_init));
    e.push_back(make_double_entry("recover_min", recover_min));
    e.push_back(make_int_entry("recv_step", recv_step));
    e.push_back(make_double_entry("red_card_probability", red_card_probability));
    e.push_back(make_int_entry("say_coach_cnt_max", say_coach_cnt_max));
    e.push_back(make_int_entry("say_coach_msg_size", say_coach_msg_size));
    e.push_back(make_int_entry("say_msg_size", say_msg_size));
    e.push_back(make_bool_as_int_entry("send_comms", send_comms));
    e.push_back(make_int_entry("send_step", send_step));
    e.push_back(make_int_entry("send_vi_step", send_vi_step));
    e.push_back(make_int_entry("sense_body_step", sense_body_step));
    e.push_back(make_double_entry("side_dash_rate", side_dash_rate));
    e.push_back(make_int_entry("simulator_step", simulator_step));
    e.push_back(make_int_entry("slow_down_factor", slow_down_factor));
    e.push_back(make_double_entry("slowness_on_top_for_left_team", slowness_on_top_for_left_team));
    e.push_back(make_double_entry("slowness_on_top_for_right_team", slowness_on_top_for_right_team));
    e.push_back(make_double_entry("stamina_capacity", stamina_capacity));
    e.push_back(make_double_entry("stamina_inc_max", stamina_inc_max));
    e.push_back(make_double_entry("stamina_max", stamina_max));
    e.push_back(make_int_entry("start_goal_l", start_goal_l));
    e.push_back(make_int_entry("start_goal_r", start_goal_r));
    e.push_back(make_double_entry("stopped_ball_vel", stopped_ball_vel));
    e.push_back(make_int_entry("synch_micro_sleep", synch_micro_sleep));
    e.push_back(make_bool_as_int_entry("synch_mode", synch_mode));
    e.push_back(make_int_entry("synch_offset", synch_offset));
    e.push_back(make_int_entry("synch_see_offset", synch_see_offset));
    e.push_back(make_double_entry("tackle_back_dist", tackle_back_dist));
    e.push_back(make_int_entry("tackle_cycles", tackle_cycles));
    e.push_back(make_double_entry("tackle_dist", tackle_dist));
    e.push_back(make_double_entry("tackle_exponent", tackle_exponent));
    e.push_back(make_double_entry("tackle_power_rate", tackle_power_rate));
    e.push_back(make_double_entry("tackle_rand_factor", tackle_rand_factor));
    e.push_back(make_double_entry("tackle_width", tackle_width));
    e.push_back(make_bool_as_int_entry("team_actuator_noise", team_actuator_noise));
    e.push_back(make_str_entry("team_l_start", team_l_start));
    e.push_back(make_str_entry("team_r_start", team_r_start));
    e.push_back(make_int_entry("text_log_compression", text_log_compression));
    e.push_back(make_bool_as_int_entry("text_log_dated", text_log_dated));
    e.push_back(make_str_entry("text_log_dir", text_log_dir));
    e.push_back(make_bool_as_int_entry("text_log_fixed", text_log_fixed));
    e.push_back(make_str_entry("text_log_fixed_name", text_log_fixed_name));
    e.push_back(make_bool_as_int_entry("text_logging", text_logging));
    e.push_back(make_bool_as_int_entry("use_offside", use_offside));
    e.push_back(make_bool_as_int_entry("verbose", verbose));
    e.push_back(make_double_entry("visible_angle", visible_angle));
    e.push_back(make_double_entry("visible_distance", visible_distance));
    e.push_back(make_double_entry("wind_ang", wind_ang));
    e.push_back(make_double_entry("wind_dir", wind_dir));
    e.push_back(make_double_entry("wind_force", wind_force));
    e.push_back(make_bool_as_int_entry("wind_none", wind_none));
    e.push_back(make_double_entry("wind_rand", wind_rand));
    e.push_back(make_bool_as_int_entry("wind_random", wind_random));

    return out;
}

protocol::ObsPlayerParam PlayerParams::to_obs_player_param(int /*version*/) const {
    protocol::ObsPlayerParam out;
    auto& e = out.entries;
    e.reserve(29);

    e.push_back(make_bool_as_int_entry("allow_mult_default_type", allow_mult_default_type));
    e.push_back(make_double_entry("catchable_area_l_stretch_max", catchable_area_l_stretch_max));
    e.push_back(make_double_entry("catchable_area_l_stretch_min", catchable_area_l_stretch_min));
    e.push_back(make_double_entry("dash_power_rate_delta_max", dash_power_rate_delta_max));
    e.push_back(make_double_entry("dash_power_rate_delta_min", dash_power_rate_delta_min));
    e.push_back(make_double_entry("effort_max_delta_factor", effort_max_delta_factor));
    e.push_back(make_double_entry("effort_min_delta_factor", effort_min_delta_factor));
    e.push_back(make_double_entry("extra_stamina_delta_max", extra_stamina_delta_max));
    e.push_back(make_double_entry("extra_stamina_delta_min", extra_stamina_delta_min));
    e.push_back(make_double_entry("foul_detect_probability_delta_factor", foul_detect_probability_delta_factor));
    e.push_back(make_double_entry("inertia_moment_delta_factor", inertia_moment_delta_factor));
    e.push_back(make_double_entry("kick_power_rate_delta_max", kick_power_rate_delta_max));
    e.push_back(make_double_entry("kick_power_rate_delta_min", kick_power_rate_delta_min));
    e.push_back(make_double_entry("kick_rand_delta_factor", kick_rand_delta_factor));
    e.push_back(make_double_entry("kickable_margin_delta_max", kickable_margin_delta_max));
    e.push_back(make_double_entry("kickable_margin_delta_min", kickable_margin_delta_min));
    e.push_back(make_double_entry("new_dash_power_rate_delta_max", new_dash_power_rate_delta_max));
    e.push_back(make_double_entry("new_dash_power_rate_delta_min", new_dash_power_rate_delta_min));
    e.push_back(make_double_entry("new_stamina_inc_max_delta_factor", new_stamina_inc_max_delta_factor));
    e.push_back(make_double_entry("player_decay_delta_max", player_decay_delta_max));
    e.push_back(make_double_entry("player_decay_delta_min", player_decay_delta_min));
    e.push_back(make_double_entry("player_size_delta_factor", player_size_delta_factor));
    e.push_back(make_double_entry("player_speed_max_delta_max", player_speed_max_delta_max));
    e.push_back(make_double_entry("player_speed_max_delta_min", player_speed_max_delta_min));
    e.push_back(make_int_entry("player_types", player_types));
    e.push_back(make_int_entry("pt_max", pt_max));
    e.push_back(make_int_entry("random_seed", random_seed));
    e.push_back(make_double_entry("stamina_inc_max_delta_factor", stamina_inc_max_delta_factor));
    e.push_back(make_int_entry("subs_max", subs_max));

    return out;
}

void MatchConfig::apply_overlay_text(std::string_view conf_text) {
    const std::string clean = strip_c_comments(conf_text);
    std::istringstream iss(clean);
    std::string line;
    while (std::getline(iss, line)) {
        const std::string t = trim(line);
        if (t.empty()) continue;
        const auto eq = t.find('=');
        if (eq == std::string::npos) {
            throw std::runtime_error("Malformed config line: " + t);
        }
        const std::string key = trim(std::string_view(t).substr(0, eq));
        const std::string val = trim(std::string_view(t).substr(eq + 1));

        if (key == "server::port") server.port = std::stoi(val);
        else if (key == "server::olcoach_port") server.olcoach_port = std::stoi(val);
        else if (key == "server::game_logging") server.game_logging = parse_bool_val(val);
        else if (key == "server::game_log_version") server.game_log_version = std::stoi(val);
        else if (key == "server::game_log_compression") server.game_log_compression = std::stoi(val);
        else if (key == "server::game_log_fixed") server.game_log_fixed = parse_bool_val(val);
        else if (key == "server::game_log_fixed_name") server.game_log_fixed_name = unquote_str(val);
        else if (key == "server::game_log_dir") server.game_log_dir = unquote_str(val);
        else if (key == "server::game_log_dated") server.game_log_dated = parse_bool_val(val);
        else if (key == "server::text_logging") server.text_logging = parse_bool_val(val);
        else if (key == "server::text_log_compression") server.text_log_compression = std::stoi(val);
        else if (key == "server::keepaway") server.keepaway = parse_bool_val(val);
        else if (key == "server::keepaway_logging") server.keepaway_logging = parse_bool_val(val);
        else if (key == "server::record_messages") server.record_messages = parse_bool_val(val);
        else if (key == "server::send_comms") server.send_comms = parse_bool_val(val);
        else if (key == "server::auto_mode") server.auto_mode = parse_bool_val(val);
        else if (key == "server::synch_mode") server.synch_mode = parse_bool_val(val);
        else if (key == "server::synch_offset") server.synch_offset = std::stoi(val);
        else if (key == "server::synch_see_offset") server.synch_see_offset = std::stoi(val);
        else if (key == "server::synch_micro_sleep") server.synch_micro_sleep = std::stoi(val);
        else if (key == "server::connect_wait") server.connect_wait = std::stoi(val);
        else if (key == "server::kick_off_wait") server.kick_off_wait = std::stoi(val);
        else if (key == "server::game_over_wait") server.game_over_wait = std::stoi(val);
        else if (key == "server::deterministic_mode") server.deterministic_mode = parse_bool_val(val);
        else if (key == "server::deterministic_watchdog_ms") { /* ignored in single-thread mode */ }
        else if (key == "server::nr_normal_halfs") server.nr_normal_halfs = std::stoi(val);
        else if (key == "server::half_time") server.half_time = std::stoi(val);
        else if (key == "server::nr_extra_halfs") server.nr_extra_halfs = std::stoi(val);
        else if (key == "server::penalty_shoot_outs") server.penalty_shoot_outs = parse_bool_val(val);
        else if (key == "server::fullstate_l") server.fullstate_l = parse_bool_val(val);
        else if (key == "server::fullstate_r") server.fullstate_r = parse_bool_val(val);
        else if (key == "server::coach") server.coach = parse_bool_val(val);
        else if (key == "server::coach_w_referee") server.coach_w_referee = parse_bool_val(val);
        else if (key == "server::max_monitors") server.max_monitors = std::stoi(val);
        else if (key == "server::coach_msg_file") server.coach_msg_file = unquote_str(val);
        else if (key == "CSVSaver::save") { /* always disabled */ }
        else if (key == "player::player_types") player.player_types = std::stoi(val);
        else if (key == "player::pt_max") player.pt_max = std::stoi(val);
        else if (key == "player::subs_max") player.subs_max = std::stoi(val);
        else if (key == "player::allow_mult_default_type") player.allow_mult_default_type = parse_bool_val(val);
        else {
            throw std::runtime_error("Unsupported overlay config key: " + key);
        }
    }
}

void MatchConfig::validate_competition_legal() const {
    if (seed < 0) {
        throw std::invalid_argument("Profile E1 seed must be in [0, 2147483647]");
    }
    if (server.fullstate_l || server.fullstate_r) {
        throw std::invalid_argument("Competition-illegal fullstate_l/fullstate_r enabled");
    }
    if (server.coach || server.coach_w_referee) {
        throw std::invalid_argument("Competition-illegal offline trainer enabled");
    }
    if (server.max_monitors > 0) {
        throw std::invalid_argument("Competition-illegal monitor slots enabled");
    }
    if (server.send_comms) {
        throw std::invalid_argument("Competition-illegal send_comms enabled");
    }
}

} // namespace lisan_al_gaib::sim
