#pragma once

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/protocol/validator.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace lisan_al_gaib::protocol {

struct ByteSpan {
    std::size_t offset = 0;
    std::size_t length = 0;
};

struct ObsStream {
    TraceHeader header;
    std::vector<ObsEvent> events;
    std::vector<ByteSpan> record_spans;
};

struct CmdStream {
    TraceHeader header;
    std::vector<CmdEvent> events;
    std::vector<ByteSpan> record_spans;
};

[[nodiscard]] TraceHeader decode_trace_header(std::span<const std::byte> data);
[[nodiscard]] std::vector<std::byte> encode_trace_header(const TraceHeader& header);

[[nodiscard]] ObsStream decode_obs_stream(
    std::span<const std::byte> data,
    std::optional<AgentId> expected_agent = std::nullopt
);

[[nodiscard]] CmdStream decode_cmd_stream(
    std::span<const std::byte> data,
    std::optional<AgentId> expected_agent = std::nullopt
);

// Incremental writers validate the same envelopes as whole-stream encoding.
// Pass the zero-based position expected in this agent's stream.
void append_record(std::vector<std::byte>& out, AgentRole role, std::uint64_t index, const ObsEvent&);
void append_record(std::vector<std::byte>& out, AgentRole role, std::uint64_t index, const CmdEvent&);

[[nodiscard]] std::vector<std::byte> encode_obs_stream(const ObsStream& stream);
[[nodiscard]] std::vector<std::byte> encode_cmd_stream(const CmdStream& stream);

} // namespace lisan_al_gaib::protocol
