#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lisan_al_gaib::protocol {

inline constexpr std::array<std::uint8_t, 8> kTraceMagic = {
    'L', 'I', 'S', 'A', 'N', 'T', 'R', '\0'
};
inline constexpr std::uint16_t kTraceSchemaVersion = 1;
inline constexpr std::size_t kTraceHeaderSize = 16;
inline constexpr std::size_t kTraceRecordLenSize = 4;
inline constexpr std::size_t kTraceRecordMetaSize = 29;
inline constexpr std::int32_t kPreInitCycle = -1;

class TraceFormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class Side : std::uint8_t {
    Left = 0,
    Right = 1,
};

enum class Direction : std::uint8_t {
    Obs = 0,
    Cmd = 1,
};

enum class AgentRole : std::uint8_t {
    Player = 0,
    OnlineCoach = 1,
};

enum class Phase : std::uint8_t {
    PreInit = 0,
    Init = 1,
    ParamSetup = 2,
    Control = 3,
    Audio = 4,
    Body = 5,
    Visual = 6,
    Think = 7,
    DecisionCmd = 8,
    Disconnect = 9,
};

enum class EventKind : std::uint16_t {
    // Observations (direction == Obs)
    ObsInit = 0x0101,
    ObsServerParam = 0x0102,
    ObsPlayerParam = 0x0103,
    ObsPlayerType = 0x0104,
    ObsSenseBody = 0x0105,
    ObsSee = 0x0106,
    ObsHear = 0x0107,
    ObsThink = 0x0108,
    ObsOk = 0x0109,
    ObsChangePlayerType = 0x010A,
    ObsScore = 0x010B,
    ObsWarning = 0x010C,
    ObsCoachInit = 0x010D,
    ObsSeeGlobal = 0x010E,
    ObsClangVer = 0x010F,

    // Commands (direction == Cmd)
    CmdInit = 0x0201,
    CmdSynchSee = 0x0202,
    CmdClang = 0x0203,
    CmdEar = 0x0204,
    CmdCompression = 0x0205,
    CmdMove = 0x0206,
    CmdDash = 0x0207,
    CmdTurn = 0x0208,
    CmdKick = 0x0209,
    CmdTackle = 0x020A,
    CmdCatch = 0x020B,
    CmdTurnNeck = 0x020C,
    CmdChangeView = 0x020D,
    CmdChangeFocus = 0x020E,
    CmdAttentionto = 0x020F,
    CmdDone = 0x0210,
    CmdBye = 0x0211,
    CmdSay = 0x0212,
    CmdPointto = 0x0213,
    CmdEye = 0x0214,
    CmdTeamNames = 0x0215,
    CmdLook = 0x0216,
    CmdCheckBall = 0x0217,
    CmdChangePlayerType = 0x0218,
    CmdCoachSay = 0x0219,
    CmdTeamGraphic = 0x021A,
};

enum class ParamTag : std::uint8_t {
    Int64 = 0,
    F64 = 1,
    Bool = 2,
    Str = 3,
};

enum class SeeObjClass : std::uint8_t {
    Ball = 0,
    Goal = 1,
    Flag = 2,
    Line = 3,
    Player = 4,
};

enum class SeeGlobalObjClass : std::uint8_t {
    Goal = 0,
    Ball = 1,
    Player = 2,
};

enum class HearSenderKind : std::uint8_t {
    Referee = 0,
    Self = 1,
    OurFull = 2,
    OppFull = 3,
    OurShort = 4,
    OppShort = 5,
    PlayerDir = 6,
    OnlineCoachLeft = 7,
    OnlineCoachRight = 8,
    CoachPlayerAudio = 9,
};

enum class ViewQuality : std::uint8_t {
    High = 0,
    Low = 1,
};

enum class ViewWidth : std::uint8_t {
    Narrow = 0,
    Normal = 1,
    Wide = 2,
};

enum class FocusSide : std::uint8_t {
    None = 0,
    Left = 1,
    Right = 2,
};

enum class FoulCard : std::uint8_t {
    None = 0,
    Yellow = 1,
    Red = 2,
};

enum class AttentionMode : std::uint8_t {
    Off = 0,
    Our = 1,
    Opp = 2,
};

struct AgentId {
    Side side = Side::Left;
    std::uint8_t uniform = 1; // 1..11 for Player, 0 for OnlineCoach
    AgentRole role = AgentRole::Player;

    constexpr bool operator==(const AgentId&) const = default;
    constexpr auto operator<=>(const AgentId&) const = default;

    [[nodiscard]] std::string to_string() const;
    [[nodiscard]] std::size_t canonical_index() const; // 0..23

    [[nodiscard]] static AgentId parse(std::string_view text);
    [[nodiscard]] static AgentId from_canonical_index(std::size_t index);
};

inline constexpr std::size_t kNumPlayersPerTeam = 11;
inline constexpr std::size_t kNumPlayers = 22;
inline constexpr std::size_t kNumOnlineCoaches = 2;
inline constexpr std::size_t kNumAgents = 24;

[[nodiscard]] std::array<AgentId, kNumAgents> canonical_roster();
[[nodiscard]] std::array<AgentId, kNumPlayers> canonical_player_roster();
[[nodiscard]] std::string_view to_string(EventKind kind);
[[nodiscard]] std::string_view to_string(Phase phase);
[[nodiscard]] std::string_view to_string(AgentRole role);
[[nodiscard]] std::string_view to_string(Direction direction);
[[nodiscard]] char to_char(Side side);

} // namespace lisan_al_gaib::protocol
