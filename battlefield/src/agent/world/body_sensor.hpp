#pragma once

#include "iso_common.hpp"
#include "view_mode.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

namespace lisan_al_gaib::agent::iso {

// Typed BodySensor populated directly from protocol::ObsSenseBody (ZERO s-expressions)
class BodySensor {
public:
    GameTime M_time{-1, 0};
    ViewQuality M_view_quality = ViewQuality::HIGH;
    ViewWidth M_view_width = ViewWidth::NORMAL;
    double M_stamina = 8000.0;
    double M_effort = 1.0;
    double M_stamina_capacity = 130600.0;
    double M_speed_mag = 0.0;
    double M_speed_dir_relative = 0.0;
    double M_neck_relative = 0.0;

    int M_kick_count = 0;
    int M_dash_count = 0;
    int M_turn_count = 0;
    int M_say_count = 0;
    int M_turn_neck_count = 0;
    int M_catch_count = 0;
    int M_move_count = 0;
    int M_change_view_count = 0;
    int M_change_focus_count = 0;

    int M_arm_movable = 0;
    int M_arm_expires = 0;
    double M_pointto_dist = 0.0;
    double M_pointto_dir = 0.0;
    int M_pointto_count = 0;

    SideID M_attentionto_side = NEUTRAL;
    int M_attentionto_unum = Unum_Unknown;
    int M_attentionto_count = 0;

    int M_tackle_expires = 0;
    int M_tackle_count = 0;

    bool M_none_collided = false;
    bool M_ball_collided = false;
    bool M_player_collided = false;
    bool M_post_collided = false;

    int M_charged_expires = 0;
    Card M_card = NO_CARD;

    double M_focus_dist = 0.0;
    double M_focus_dir = 0.0;

    BodySensor() = default;

    void reset() { *this = BodySensor{}; }

    void from_obs(const protocol::ObsSenseBody& obs, const GameTime& current) {
        M_time = current;
        M_view_quality = ViewQuality::from_protocol(obs.view_quality);
        M_view_width = ViewWidth::from_protocol(obs.view_width);
        M_stamina = obs.stamina;
        M_effort = obs.effort;
        M_stamina_capacity = obs.stamina_capacity;
        M_speed_mag = obs.speed_mag;
        M_speed_dir_relative = obs.speed_dir;
        M_neck_relative = obs.head_angle;

        M_kick_count = static_cast<int>(obs.kick_count);
        M_dash_count = static_cast<int>(obs.dash_count);
        M_turn_count = static_cast<int>(obs.turn_count);
        M_say_count = static_cast<int>(obs.say_count);
        M_turn_neck_count = static_cast<int>(obs.turn_neck_count);
        M_catch_count = static_cast<int>(obs.catch_count);
        M_move_count = static_cast<int>(obs.move_count);
        M_change_view_count = static_cast<int>(obs.change_view_count);
        M_change_focus_count = obs.change_focus_count.has_value()
            ? static_cast<int>(*obs.change_focus_count) : 0;

        M_arm_movable = static_cast<int>(obs.arm_movable);
        M_arm_expires = static_cast<int>(obs.arm_expires);
        M_pointto_dist = obs.arm_target_dist;
        M_pointto_dir = obs.arm_target_dir;
        M_pointto_count = static_cast<int>(obs.arm_count);

        switch (obs.focus_target_side) {
            case protocol::FocusSide::Left:
                M_attentionto_side = LEFT;
                // Parity with upstream librcsc BodySensor::parseAttentionto():
                // sscanf(" ( target %7[^)] %d )") consumes "l <unum>" into %7[^)],
                // falling through to %7[^)] and leaving unum == Unum_Unknown.
                M_attentionto_unum = Unum_Unknown;
                break;
            case protocol::FocusSide::Right:
                M_attentionto_side = RIGHT;
                M_attentionto_unum = Unum_Unknown;
                break;
            case protocol::FocusSide::None:
                M_attentionto_side = NEUTRAL;
                M_attentionto_unum = Unum_Unknown;
                break;
        }
        M_attentionto_count = static_cast<int>(obs.focus_count);

        M_tackle_expires = static_cast<int>(obs.tackle_expires);
        M_tackle_count = static_cast<int>(obs.tackle_count);

        M_ball_collided = (obs.collision_mask & (1U << 0)) != 0;
        M_player_collided = (obs.collision_mask & (1U << 1)) != 0;
        M_post_collided = (obs.collision_mask & (1U << 2)) != 0;
        M_none_collided = (obs.collision_mask == 0);

        M_charged_expires = static_cast<int>(obs.foul_charged);
        switch (obs.foul_card) {
            case protocol::FoulCard::Yellow: M_card = YELLOW; break;
            case protocol::FoulCard::Red: M_card = RED; break;
            default: M_card = NO_CARD; break;
        }

        if (obs.focus_point.has_value()) {
            M_focus_dist = obs.focus_point->dist;
            M_focus_dir = obs.focus_point->dir;
        } else {
            M_focus_dist = 0.0;
            M_focus_dir = 0.0;
        }
    }

