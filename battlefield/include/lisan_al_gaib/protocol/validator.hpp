#pragma once

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/protocol/types.hpp"

#include <cstdint>

namespace lisan_al_gaib::protocol {

struct TraceHeader {
    std::uint16_t schema_version = kTraceSchemaVersion;
    Side side = Side::Left;
    std::uint8_t uniform = 1;
    Direction direction = Direction::Obs;
    AgentRole agent_role = AgentRole::Player;
    std::uint16_t header_flags = 0;

    constexpr bool operator==(const TraceHeader&) const = default;
    [[nodiscard]] AgentId agent_id() const;
};

[[nodiscard]] bool is_kind_allowed(AgentRole role, Direction direction, EventKind kind) noexcept;
void validate_header(const TraceHeader& header);
void validate_obs_event(AgentRole role, const ObsEvent& event);
void validate_cmd_event(AgentRole role, const CmdEvent& event);

} // namespace lisan_al_gaib::protocol
