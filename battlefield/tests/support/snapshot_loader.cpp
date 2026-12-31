#include "support/snapshot_loader.hpp"

#include "support/sha256.hpp"
#include "support/xz_tar.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace lisan_al_gaib::test_support {

namespace {

std::string read_file_text(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::in);
    if (!ifs) {
        throw std::runtime_error("Failed to open read-only file: " + path.string());
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::string strip_extension(const std::string& filename, std::string_view suffix) {
    if (filename.size() >= suffix.size() &&
        filename.compare(filename.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return filename.substr(0, filename.size() - suffix.size());
    }
    return filename;
}

std::vector<protocol::CommitDiagRecord> parse_commit_diag_jsonl(const std::string& text) {
    std::vector<protocol::CommitDiagRecord> records;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        const auto j = nlohmann::json::parse(line);
        protocol::CommitDiagRecord r;
        r.round = j.at("round").get<std::uint64_t>();
        r.cycle = j.at("cycle").get<std::int32_t>();
        r.stopped = j.at("stopped").get<std::uint32_t>();
        r.playmode = j.at("playmode").get<std::int32_t>();
        r.rng_before = j.at("rng_before").get<std::uint32_t>();
        r.rng_after = j.at("rng_after").get<std::uint32_t>();
        r.perm = j.at("perm").get<std::vector<std::string>>();
        r.dgrams = j.at("dgrams").get<std::map<std::string, std::uint32_t>>();
        records.push_back(std::move(r));
    }
    return records;
}

} // namespace

std::filesystem::path SnapshotLoader::default_snapshot_root() {
    return std::filesystem::path(LISAN_AL_GAIB_SNAPSHOT_DIR);
}

SnapshotLoader::SnapshotLoader(std::filesystem::path root) : root_(std::move(root)) {
    const auto index_path = root_ / "index.json";
    const auto j = nlohmann::json::parse(read_file_text(index_path));
    index_.profile = j.at("profile").get<std::string>();
    index_.scenario_id = j.at("scenario_id").get<std::string>();
    index_.manifest_sha256 = j.at("manifest_sha256").get<std::string>();
    index_.configs_sha256 = j.at("configs_sha256").get<std::map<std::string, std::string>>();
    for (const auto& s : j.at("seeds")) {
        SeedIndexEntry e;
        e.seed = s.at("seed").get<std::int32_t>();
        e.dir = s.at("dir").get<std::string>();
        e.final_cycle = s.at("final_cycle").get<std::int32_t>();
        e.score_l = s.at("score_l").get<std::int32_t>();
        e.score_r = s.at("score_r").get<std::int32_t>();
        e.commit_rounds = s.at("commit_rounds").get<std::uint64_t>();
        e.round_datagrams = s.at("round_datagrams").get<std::uint64_t>();
        e.match_rcg_sha256 = s.at("match_rcg_sha256").get<std::string>();
        e.commit_diag_sha256 = s.at("commit_diag_canonical_sha256").get<std::string>();
        index_.seeds.push_back(std::move(e));
    }

    // Fail-closed verification of canonical manifest.json SHA-256
    const auto manifest_json = nlohmann::json::parse(read_file_text(root_ / "manifest.json"));
    const std::string actual_manifest_sha = sha256_hex(manifest_json.dump(-1, ' ', true));
    if (actual_manifest_sha != index_.manifest_sha256) {
        throw std::runtime_error(
            "Snapshot manifest.json SHA-256 mismatch: expected " + index_.manifest_sha256 +
            ", got " + actual_manifest_sha
        );
    }
}

std::map<std::string, std::string> SnapshotLoader::parse_sha256_file(const std::filesystem::path& path) {
    std::map<std::string, std::string> out;
    std::istringstream iss(read_file_text(path));
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        // Format: "<64-hex>  <relative-path>"
        const auto sep = line.find("  ");
        if (sep != 64) {
            throw std::runtime_error("Malformed sha256sum line in " + path.string() + ": " + line);
        }
        out.emplace(line.substr(66), line.substr(0, 64));
    }
    return out;
}

