#include "lisan_al_gaib/protocol/validator.hpp"

#include <string>

namespace lisan_al_gaib::protocol {

AgentId TraceHeader::agent_id() const {
    return AgentId{side, uniform, agent_role};
}

bool is_kind_allowed(AgentRole role, Direction direction, EventKind kind) noexcept {
    if (role != AgentRole::Player && role != AgentRole::OnlineCoach) return false;
    if (direction == Direction::Obs) {
        if (role == AgentRole::Player) {
            switch (kind) {
                case EventKind::ObsInit:
                case EventKind::ObsServerParam:
                case EventKind::ObsPlayerParam:
                case EventKind::ObsPlayerType:
                case EventKind::ObsSenseBody:
                case EventKind::ObsSee:
                case EventKind::ObsHear:
                case EventKind::ObsThink:
                case EventKind::ObsOk:
                case EventKind::ObsChangePlayerType:
                case EventKind::ObsScore:
                case EventKind::ObsWarning:
                    return true;
                default:
                    return false;
            }
        }
        switch (kind) {
            case EventKind::ObsCoachInit:
            case EventKind::ObsServerParam:
            case EventKind::ObsPlayerParam:
            case EventKind::ObsPlayerType:
            case EventKind::ObsSeeGlobal:
            case EventKind::ObsHear:
            case EventKind::ObsClangVer:
            case EventKind::ObsThink:
            case EventKind::ObsOk:
            case EventKind::ObsChangePlayerType:
            case EventKind::ObsScore:
            case EventKind::ObsWarning:
                return true;
            default:
                return false;
        }
    }

    if (role == AgentRole::Player) {
        switch (kind) {
            case EventKind::CmdInit:
            case EventKind::CmdSynchSee:
            case EventKind::CmdClang:
            case EventKind::CmdEar:
            case EventKind::CmdCompression:
            case EventKind::CmdMove:
            case EventKind::CmdDash:
            case EventKind::CmdTurn:
            case EventKind::CmdKick:
            case EventKind::CmdTackle:
            case EventKind::CmdCatch:
            case EventKind::CmdTurnNeck:
            case EventKind::CmdChangeView:
            case EventKind::CmdChangeFocus:
            case EventKind::CmdAttentionto:
            case EventKind::CmdSay:
            case EventKind::CmdPointto:
            case EventKind::CmdDone:
            case EventKind::CmdBye:
                return true;
            default:
                return false;
        }
    }

    switch (kind) {
        case EventKind::CmdInit:
        case EventKind::CmdEye:
        case EventKind::CmdEar:
        case EventKind::CmdTeamNames:
        case EventKind::CmdLook:
        case EventKind::CmdCheckBall:
        case EventKind::CmdChangePlayerType:
        case EventKind::CmdCoachSay:
        case EventKind::CmdTeamGraphic:
        case EventKind::CmdCompression:
        case EventKind::CmdDone:
        case EventKind::CmdBye:
            return true;
        default:
            return false;
    }
}

void validate_header(const TraceHeader& header) {
    if (header.schema_version != kTraceSchemaVersion) {
        throw TraceFormatError("Unsupported schema_version: " + std::to_string(header.schema_version));
    }
    if (header.side != Side::Left && header.side != Side::Right) {
        throw TraceFormatError("Invalid header side");
    }
    if (header.direction != Direction::Obs && header.direction != Direction::Cmd) {
        throw TraceFormatError("Invalid header direction");
    }
    if (header.agent_role == AgentRole::Player) {
        if (header.uniform < 1 || header.uniform > 11) {
            throw TraceFormatError("Player uniform out of range [1, 11]");
        }
    } else if (header.agent_role == AgentRole::OnlineCoach) {
        if (header.uniform != 0) {
            throw TraceFormatError("Online coach uniform must be 0");
        }
    } else {
        throw TraceFormatError("Invalid header agent_role");
    }
    if (header.header_flags != 0) {
        throw TraceFormatError("Header flags must be 0 in Trace v1");
    }
}

void validate_obs_event(AgentRole role, const ObsEvent& event) {
    const EventKind kind = event.kind();
    if (!is_kind_allowed(role, Direction::Obs, kind)) {
        throw TraceFormatError(
            std::string("EventKind ") + std::string(to_string(kind)) +
            " not allowed for role=" + std::string(to_string(role)) + " direction=OBS"
        );
    }
    if (const auto* init = std::get_if<ObsInit>(&event.payload)) {
        if (init->uniform < 1 || init->uniform > 11) {
            throw TraceFormatError("OBS_INIT uniform out of range [1, 11]");
        }
    } else if (const auto* see = std::get_if<ObsSee>(&event.payload)) {
        for (const auto& obj : see->objects) {
            if (obj.obj_flags & ~0x0FU) {
                throw TraceFormatError("OBS_SEE object has unknown flag bits");
            }
        }
    } else if (const auto* sg = std::get_if<ObsSeeGlobal>(&event.payload)) {
        for (const auto& obj : sg->objects) {
            if (obj.obj_flags & ~0x3FU) {
                throw TraceFormatError("OBS_SEE_GLOBAL object has unknown flag bits");
            }
        }
    }
}

void validate_cmd_event(AgentRole role, const CmdEvent& event) {
    const EventKind kind = event.kind();
    if (!is_kind_allowed(role, Direction::Cmd, kind)) {
        throw TraceFormatError(
            std::string("EventKind ") + std::string(to_string(kind)) +
            " not allowed for role=" + std::string(to_string(role)) + " direction=CMD"
        );
    }
    if (const auto* ear = std::get_if<CmdEar>(&event.payload)) {
        if (ear->mode > 1) {
            throw TraceFormatError("CMD_EAR mode out of range");
        }
        if (ear->team && *ear->team > 1) {
            throw TraceFormatError("CMD_EAR team out of range");
        }
        if (ear->kind && *ear->kind > 1) {
            throw TraceFormatError("CMD_EAR kind out of range");
        }
    } else if (const auto* eye = std::get_if<CmdEye>(&event.payload)) {
        if (eye->mode > 1) {
            throw TraceFormatError("CMD_EYE mode out of range");
        }
    } else if (const auto* pt = std::get_if<CmdPointto>(&event.payload)) {
        if (pt->mode > 1) {
            throw TraceFormatError("CMD_POINTTO mode out of range");
        }
        if (pt->mode == 1 && !pt->target.has_value()) {
            throw TraceFormatError("CMD_POINTTO mode=on requires target");
        }
        if (pt->mode == 0 && pt->target.has_value()) {
            throw TraceFormatError("CMD_POINTTO mode=off must not have target");
        }
    } else if (const auto* cpt = std::get_if<CmdChangePlayerType>(&event.payload)) {
        if (cpt->unum < 1 || cpt->unum > 11) {
            throw TraceFormatError("CMD_CHANGE_PLAYER_TYPE unum out of range [1, 11]");
        }
        if (!cpt->is_goalie_swap && !cpt->player_type.has_value()) {
            throw TraceFormatError("CMD_CHANGE_PLAYER_TYPE requires player_type when not goalie swap");
        }
        if (cpt->is_goalie_swap && cpt->player_type.has_value()) {
            throw TraceFormatError("CMD_CHANGE_PLAYER_TYPE goalie swap must not include player_type");
        }
    }
}

} // namespace lisan_al_gaib::protocol
