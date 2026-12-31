#pragma once

#include "lisan_al_gaib/protocol/types.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace lisan_al_gaib::protocol {

struct CommitDiagRecord {
    std::uint64_t round = 0;
    std::int32_t cycle = 0;
    std::uint32_t stopped = 0;
    std::int32_t playmode = 0;
    std::uint32_t rng_before = 0;
    std::uint32_t rng_after = 0;
    std::vector<std::string> perm;
    std::map<std::string, std::uint32_t> dgrams;

    bool operator==(const CommitDiagRecord&) const = default;
};

// Formats a single canonical JSONL line matching snapshots commit_diag.jsonl
[[nodiscard]] std::string format_commit_diag_line(const CommitDiagRecord& rec);

} // namespace lisan_al_gaib::protocol
