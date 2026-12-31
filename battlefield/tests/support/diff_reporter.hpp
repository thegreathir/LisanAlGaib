#pragma once

#include "lisan_al_gaib/protocol/commit_diag.hpp"
#include "lisan_al_gaib/protocol/trace_v1.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lisan_al_gaib::test_support {

// Returns std::nullopt when byte sequences are identical, or a detailed first-divergence report
[[nodiscard]] std::optional<std::string> diff_bytes(
    std::string_view label,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
);

[[nodiscard]] std::optional<std::string> diff_text_lines(
    std::string_view label,
    std::string_view expected,
    std::string_view actual
);

[[nodiscard]] std::optional<std::string> diff_obs_streams(
    std::string_view agent_id,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
);

[[nodiscard]] std::string format_cmd_payload(const protocol::CmdPayload& p);

[[nodiscard]] std::optional<std::string> diff_cmd_streams(
    std::string_view agent_id,
    std::span<const std::byte> expected,
    std::span<const std::byte> actual
);

[[nodiscard]] std::optional<std::string> diff_commit_diag(
    const std::vector<protocol::CommitDiagRecord>& expected,
    const std::vector<protocol::CommitDiagRecord>& actual
);

} // namespace lisan_al_gaib::test_support
