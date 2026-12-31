#pragma once

#include "lisan_al_gaib/protocol/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace lisan_al_gaib::protocol {

struct ParamEntry {
    std::string key;
    ParamTag tag = ParamTag::Int64;
    std::variant<std::int64_t, double, bool, std::string> value = std::int64_t{0};
};

struct ObsInit {
    Side side = Side::Left;
    std::uint8_t uniform = 1;
    std::string play_mode;
};

struct ObsCoachInit {
    Side side = Side::Left;
};

struct ObsServerParam {
    std::vector<ParamEntry> entries;
};

struct ObsPlayerParam {
    std::vector<ParamEntry> entries;
};

struct ObsPlayerType {
    std::vector<ParamEntry> entries;
};

struct ObsSenseBody {
    std::int32_t time = 0;
    ViewQuality view_quality = ViewQuality::High;
    ViewWidth view_width = ViewWidth::Normal;
    double stamina = 0.0;
    double effort = 0.0;
    double stamina_capacity = 0.0;
    double speed_mag = 0.0;
    double speed_dir = 0.0;
    double head_angle = 0.0;

    std::uint32_t kick_count = 0;
    std::uint32_t dash_count = 0;
    std::uint32_t turn_count = 0;
    std::uint32_t say_count = 0;
    std::uint32_t turn_neck_count = 0;
    std::uint32_t catch_count = 0;
    std::uint32_t move_count = 0;
    std::uint32_t change_view_count = 0;

    std::uint32_t arm_movable = 0;
    std::uint32_t arm_expires = 0;
    double arm_target_dist = 0.0;
    double arm_target_dir = 0.0;
    std::uint32_t arm_count = 0;

    FocusSide focus_target_side = FocusSide::None;
    std::uint8_t focus_target_unum = 0;
    std::uint32_t focus_count = 0;

    std::uint32_t tackle_expires = 0;
    std::uint32_t tackle_count = 0;

    std::uint8_t collision_mask = 0; // bit0=ball, bit1=player, bit2=post

    std::uint32_t foul_charged = 0;
    FoulCard foul_card = FoulCard::None;

    // Protocol v18 optional fields
    struct FocusPoint {
        double dist = 0.0;
        double dir = 0.0;
    };
    std::optional<FocusPoint> focus_point;          // presence bit 0
    std::optional<std::uint32_t> change_focus_count; // presence bit 1
};

struct SeeObject {
    SeeObjClass obj_class = SeeObjClass::Ball;
    std::uint8_t obj_flags = 0; // bit0=behind/upper, bit1=goalie, bit2=tackle, bit3=kick

    std::optional<std::string> name; // bit0
    std::optional<std::uint8_t> unum; // bit1
    std::optional<double> dist; // bit2
    std::optional<double> dir; // bit3
    struct VelChange {
        double dist_chg = 0.0;
        double dir_chg = 0.0;
    };
    std::optional<VelChange> vel_chg; // bit4
    struct Facing {
        double body_dir = 0.0;
        double head_dir = 0.0;
    };
    std::optional<Facing> facing; // bit5
    std::optional<double> point_dir; // bit6
};

struct ObsSee {
    std::int32_t time = 0;
    std::vector<SeeObject> objects;
};

struct SeeGlobalObject {
    SeeGlobalObjClass obj_class = SeeGlobalObjClass::Ball;
    std::uint8_t obj_flags = 0; // bit0=goalie, bit1=tackle, bit2=kick, bit3=foul, bit4=yellow, bit5=red

    std::optional<std::string> name; // bit0
    std::optional<std::uint8_t> unum; // bit1
    struct Pos {
        double x = 0.0;
        double y = 0.0;
    };
    std::optional<Pos> pos; // bit2
    struct Vel {
        double vx = 0.0;
        double vy = 0.0;
    };
    std::optional<Vel> vel; // bit3
    struct Angles {
        double body = 0.0;
        double neck = 0.0;
    };
    std::optional<Angles> angles; // bit4
    std::optional<double> point_dir; // bit5
};

struct ObsSeeGlobal {
    std::int32_t time = 0;
    std::vector<SeeGlobalObject> objects;
};

struct ObsHear {
    std::int32_t time = 0;
    HearSenderKind sender_kind = HearSenderKind::Referee;
    std::optional<double> direction;        // bit0
    std::optional<std::uint8_t> unum;       // bit1
    std::optional<std::string> sender_name; // bit2
    std::optional<std::string> message;     // bit3
    bool is_structured_clang = false;       // bit4 (flag only)
};

struct ObsClangVer {
    std::string player_name;
    std::int32_t min_ver = 0;
    std::int32_t max_ver = 0;
};

struct ObsThink {};

struct ObsOk {
    std::string subcommand;
    std::vector<std::string> args;
};

struct ObsChangePlayerType {
    std::uint8_t unum = 0;
    std::optional<std::int32_t> player_type; // bit0
};

struct ObsScore {
    std::int32_t time = 0;
    std::int32_t our_score = 0;
    std::int32_t opp_score = 0;
};

struct ObsWarning {
    std::string message;
};

using ObsPayload = std::variant<
    ObsInit,
    ObsServerParam,
    ObsPlayerParam,
    ObsPlayerType,
    ObsSenseBody,
    ObsSee,
    ObsHear,
    ObsThink,
    ObsOk,
    ObsChangePlayerType,
    ObsScore,
    ObsWarning,
    ObsCoachInit,
    ObsSeeGlobal,
    ObsClangVer
>;

struct ObsEvent {
    std::uint64_t stream_index = 0;
    std::int32_t cycle = kPreInitCycle;
    std::uint32_t stopped_count = 0;
    Phase phase = Phase::Init;
    std::uint16_t message_ordinal = 0;
    ObsPayload payload;

    [[nodiscard]] EventKind kind() const;
};

} // namespace lisan_al_gaib::protocol
