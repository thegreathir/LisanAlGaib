#include "lisan_al_gaib/protocol/types.hpp"

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <charconv>
#include <type_traits>

namespace lisan_al_gaib::protocol {

std::string AgentId::to_string() const {
    const char s = to_char(side);
    if (role == AgentRole::OnlineCoach) {
        return std::string{s, 'C'};
    }
    std::string out(3, '0');
    out[0] = s;
    out[1] = static_cast<char>('0' + (uniform / 10));
    out[2] = static_cast<char>('0' + (uniform % 10));
    return out;
}

std::size_t AgentId::canonical_index() const {
    if (role == AgentRole::OnlineCoach) {
        return side == Side::Left ? 22 : 23;
    }
    if (uniform < 1 || uniform > 11) {
        throw TraceFormatError("Player uniform out of range [1, 11]");
    }
    const std::size_t base = (side == Side::Left) ? 0 : 11;
    return base + static_cast<std::size_t>(uniform - 1);
}

AgentId AgentId::parse(std::string_view text) {
    if (text.size() == 2 && text[1] == 'C') {
        Side s = Side::Left;
        if (text[0] == 'L' || text[0] == 'l') {
            s = Side::Left;
        } else if (text[0] == 'R' || text[0] == 'r') {
            s = Side::Right;
        } else {
            throw TraceFormatError("Invalid side in agent_id: " + std::string(text));
        }
        return AgentId{s, 0, AgentRole::OnlineCoach};
    }
    if (text.size() == 3) {
        Side s = Side::Left;
        if (text[0] == 'L' || text[0] == 'l') {
            s = Side::Left;
        } else if (text[0] == 'R' || text[0] == 'r') {
            s = Side::Right;
        } else {
            throw TraceFormatError("Invalid side in agent_id: " + std::string(text));
        }
        int unum = 0;
        const auto [ptr, ec] = std::from_chars(text.data() + 1, text.data() + 3, unum);
        if (ec == std::errc{} && ptr == text.data() + 3 && unum >= 1 && unum <= 11) {
            return AgentId{s, static_cast<std::uint8_t>(unum), AgentRole::Player};
        }
    }
    throw TraceFormatError("Invalid canonical agent_id: " + std::string(text));
}

AgentId AgentId::from_canonical_index(std::size_t index) {
    if (index < 11) {
        return AgentId{Side::Left, static_cast<std::uint8_t>(index + 1), AgentRole::Player};
    }
    if (index < 22) {
        return AgentId{Side::Right, static_cast<std::uint8_t>(index - 11 + 1), AgentRole::Player};
    }
    if (index == 22) {
        return AgentId{Side::Left, 0, AgentRole::OnlineCoach};
    }
    if (index == 23) {
        return AgentId{Side::Right, 0, AgentRole::OnlineCoach};
    }
    throw TraceFormatError("Canonical agent index out of range [0, 23]");
}

std::array<AgentId, kNumAgents> canonical_roster() {
    std::array<AgentId, kNumAgents> out{};
    for (std::size_t i = 0; i < kNumAgents; ++i) {
        out[i] = AgentId::from_canonical_index(i);
    }
    return out;
}

std::array<AgentId, kNumPlayers> canonical_player_roster() {
    std::array<AgentId, kNumPlayers> out{};
    for (std::size_t i = 0; i < kNumPlayers; ++i) {
        out[i] = AgentId::from_canonical_index(i);
    }
    return out;
}

char to_char(Side side) {
    return side == Side::Left ? 'L' : 'R';
}

std::string_view to_string(AgentRole role) {
    switch (role) {
        case AgentRole::Player: return "PLAYER";
        case AgentRole::OnlineCoach: return "ONLINE_COACH";
    }
    return "UNKNOWN_ROLE";
}

std::string_view to_string(Direction direction) {
    switch (direction) {
        case Direction::Obs: return "OBS";
        case Direction::Cmd: return "CMD";
    }
    return "UNKNOWN_DIRECTION";
}

std::string_view to_string(Phase phase) {
    switch (phase) {
        case Phase::PreInit: return "PRE_INIT";
        case Phase::Init: return "INIT";
        case Phase::ParamSetup: return "PARAM_SETUP";
        case Phase::Control: return "CONTROL";
        case Phase::Audio: return "AUDIO";
        case Phase::Body: return "BODY";
        case Phase::Visual: return "VISUAL";
        case Phase::Think: return "THINK";
        case Phase::DecisionCmd: return "DECISION_CMD";
        case Phase::Disconnect: return "DISCONNECT";
    }
    return "UNKNOWN_PHASE";
}

std::string_view to_string(EventKind kind) {
    switch (kind) {
        case EventKind::ObsInit: return "OBS_INIT";
        case EventKind::ObsServerParam: return "OBS_SERVER_PARAM";
        case EventKind::ObsPlayerParam: return "OBS_PLAYER_PARAM";
        case EventKind::ObsPlayerType: return "OBS_PLAYER_TYPE";
        case EventKind::ObsSenseBody: return "OBS_SENSE_BODY";
        case EventKind::ObsSee: return "OBS_SEE";
        case EventKind::ObsHear: return "OBS_HEAR";
        case EventKind::ObsThink: return "OBS_THINK";
        case EventKind::ObsOk: return "OBS_OK";
        case EventKind::ObsChangePlayerType: return "OBS_CHANGE_PLAYER_TYPE";
        case EventKind::ObsScore: return "OBS_SCORE";
        case EventKind::ObsWarning: return "OBS_WARNING";
        case EventKind::ObsCoachInit: return "OBS_COACH_INIT";
        case EventKind::ObsSeeGlobal: return "OBS_SEE_GLOBAL";
        case EventKind::ObsClangVer: return "OBS_CLANG_VER";
        case EventKind::CmdInit: return "CMD_INIT";
        case EventKind::CmdSynchSee: return "CMD_SYNCH_SEE";
        case EventKind::CmdClang: return "CMD_CLANG";
        case EventKind::CmdEar: return "CMD_EAR";
        case EventKind::CmdCompression: return "CMD_COMPRESSION";
        case EventKind::CmdMove: return "CMD_MOVE";
        case EventKind::CmdDash: return "CMD_DASH";
        case EventKind::CmdTurn: return "CMD_TURN";
        case EventKind::CmdKick: return "CMD_KICK";
        case EventKind::CmdTackle: return "CMD_TACKLE";
        case EventKind::CmdCatch: return "CMD_CATCH";
        case EventKind::CmdTurnNeck: return "CMD_TURN_NECK";
        case EventKind::CmdChangeView: return "CMD_CHANGE_VIEW";
        case EventKind::CmdChangeFocus: return "CMD_CHANGE_FOCUS";
        case EventKind::CmdAttentionto: return "CMD_ATTENTIONTO";
        case EventKind::CmdDone: return "CMD_DONE";
        case EventKind::CmdBye: return "CMD_BYE";
        case EventKind::CmdSay: return "CMD_SAY";
        case EventKind::CmdPointto: return "CMD_POINTTO";
        case EventKind::CmdEye: return "CMD_EYE";
        case EventKind::CmdTeamNames: return "CMD_TEAM_NAMES";
        case EventKind::CmdLook: return "CMD_LOOK";
        case EventKind::CmdCheckBall: return "CMD_CHECK_BALL";
        case EventKind::CmdChangePlayerType: return "CMD_CHANGE_PLAYER_TYPE";
        case EventKind::CmdCoachSay: return "CMD_COACH_SAY";
        case EventKind::CmdTeamGraphic: return "CMD_TEAM_GRAPHIC";
    }
    return "UNKNOWN_EVENT_KIND";
}

EventKind ObsEvent::kind() const {
    return std::visit(
        [](const auto& p) -> EventKind {
            using T = std::decay_t<decltype(p)>;
            if constexpr (std::is_same_v<T, ObsInit>) return EventKind::ObsInit;
            else if constexpr (std::is_same_v<T, ObsServerParam>) return EventKind::ObsServerParam;
            else if constexpr (std::is_same_v<T, ObsPlayerParam>) return EventKind::ObsPlayerParam;
            else if constexpr (std::is_same_v<T, ObsPlayerType>) return EventKind::ObsPlayerType;
            else if constexpr (std::is_same_v<T, ObsSenseBody>) return EventKind::ObsSenseBody;
            else if constexpr (std::is_same_v<T, ObsSee>) return EventKind::ObsSee;
            else if constexpr (std::is_same_v<T, ObsHear>) return EventKind::ObsHear;
            else if constexpr (std::is_same_v<T, ObsThink>) return EventKind::ObsThink;
            else if constexpr (std::is_same_v<T, ObsOk>) return EventKind::ObsOk;
            else if constexpr (std::is_same_v<T, ObsChangePlayerType>) return EventKind::ObsChangePlayerType;
            else if constexpr (std::is_same_v<T, ObsScore>) return EventKind::ObsScore;
            else if constexpr (std::is_same_v<T, ObsWarning>) return EventKind::ObsWarning;
            else if constexpr (std::is_same_v<T, ObsCoachInit>) return EventKind::ObsCoachInit;
            else if constexpr (std::is_same_v<T, ObsSeeGlobal>) return EventKind::ObsSeeGlobal;
            else if constexpr (std::is_same_v<T, ObsClangVer>) return EventKind::ObsClangVer;
        },
        payload
    );
}

EventKind CmdEvent::kind() const {
    return std::visit(
        [](const auto& p) -> EventKind {
            using T = std::decay_t<decltype(p)>;
            if constexpr (std::is_same_v<T, CmdInit>) return EventKind::CmdInit;
            else if constexpr (std::is_same_v<T, CmdSynchSee>) return EventKind::CmdSynchSee;
            else if constexpr (std::is_same_v<T, CmdClang>) return EventKind::CmdClang;
            else if constexpr (std::is_same_v<T, CmdEar>) return EventKind::CmdEar;
            else if constexpr (std::is_same_v<T, CmdCompression>) return EventKind::CmdCompression;
            else if constexpr (std::is_same_v<T, CmdMove>) return EventKind::CmdMove;
            else if constexpr (std::is_same_v<T, CmdDash>) return EventKind::CmdDash;
            else if constexpr (std::is_same_v<T, CmdTurn>) return EventKind::CmdTurn;
            else if constexpr (std::is_same_v<T, CmdKick>) return EventKind::CmdKick;
            else if constexpr (std::is_same_v<T, CmdTackle>) return EventKind::CmdTackle;
            else if constexpr (std::is_same_v<T, CmdCatch>) return EventKind::CmdCatch;
            else if constexpr (std::is_same_v<T, CmdTurnNeck>) return EventKind::CmdTurnNeck;
            else if constexpr (std::is_same_v<T, CmdChangeView>) return EventKind::CmdChangeView;
            else if constexpr (std::is_same_v<T, CmdChangeFocus>) return EventKind::CmdChangeFocus;
            else if constexpr (std::is_same_v<T, CmdAttentionto>) return EventKind::CmdAttentionto;
            else if constexpr (std::is_same_v<T, CmdDone>) return EventKind::CmdDone;
            else if constexpr (std::is_same_v<T, CmdBye>) return EventKind::CmdBye;
            else if constexpr (std::is_same_v<T, CmdSay>) return EventKind::CmdSay;
            else if constexpr (std::is_same_v<T, CmdPointto>) return EventKind::CmdPointto;
            else if constexpr (std::is_same_v<T, CmdEye>) return EventKind::CmdEye;
            else if constexpr (std::is_same_v<T, CmdTeamNames>) return EventKind::CmdTeamNames;
            else if constexpr (std::is_same_v<T, CmdLook>) return EventKind::CmdLook;
            else if constexpr (std::is_same_v<T, CmdCheckBall>) return EventKind::CmdCheckBall;
            else if constexpr (std::is_same_v<T, CmdChangePlayerType>) return EventKind::CmdChangePlayerType;
            else if constexpr (std::is_same_v<T, CmdCoachSay>) return EventKind::CmdCoachSay;
            else if constexpr (std::is_same_v<T, CmdTeamGraphic>) return EventKind::CmdTeamGraphic;
        },
        payload
    );
}

} // namespace lisan_al_gaib::protocol
