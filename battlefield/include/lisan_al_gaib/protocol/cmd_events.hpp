#pragma once

#include "lisan_al_gaib/protocol/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace lisan_al_gaib::protocol {

struct CmdInit {
    std::string team_name;
    double version = 18.0;
    bool goalie = false;                    // presence bit0 (flag only)
    std::optional<std::string> coach_name;  // presence bit1
};

struct CmdSynchSee {};

struct CmdClang {
    std::int32_t min_ver = 0;
    std::int32_t max_ver = 0;
};

struct CmdEar {
    std::uint8_t mode = 0;              // 0=off, 1=on
    std::optional<std::uint8_t> team;   // bit0: 0=our, 1=opp
    std::optional<std::uint8_t> kind;   // bit1: 0=complete, 1=partial
};

struct CmdCompression {
    std::int32_t level = 0;
};

struct CmdMove {
    double x = 0.0;
    double y = 0.0;
};

struct CmdDash {
    double power = 0.0;
    std::optional<double> dir; // bit0
};

struct CmdTurn {
    double moment = 0.0;
};

struct CmdKick {
    double power = 0.0;
    double dir = 0.0;
};

struct CmdTackle {
    double power_or_dir = 0.0;
    std::optional<bool> foul; // bit0
};

struct CmdCatch {
    double dir = 0.0;
};

struct CmdTurnNeck {
    double moment = 0.0;
};

struct CmdChangeView {
    ViewWidth width = ViewWidth::Normal;
    std::optional<ViewQuality> quality; // bit0
};

struct CmdChangeFocus {
    double moment_dist = 0.0;
    double moment_dir = 0.0;
};

struct CmdAttentionto {
    AttentionMode mode = AttentionMode::Off;
    std::optional<std::uint8_t> unum; // bit0
};

struct CmdDone {};
struct CmdBye {};

struct CmdSay {
    std::string message;
};

struct CmdPointto {
    std::uint8_t mode = 0; // 0=off, 1=on
    struct Target {
        double dist = 0.0;
        double dir = 0.0;
    };
    std::optional<Target> target; // bit0 (required iff mode == 1)
};

struct CmdEye {
    std::uint8_t mode = 0; // 0=off, 1=on
};

struct CmdTeamNames {};
struct CmdLook {};
struct CmdCheckBall {};

struct CmdChangePlayerType {
    std::uint8_t unum = 1;
    bool is_goalie_swap = false;
    std::optional<std::int32_t> player_type; // bit0 (required iff !is_goalie_swap)
};

struct CmdCoachSay {
    std::string canonical_message;
};

struct CmdTeamGraphic {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::vector<std::string> rows;
};

using CmdPayload = std::variant<
    CmdInit,
    CmdSynchSee,
    CmdClang,
    CmdEar,
    CmdCompression,
    CmdMove,
    CmdDash,
    CmdTurn,
    CmdKick,
    CmdTackle,
    CmdCatch,
    CmdTurnNeck,
    CmdChangeView,
    CmdChangeFocus,
    CmdAttentionto,
    CmdDone,
    CmdBye,
    CmdSay,
    CmdPointto,
    CmdEye,
    CmdTeamNames,
    CmdLook,
    CmdCheckBall,
    CmdChangePlayerType,
    CmdCoachSay,
    CmdTeamGraphic
>;

struct CmdEvent {
    std::uint64_t stream_index = 0;
    std::int32_t cycle = kPreInitCycle;
    std::uint32_t stopped_count = 0;
    Phase phase = Phase::DecisionCmd;
    std::uint16_t message_ordinal = 0;
    CmdPayload payload;

    [[nodiscard]] EventKind kind() const;
};

} // namespace lisan_al_gaib::protocol
