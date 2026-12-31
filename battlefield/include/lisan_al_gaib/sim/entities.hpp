#pragma once

#include "lisan_al_gaib/protocol/types.hpp"
#include "lisan_al_gaib/sim/config.hpp"
#include "lisan_al_gaib/sim/geom.hpp"
#include "lisan_al_gaib/sim/hetero_player.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lisan_al_gaib::sim {

enum class SimSide : int {
    Left = 1,
    Neutral = 0,
    Right = -1,
};

inline SimSide to_sim_side(protocol::Side s) noexcept {
    return s == protocol::Side::Left ? SimSide::Left : SimSide::Right;
}

inline protocol::Side to_proto_side(SimSide s) noexcept {
    return s == SimSide::Left ? protocol::Side::Left : protocol::Side::Right;
}

enum class PlayMode : int {
    Null = 0,
    BeforeKickOff = 1,
    TimeOver = 2,
    PlayOn = 3,
    KickOffLeft = 4,
    KickOffRight = 5,
    KickInLeft = 6,
    KickInRight = 7,
    FreeKickLeft = 8,
    FreeKickRight = 9,
    CornerKickLeft = 10,
    CornerKickRight = 11,
    GoalKickLeft = 12,
    GoalKickRight = 13,
    AfterGoalLeft = 14,
    AfterGoalRight = 15,
    DropBall = 16,
    OffSideLeft = 17,
    OffSideRight = 18,
    PKLeft = 19,
    PKRight = 20,
    FirstHalfOver = 21,
    Pause = 22,
    Human = 23,
    FoulChargeLeft = 24,
    FoulChargeRight = 25,
    FoulPushLeft = 26,
    FoulPushRight = 27,
    FoulMultipleAttackerLeft = 28,
    FoulMultipleAttackerRight = 29,
    FoulBallOutLeft = 30,
    FoulBallOutRight = 31,
    BackPassLeft = 32,
    BackPassRight = 33,
    FreeKickFaultLeft = 34,
    FreeKickFaultRight = 35,
    CatchFaultLeft = 36,
    CatchFaultRight = 37,
    IndFreeKickLeft = 38,
    IndFreeKickRight = 39,
    PenaltySetupLeft = 40,
    PenaltySetupRight = 41,
    PenaltyReadyLeft = 42,
    PenaltyReadyRight = 43,
    PenaltyTakenLeft = 44,
    PenaltyTakenRight = 45,
    PenaltyMissLeft = 46,
    PenaltyMissRight = 47,
    PenaltyScoreLeft = 48,
    PenaltyScoreRight = 49,
    IllegalDefenseLeft = 50,
    IllegalDefenseRight = 51,
};

[[nodiscard]] std::string_view playmode_to_string(PlayMode pm) noexcept;
[[nodiscard]] bool is_stoppage_playmode(PlayMode pm) noexcept;

namespace player_state {
inline constexpr std::uint32_t kDisable = 0x00000000U;
inline constexpr std::uint32_t kStand = 0x00000001U;
inline constexpr std::uint32_t kKick = 0x00000002U;
inline constexpr std::uint32_t kKickFault = 0x00000004U;
inline constexpr std::uint32_t kGoalie = 0x00000008U;
inline constexpr std::uint32_t kCatch = 0x00000010U;
inline constexpr std::uint32_t kCatchFault = 0x00000020U;
inline constexpr std::uint32_t kBallToPlayer = 0x00000040U;
inline constexpr std::uint32_t kPlayerToBall = 0x00000080U;
inline constexpr std::uint32_t kDiscard = 0x00000100U;
inline constexpr std::uint32_t kLost = 0x00000200U;
inline constexpr std::uint32_t kBallCollide = 0x00000400U;
inline constexpr std::uint32_t kPlayerCollide = 0x00000800U;
inline constexpr std::uint32_t kTackle = 0x00001000U;
inline constexpr std::uint32_t kTackleFault = 0x00002000U;
inline constexpr std::uint32_t kBackPass = 0x00004000U;
inline constexpr std::uint32_t kFreeKickFault = 0x00008000U;
inline constexpr std::uint32_t kPostCollide = 0x00010000U;
inline constexpr std::uint32_t kFoulCharged = 0x00020000U;
inline constexpr std::uint32_t kYellowCard = 0x00040000U;
inline constexpr std::uint32_t kRedCard = 0x00080000U;
inline constexpr std::uint32_t kIllegalDefense = 0x00100000U;
} // namespace player_state

struct Landmark {
    std::string name; // e.g. "c", "g r b", "l", "r", "t l 50"
    Vec2 pos;
    double version = 3.0;
    bool is_goal = false;
};

struct FieldLine {
    std::string name; // "l", "r", "t", "b"
    double coord = 0.0; // matches rcssserver line.pos().x convention
};

