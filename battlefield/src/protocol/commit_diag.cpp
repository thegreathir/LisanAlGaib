#include "lisan_al_gaib/protocol/commit_diag.hpp"

#include <sstream>

namespace lisan_al_gaib::protocol {

std::string format_commit_diag_line(const CommitDiagRecord& rec) {
    // Keys sorted lexicographically matching canonical snapshot commit_diag.jsonl:
    // cycle, dgrams, perm, playmode, rng_after, rng_before, round, stopped
    std::ostringstream oss;
    oss << "{\"cycle\":" << rec.cycle << ",\"dgrams\":{";
    bool first = true;
    for (const auto& [k, v] : rec.dgrams) {
        if (!first) oss << ',';
        first = false;
        oss << '"' << k << "\":" << v;
    }
    oss << "},\"perm\":[";
    for (std::size_t i = 0; i < rec.perm.size(); ++i) {
        if (i > 0) oss << ',';
        oss << '"' << rec.perm[i] << '"';
    }
    oss << "],\"playmode\":" << rec.playmode
        << ",\"rng_after\":" << rec.rng_after
        << ",\"rng_before\":" << rec.rng_before
        << ",\"round\":" << rec.round
        << ",\"stopped\":" << rec.stopped
        << '}';
    return oss.str();
}

} // namespace lisan_al_gaib::protocol
