#include <catch2/catch_test_macros.hpp>

#include "lisan_al_gaib/protocol/commit_diag.hpp"
#include "support/diff_reporter.hpp"
#include "support/sha256.hpp"
#include "support/snapshot_loader.hpp"

#include <sstream>

using namespace lisan_al_gaib::protocol;
using namespace lisan_al_gaib::test_support;

TEST_CASE("Pure C++ SHA-256 matches FIPS 180-4 test vectors", "[fixture][unit]") {
    REQUIRE(sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    REQUIRE(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    REQUIRE(
        sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
    );
}

TEST_CASE("Frozen snapshot index, configs, and seed_0 archives pass read-only SHA-256 check", "[fixture]") {
    SnapshotLoader loader;
    REQUIRE(loader.index().profile == "E1-D-reference-phase1");
    REQUIRE(loader.index().seeds.size() == 10);

    // Config overlays verified against index.json SHA-256
    REQUIRE_FALSE(loader.read_config("server_d_e1.conf").empty());
    REQUIRE_FALSE(loader.read_config("player_d_e1.conf").empty());
    REQUIRE_FALSE(loader.read_config("coach_d_e1.conf").empty());

    // Archive checksums verified read-only
    REQUIRE_NOTHROW(loader.verify_seed_archives(0));

    // Decompress commit_diag and verify canonical JSONL re-formatting is 0-byte diff
    const auto snap = loader.load_seed(0, SnapshotComponent::CommitDiag);
    REQUIRE(snap.commit_diag.size() == 6849);

    std::ostringstream rebuilt;
    for (const auto& rec : snap.commit_diag) {
        rebuilt << format_commit_diag_line(rec) << '\n';
    }
    const auto diff = diff_text_lines("seed_0/commit_diag.jsonl", snap.commit_diag_raw, rebuilt.str());
    INFO(diff.value_or("OK"));
    REQUIRE_FALSE(diff.has_value());
}

TEST_CASE("All 10 frozen snapshot seeds pass read-only archive checksums", "[fixture][snapshot-all]") {
    SnapshotLoader loader;
    for (const auto& entry : loader.index().seeds) {
        DYNAMIC_SECTION("seed_" << entry.seed) {
            REQUIRE_NOTHROW(loader.verify_seed_archives(entry.seed));
        }
    }
}
