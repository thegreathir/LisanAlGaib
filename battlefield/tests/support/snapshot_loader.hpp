#pragma once

#include "lisan_al_gaib/protocol/commit_diag.hpp"
#include "lisan_al_gaib/protocol/trace_v1.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace lisan_al_gaib::test_support {

enum class SnapshotComponent : std::uint32_t {
    None = 0,
    Rcg = 1U << 0,
    Cmd = 1U << 1,
    Obs = 1U << 2,
    CommitDiag = 1U << 3,
    All = Rcg | Cmd | Obs | CommitDiag,
};

constexpr SnapshotComponent operator|(SnapshotComponent a, SnapshotComponent b) noexcept {
    return static_cast<SnapshotComponent>(
        static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b)
    );
}

constexpr bool has_component(SnapshotComponent mask, SnapshotComponent flag) noexcept {
    return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(flag)) != 0;
}

struct SeedIndexEntry {
    std::int32_t seed = 0;
    std::string dir;
    std::int32_t final_cycle = 0;
    std::int32_t score_l = 0;
    std::int32_t score_r = 0;
    std::uint64_t commit_rounds = 0;
    std::uint64_t round_datagrams = 0;
    std::string match_rcg_sha256;
    std::string commit_diag_sha256;
};

struct SnapshotIndex {
    std::string profile;
    std::string scenario_id;
    std::string manifest_sha256;
    std::map<std::string, std::string> configs_sha256;
    std::vector<SeedIndexEntry> seeds;
};

struct LoadedSeedSnapshot {
    std::int32_t seed = 0;
    std::map<std::string, std::string> expected_artifact_sha256;

    // Populated according to requested SnapshotComponent mask
    std::string match_rcg;
    std::map<std::string, std::vector<std::byte>> cmd_raw; // key: "L01".."RC"
    std::map<std::string, std::vector<std::byte>> obs_raw; // key: "L01".."RC"
    std::string commit_diag_raw;
    std::vector<protocol::CommitDiagRecord> commit_diag;
};

// Strictly read-only loader for snapshots/e1-d-reference-phase1/
class SnapshotLoader {
public:
    explicit SnapshotLoader(std::filesystem::path root = default_snapshot_root());

    [[nodiscard]] static std::filesystem::path default_snapshot_root();
    [[nodiscard]] const std::filesystem::path& root() const noexcept { return root_; }
    [[nodiscard]] const SnapshotIndex& index() const noexcept { return index_; }

    // Verifies checksums.sha256 for committed archive files in seed_<N>/ (read-only)
    void verify_seed_archives(std::int32_t seed) const;

    // Reads frozen overlay configs (read-only) and verifies against index.json SHA-256
    [[nodiscard]] std::string read_config(const std::string& filename) const;

    // Lazily decompresses requested components into memory and verifies against artifacts.sha256
    [[nodiscard]] LoadedSeedSnapshot load_seed(
        std::int32_t seed,
        SnapshotComponent components = SnapshotComponent::All
    ) const;

private:
    [[nodiscard]] static std::map<std::string, std::string> parse_sha256_file(
        const std::filesystem::path& path
    );

    std::filesystem::path root_;
    SnapshotIndex index_;
};

} // namespace lisan_al_gaib::test_support
