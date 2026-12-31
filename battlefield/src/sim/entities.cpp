#include "lisan_al_gaib/sim/entities.hpp"

#include <array>

namespace lisan_al_gaib::sim {

std::string_view playmode_to_string(PlayMode pm) noexcept {
    static constexpr std::array<std::string_view, 52> kNames = {
        "",
        "before_kick_off",
        "time_over",
        "play_on",
        "kick_off_l",
        "kick_off_r",
        "kick_in_l",
        "kick_in_r",
        "free_kick_l",
        "free_kick_r",
        "corner_kick_l",
        "corner_kick_r",
        "goal_kick_l",
        "goal_kick_r",
        "goal_l",
        "goal_r",
        "drop_ball",
        "offside_l",
        "offside_r",
        "penalty_kick_l",
        "penalty_kick_r",
        "first_half_over",
        "pause",
        "human_judge",
        "foul_charge_l",
        "foul_charge_r",
        "foul_push_l",
        "foul_push_r",
        "foul_multiple_attack_l",
        "foul_multiple_attack_r",
        "foul_ballout_l",
        "foul_ballout_r",
        "back_pass_l",
        "back_pass_r",
        "free_kick_fault_l",
        "free_kick_fault_r",
        "catch_fault_l",
        "catch_fault_r",
        "indirect_free_kick_l",
        "indirect_free_kick_r",
        "penalty_setup_l",
        "penalty_setup_r",
        "penalty_ready_l",
        "penalty_ready_r",
        "penalty_taken_l",
        "penalty_taken_r",
        "penalty_miss_l",
        "penalty_miss_r",
        "penalty_score_l",
        "penalty_score_r",
        "illegal_defense_l",
        "illegal_defense_r"
    };
    const auto idx = static_cast<std::size_t>(pm);
    if (idx < kNames.size()) {
        return kNames[idx];
    }
    return "";
}

bool is_stoppage_playmode(PlayMode pm) noexcept {
    switch (pm) {
        case PlayMode::AfterGoalRight:
        case PlayMode::AfterGoalLeft:
        case PlayMode::OffSideRight:
        case PlayMode::OffSideLeft:
        case PlayMode::IllegalDefenseLeft:
        case PlayMode::IllegalDefenseRight:
        case PlayMode::FoulChargeRight:
        case PlayMode::FoulChargeLeft:
        case PlayMode::FoulPushRight:
        case PlayMode::FoulPushLeft:
        case PlayMode::BackPassRight:
        case PlayMode::BackPassLeft:
        case PlayMode::FreeKickFaultRight:
        case PlayMode::FreeKickFaultLeft:
        case PlayMode::CatchFaultRight:
        case PlayMode::CatchFaultLeft:
            return true;
        default:
            return false;
    }
}

void Field::init_defaults(double goal_width) {
    landmarks.clear();
    goal_indices.clear();
    landmarks.reserve(55);

    const double px = kPitchLength * 0.5;   // 52.5
    const double py = kPitchWidth * 0.5;    // 34.0
    const double gw = goal_width * 0.5;     // 7.01
    const double pen_x = 36.0;
    const double pen_y = 20.16;
    const double ox = 57.5;
    const double oy = 39.0;

    auto add_flag = [&](const char* name, double x, double y, double ver = 3.0) {
        landmarks.push_back(Landmark{name, Vec2{x, y}, ver, false});
    };
    auto add_goal = [&](const char* name, double x, double y, double ver = 3.0) {
        goal_indices.push_back(landmarks.size());
        landmarks.push_back(Landmark{name, Vec2{x, y}, ver, true});
    };

    // Exact LandmarkReader::loadDefaults() order (55 landmarks)
    add_flag("c", 0.0, 0.0);
    add_flag("c t", 0.0, -py);
    add_flag("c b", 0.0, py);
    add_flag("r t", px, -py);
    add_flag("r b", px, py);
    add_flag("l t", -px, -py);
    add_flag("l b", -px, py);

    // Goal mouth R
    add_flag("g r b", px, gw);
    add_goal("r", px, 0.0);
    add_flag("g r t", px, -gw);

    // Goal mouth L
    add_flag("g l b", -px, gw);
    add_goal("l", -px, 0.0);
    add_flag("g l t", -px, -gw);

    // Penalty R
    add_flag("p r b", pen_x, pen_y);
    add_flag("p r c", pen_x, 0.0);
    add_flag("p r t", pen_x, -pen_y);

    // Penalty L
    add_flag("p l b", -pen_x, pen_y);
    add_flag("p l c", -pen_x, 0.0);
    add_flag("p l t", -pen_x, -pen_y);

    // Outer pitch top (v4.0)
    add_flag("t 0", 0.0, -oy, 4.0);
    add_flag("t r 10", 10.0, -oy, 4.0);
    add_flag("t r 20", 20.0, -oy, 4.0);
    add_flag("t r 30", 30.0, -oy, 4.0);
    add_flag("t r 40", 40.0, -oy, 4.0);
    add_flag("t r 50", 50.0, -oy, 4.0);
    add_flag("t l 10", -10.0, -oy, 4.0);
    add_flag("t l 20", -20.0, -oy, 4.0);
    add_flag("t l 30", -30.0, -oy, 4.0);
    add_flag("t l 40", -40.0, -oy, 4.0);
    add_flag("t l 50", -50.0, -oy, 4.0);

    // Outer pitch bottom (v4.0)
    add_flag("b 0", 0.0, oy, 4.0);
    add_flag("b r 10", 10.0, oy, 4.0);
    add_flag("b r 20", 20.0, oy, 4.0);
    add_flag("b r 30", 30.0, oy, 4.0);
    add_flag("b r 40", 40.0, oy, 4.0);
    add_flag("b r 50", 50.0, oy, 4.0);
    add_flag("b l 10", -10.0, oy, 4.0);
    add_flag("b l 20", -20.0, oy, 4.0);
    add_flag("b l 30", -30.0, oy, 4.0);
    add_flag("b l 40", -40.0, oy, 4.0);
    add_flag("b l 50", -50.0, oy, 4.0);

    // Outer pitch right (v4.0)
    add_flag("r 0", ox, 0.0, 4.0);
    add_flag("r t 10", ox, -10.0, 4.0);
    add_flag("r t 20", ox, -20.0, 4.0);
    add_flag("r t 30", ox, -30.0, 4.0);
    add_flag("r b 10", ox, 10.0, 4.0);
    add_flag("r b 20", ox, 20.0, 4.0);
    add_flag("r b 30", ox, 30.0, 4.0);

    // Outer pitch left (v4.0)
    add_flag("l 0", -ox, 0.0, 4.0);
    add_flag("l t 10", -ox, -10.0, 4.0);
    add_flag("l t 20", -ox, -20.0, 4.0);
    add_flag("l t 30", -ox, -30.0, 4.0);
    add_flag("l b 10", -ox, 10.0, 4.0);
    add_flag("l b 20", -ox, 20.0, 4.0);
    add_flag("l b 30", -ox, 30.0, 4.0);

    // 4 Field lines
    lines = {
        FieldLine{"l", -px},
        FieldLine{"r", px},
        FieldLine{"t", -py},
        FieldLine{"b", py},
    };
}

void Weather::init(const ServerParams& sp) {
    if (sp.wind_none) {
        wind_vector = Vec2{0.0, 0.0};
        wind_rand = 0.0;
    } else if (sp.wind_random) {
        // Not used in Profile E1 (wind_random=false)
        wind_vector = Vec2{0.0, 0.0};
        wind_rand = 0.0;
    } else {
        wind_vector = Vec2::from_polar(sp.wind_force, deg2rad(sp.wind_dir));
        wind_rand = sp.wind_rand;
    }
}

void Weather::half_time(const ServerParams& /*sp*/) {
    // Wind stays constant when wind_random is false
}

} // namespace lisan_al_gaib::sim