struct Field {
    std::vector<Landmark> landmarks; // Exact 55 landmarks in LandmarkReader::loadDefaults() order
    std::vector<std::size_t> goal_indices; // Indices into landmarks for the 2 goals (r, l)
    std::array<FieldLine, 4> lines;

    void init_defaults(double goal_width);
};

struct Weather {
    Vec2 wind_vector;
    double wind_rand = 0.0;

    void init(const ServerParams& sp);
    void half_time(const ServerParams& sp);
};

struct LegState {
    enum class CmdType : std::uint8_t {
        None,
        Move,
        Kick,
        Turn,
        Dash,
        Tackle,
    };

    CmdType cmd_type = CmdType::None;
    double kick_power = 0.0;
    double kick_dir = 0.0;
    double dash_power = 0.0;
    double dash_dir = 0.0;

    [[nodiscard]] bool command_done() const noexcept { return cmd_type != CmdType::None; }
    void reset() noexcept {
        cmd_type = CmdType::None;
        kick_power = 0.0;
        kick_dir = 0.0;
        dash_power = 0.0;
        dash_dir = 0.0;
    }
};

struct ArmState {
    int max_point_duration = 20;
    int min_point_duration = 5;
    int timer = 20;
    Vec2 dest;
    std::uint32_t count = 0;

    void init(int duration, int ban) noexcept {
        max_point_duration = duration;
        min_point_duration = ban;
        timer = duration;
        dest = Vec2{};
        count = 0;
    }

    [[nodiscard]] bool is_movable() const noexcept { return timer >= min_point_duration; }
    [[nodiscard]] bool is_pointing() const noexcept { return timer < max_point_duration; }
    [[nodiscard]] int cycles_till_movable() const noexcept {
        return is_movable() ? 0 : (min_point_duration - timer);
    }
    [[nodiscard]] int cycles_till_expiry() const noexcept {
        return is_pointing() ? (max_point_duration - timer) : 0;
    }
    void inc_age() noexcept { ++timer; }

    bool point_to(const Vec2& origin, double orientation, const Vec2& rel_polar_vec) noexcept {
        if (is_movable()) {
            dest = rel_polar_vec;
            dest.rotate(orientation);
            dest += origin;
            timer = 0;
            ++count;
            return true;
        }
        return false;
    }

    bool stop_pointing() noexcept {
        if (is_movable()) {
            timer = max_point_duration;
            ++count;
            return true;
        }
        return false;
    }

    // Returns (dist, dir_rad) relative to (origin, orientation)
    [[nodiscard]] std::pair<double, double> get_rel_target(
        const Vec2& origin,
        double orientation
    ) const noexcept {
        if (!is_pointing()) {
            return {0.0, 0.0};
        }
        Vec2 rel = dest - origin;
        rel.rotate(-orientation);
        return {rel.r(), rel.th()};
    }
};

struct MovableObject {
    Vec2 pos;
    Vec2 vel;
    Vec2 accel;
    double size = 0.085;
    double decay = 0.94;
    double randp = 0.05;
    double weight = 0.2;
    double max_speed = 3.0;
    double max_accel = 2.7;
    bool enabled = true;

    // Collision accumulator
    Vec2 post_collision_pos;
    int collision_count = 0;
    bool collided = false;

    void clear_collision() noexcept {
        post_collision_pos = Vec2{};
        collision_count = 0;
    }
    void collide(const Vec2& col_pos) noexcept {
        post_collision_pos += col_pos;
        ++collision_count;
        collided = true;
    }
    void move_to_collision_pos() noexcept {
        if (collision_count > 0) {
            pos = post_collision_pos / static_cast<double>(collision_count);
            clear_collision();
        }
    }
    void update_collision_vel() noexcept {
        if (collided) {
            vel *= -0.1;
            collided = false;
        }
    }
};

struct BallState : public MovableObject {};

struct PlayerState : public MovableObject {
    SimSide side = SimSide::Left;
    int unum = 1; // 1..11
    int team_index = 0; // 0=Left, 1=Right
    int canonical_index = 0; // 0..21
    double version = 18.0;
    bool connected = false;
    bool dismissed = false; // Survives player-type changes that clear visible card flags.
    bool goalie = false;
    bool substituted = false;

    int player_type_id = 0;
    const HeteroPlayer* player_type = nullptr;

    std::uint32_t state = player_state::kDisable;

    double angle_body = 0.0;
    double angle_body_committed = 0.0;
    double angle_neck = 0.0;
    double angle_neck_committed = 0.0;

    double stamina = 8000.0;
    double recovery = 1.0;
    double effort = 1.0;
    double stamina_capacity = 130600.0;
    double consumed_stamina = 0.0;

    double kick_rand = 0.1;