    [[nodiscard]] const GameTime& time() const noexcept { return M_time; }
    [[nodiscard]] const ViewQuality& viewQuality() const noexcept { return M_view_quality; }
    [[nodiscard]] const ViewWidth& viewWidth() const noexcept { return M_view_width; }
    [[nodiscard]] const double& stamina() const noexcept { return M_stamina; }
    [[nodiscard]] const double& effort() const noexcept { return M_effort; }
    [[nodiscard]] const double& staminaCapacity() const noexcept { return M_stamina_capacity; }
    [[nodiscard]] const double& speedMag() const noexcept { return M_speed_mag; }
    [[nodiscard]] const double& speedDir() const noexcept { return M_speed_dir_relative; }
    [[nodiscard]] const double& neckDir() const noexcept { return M_neck_relative; }
    [[nodiscard]] int kickCount() const noexcept { return M_kick_count; }
    [[nodiscard]] int dashCount() const noexcept { return M_dash_count; }
    [[nodiscard]] int turnCount() const noexcept { return M_turn_count; }
    [[nodiscard]] int sayCount() const noexcept { return M_say_count; }
    [[nodiscard]] int turnNeckCount() const noexcept { return M_turn_neck_count; }
    [[nodiscard]] int catchCount() const noexcept { return M_catch_count; }
    [[nodiscard]] int moveCount() const noexcept { return M_move_count; }
    [[nodiscard]] int changeViewCount() const noexcept { return M_change_view_count; }
    [[nodiscard]] int changeFocusCount() const noexcept { return M_change_focus_count; }
    [[nodiscard]] int armMovable() const noexcept { return M_arm_movable; }
    [[nodiscard]] int armExpires() const noexcept { return M_arm_expires; }
    [[nodiscard]] const double& pointtoDist() const noexcept { return M_pointto_dist; }
    [[nodiscard]] const double& pointtoDir() const noexcept { return M_pointto_dir; }
    [[nodiscard]] int pointtoCount() const noexcept { return M_pointto_count; }
    [[nodiscard]] SideID attentiontoSide() const noexcept { return M_attentionto_side; }
    [[nodiscard]] int attentiontoUnum() const noexcept { return M_attentionto_unum; }
    [[nodiscard]] int attentiontoCount() const noexcept { return M_attentionto_count; }
    [[nodiscard]] int tackleExpires() const noexcept { return M_tackle_expires; }
    [[nodiscard]] int tackleCount() const noexcept { return M_tackle_count; }
    [[nodiscard]] bool noneCollided() const noexcept { return M_none_collided; }
    [[nodiscard]] bool ballCollided() const noexcept { return M_ball_collided; }
    [[nodiscard]] bool playerCollided() const noexcept { return M_player_collided; }
    [[nodiscard]] bool postCollided() const noexcept { return M_post_collided; }
    [[nodiscard]] int chargedExpires() const noexcept { return M_charged_expires; }
    [[nodiscard]] Card card() const noexcept { return M_card; }
    [[nodiscard]] double focusDist() const noexcept { return M_focus_dist; }
    [[nodiscard]] double focusDir() const noexcept { return M_focus_dir; }
};

} // namespace lisan_al_gaib::agent::iso