void SnapshotLoader::verify_seed_archives(std::int32_t seed) const {
    const auto seed_dir = root_ / ("seed_" + std::to_string(seed));
    const auto checksums = parse_sha256_file(seed_dir / "checksums.sha256");
    if (checksums.empty()) {
        throw std::runtime_error("Empty checksums.sha256 in " + seed_dir.string());
    }
    for (const auto& [rel_path, expected_hex] : checksums) {
        const std::string actual = sha256_file_hex(seed_dir / rel_path);
        if (actual != expected_hex) {
            throw std::runtime_error(
                "Frozen archive checksum mismatch for seed_" + std::to_string(seed) + "/" +
                rel_path + ": expected " + expected_hex + ", got " + actual
            );
        }
    }
}

std::string SnapshotLoader::read_config(const std::string& filename) const {
    const auto it = index_.configs_sha256.find(filename);
    if (it == index_.configs_sha256.end()) {
        throw std::runtime_error("Unknown frozen config filename: " + filename);
    }
    const std::string content = read_file_text(root_ / "configs" / filename);
    const std::string actual = sha256_hex(content);
    if (actual != it->second) {
        throw std::runtime_error("Frozen config SHA-256 mismatch for " + filename);
    }
    return content;
}

LoadedSeedSnapshot SnapshotLoader::load_seed(std::int32_t seed, SnapshotComponent components) const {
    const auto seed_dir = root_ / ("seed_" + std::to_string(seed));
    LoadedSeedSnapshot out;
    out.seed = seed;
    out.expected_artifact_sha256 = parse_sha256_file(seed_dir / "artifacts.sha256");

    auto verify_artifact = [&](const std::string& key, std::span<const std::byte> bytes) {
        const auto it = out.expected_artifact_sha256.find(key);
        if (it == out.expected_artifact_sha256.end()) {
            throw std::runtime_error("Missing artifact key in artifacts.sha256: " + key);
        }
        const std::string actual = sha256_hex(bytes);
        if (actual != it->second) {
            throw std::runtime_error(
                "Decompressed snapshot SHA-256 mismatch for " + key +
                ": expected " + it->second + ", got " + actual
            );
        }
    };

    if (has_component(components, SnapshotComponent::Rcg)) {
        const auto bytes = decompress_xz_file(seed_dir / "match.rcg.xz");
        verify_artifact("artifacts/match.rcg", bytes);
        out.match_rcg.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    if (has_component(components, SnapshotComponent::Cmd)) {
        auto files = extract_tar_xz_file(seed_dir / "cmd.tar.xz");
        for (auto& [fname, bytes] : files) {
            verify_artifact("artifacts/" + fname, bytes);
            out.cmd_raw.emplace(strip_extension(fname, ".cmd"), std::move(bytes));
        }
        if (out.cmd_raw.size() != protocol::kNumAgents) {
            throw std::runtime_error(
                "Expected 24 .cmd files in cmd.tar.xz, got " + std::to_string(out.cmd_raw.size())
            );
        }
    }

    if (has_component(components, SnapshotComponent::Obs)) {
        auto files = extract_tar_xz_file(seed_dir / "obs.tar.xz");
        for (auto& [fname, bytes] : files) {
            verify_artifact("artifacts/" + fname, bytes);
            out.obs_raw.emplace(strip_extension(fname, ".obs"), std::move(bytes));
        }
        if (out.obs_raw.size() != protocol::kNumAgents) {
            throw std::runtime_error(
                "Expected 24 .obs files in obs.tar.xz, got " + std::to_string(out.obs_raw.size())
            );
        }
    }

    if (has_component(components, SnapshotComponent::CommitDiag)) {
        const auto bytes = decompress_xz_file(seed_dir / "commit_diag.jsonl.xz");
        verify_artifact("diagnostics/commit_diag.jsonl", bytes);
        out.commit_diag_raw.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        out.commit_diag = parse_commit_diag_jsonl(out.commit_diag_raw);
    }

    return out;
}

} // namespace lisan_al_gaib::test_support