    // View & Focus
    bool high_quality = true;
    protocol::ViewWidth view_width = protocol::ViewWidth::Normal;
    double visible_angle = deg2rad(90.0);
    double visible_distance = 3.0;
    int visual_send_interval = 4; // 2=narrow, 4=normal, 8=wide (in send_step*0.25 ticks)
    int visual_send_count = 0;
    bool synch_see = false;
    bool gaussian_see = false;

    double focus_dist = 0.0;
    double focus_dir = 0.0;
    Vec2 cached_focus_point;

    // Quantization steps
    double dist_qstep = 0.1;
    double land_dist_qstep = 0.01;
    double dir_qstep = 0.1;

    // Legs & Arm
    LegState left_leg;
    LegState right_leg;
    ArmState arm;

    // Command flags & timers
    bool command_done = false;
    bool turn_neck_done = false;
    bool done_received = false;
    int kick_cycles = -1;
    int dash_cycles = -1;
    int tackle_cycles = 0;
    int foul_cycles = 0;
    int goalie_catch_ban = 0;
    int goalie_moves_since_catch = 0;
    int illegal_defense_count = 0;

    // Delayed long-kick (unused in normal v18, preserved for fidelity)
    int long_kick_cycles = 0;

    // Collision flags (sense_body)
    bool ball_collide = false;
    bool player_collide = false;
    bool post_collide = false;

    // Audio / Ear / AttentionTo
    int hear_capacity_from_teammate = 1;
    int hear_capacity_from_opponent = 1;
    bool ear_left_complete = true;
    bool ear_left_partial = false;
    bool ear_right_complete = true;
    bool ear_right_partial = false;
    int focus_target_idx = -1; // -1=none, 0..21=canonical player index
    std::uint32_t attentionto_count = 0;

    // CLang negotiated version
    int clang_min_ver = 0;
    int clang_max_ver = 0;

    // Command counters
    std::uint32_t kick_count = 0;
    std::uint32_t dash_count = 0;
    std::uint32_t turn_count = 0;
    std::uint32_t say_count = 0;
    std::uint32_t turn_neck_count = 0;
    std::uint32_t catch_count = 0;
    std::uint32_t move_count = 0;
    std::uint32_t change_view_count = 0;
    std::uint32_t change_focus_count = 0;
    std::uint32_t tackle_count = 0;
    std::uint32_t foul_count = 0;
    std::uint32_t card_count = 0;

    [[nodiscard]] double angle_from_body(const Vec2& target) const noexcept {
        return normalize_angle((target - pos).th() - angle_body_committed);
    }

    [[nodiscard]] Vec2 focus_point() const noexcept {
        return pos + Vec2::from_polar(focus_dist, normalize_angle(angle_body_committed + angle_neck_committed + focus_dir));
    }

    [[nodiscard]] double kickable_area(double ball_size) const noexcept {
        return player_type->player_size + ball_size + player_type->kickable_margin;
    }

    [[nodiscard]] bool has_yellow_card() const noexcept {
        return (state & player_state::kYellowCard) != 0;
    }
    [[nodiscard]] bool has_red_card() const noexcept {
        return (state & player_state::kRedCard) != 0;
    }
    [[nodiscard]] bool is_tackling() const noexcept {
        return tackle_cycles > 0;
    }
    [[nodiscard]] bool is_kicking() const noexcept {
        return kick_cycles >= 0;
    }
    [[nodiscard]] bool is_foul_charged() const noexcept {
        return (state & player_state::kFoulCharged) != 0;
    }
    [[nodiscard]] double effective_max_accel() const noexcept {
        return max_accel;
    }
    [[nodiscard]] double effective_max_speed() const noexcept {
        return player_type ? player_type->player_speed_max : max_speed;
    }
};

struct TeamState {
    SimSide side = SimSide::Left;
    std::string name;
    bool enabled = false;
    int point = 0;
    int pen_taken = 0;
    int pen_point = 0;
    int subs_count = 0;
    std::map<int, int> ptype_used_count; // type_id -> count currently used
    std::array<int, 11> player_indices{}; // canonical indices 0..10 or 11..21
};

struct OnlineCoachState {
    SimSide side = SimSide::Left;
    int team_index = 0;
    double version = 18.0;
    bool assigned = false;
    bool connected = false;
    bool eye_on = false;
    bool ear_on = false;
    bool done_received = false;

    std::string name;

    // Freeform & CLang message quotas
    int freeform_messages_said = 0;
    int freeform_messages_allowed = 0;
    int define_messages_left = 1;
    int meta_messages_left = 1;
    int advice_messages_left = 1;
    int info_messages_left = 1;
    int del_messages_left = 1;
    int rule_messages_left = 1;
    int last_window_reset_time = 0;

    struct QueuedCoachMsg {
        int send_time = 0;
        std::string canonical_msg;
        bool is_clang = true;
    };
    std::deque<QueuedCoachMsg> message_queue;
};

} // namespace lisan_al_gaib::sim
