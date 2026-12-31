"""Unit, integrity, and fail-closed tamper tests for frozen reference snapshots."""

from __future__ import annotations

import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from harness.manifest import sha256_file
from harness.snapshots import (
    SEED_ARCHIVE_FILES,
    SnapshotError,
    extract_snapshot_seed,
    parse_sha256sums,
    verify_snapshot_profile,
    verify_snapshot_seed,
    write_sha256sums,
)

REFERENCE_ROOT = Path(__file__).resolve().parents[2]
PROFILE_DIR = REFERENCE_ROOT.parent / "snapshots" / "e1-d-reference-phase1"
MANIFEST_SRC = REFERENCE_ROOT / "scenarios" / "e1_d_reference.json"

EXPECTED_SEEDS = [0, 1, 7, 42, 1337, 2026, 99999, 1234567, 1000000007, 2147483647]
# Independent match.rcg SHA-256 prefixes from the original distributed verification runs.
EXPECTED_RCG_PREFIXES = {
    0: "b6f0a6dd9a36f17b",
    1: "da59494cc32ac128",
    7: "15c794f5f77aafbd",
    42: "c52c8d8141a21a8f",
    1337: "ba69d7e2d09f6ff6",
    2026: "c35900b6ee4c53c5",
    99999: "42cbe609826aff54",
    1234567: "ba4a5826698bace0",
    1000000007: "a9b5f9dfa1d70000",
    2147483647: "d2f8676099acccad",
}


def _copy_single_seed_profile(dst_profile: Path, seed: int) -> None:
    """Create an isolated temp copy of the profile containing one seed for tamper tests."""
    dst_profile.mkdir(parents=True, exist_ok=True)
    for name in ("manifest.json", "build_provenance.json", "index.json"):
        shutil.copyfile(PROFILE_DIR / name, dst_profile / name)
    shutil.copytree(PROFILE_DIR / "configs", dst_profile / "configs")
    shutil.copytree(PROFILE_DIR / f"seed_{seed}", dst_profile / f"seed_{seed}")


class TestFrozenSnapshots(unittest.TestCase):
    def test_profile_catalog_and_provenance(self) -> None:
        self.assertTrue(PROFILE_DIR.is_dir(), f"Missing frozen snapshot profile dir: {PROFILE_DIR}")
        self.assertEqual(
            (PROFILE_DIR / "manifest.json").read_bytes(),
            MANIFEST_SRC.read_bytes(),
            "Frozen manifest.json must match reference/scenarios/e1_d_reference.json byte-for-byte",
        )

        index_data = json.loads((PROFILE_DIR / "index.json").read_text(encoding="utf-8"))
        self.assertEqual(index_data["profile"], "E1-D-reference-phase1")
        self.assertEqual(index_data["distinct_rcg_hashes"], 10)
        listed_seeds = [int(s["seed"]) for s in index_data["seeds"]]
        self.assertEqual(listed_seeds, EXPECTED_SEEDS)

        for entry in index_data["seeds"]:
            s = int(entry["seed"])
            self.assertTrue(
                entry["match_rcg_sha256"].startswith(EXPECTED_RCG_PREFIXES[s]),
                f"Seed {s} match.rcg hash {entry['match_rcg_sha256']} does not match verified reference prefix",
            )
            seed_dir = PROFILE_DIR / f"seed_{s}"
            for arc in SEED_ARCHIVE_FILES:
                size_bytes = (seed_dir / arc).stat().st_size
                self.assertLess(
                    size_bytes,
                    25 * 1024 * 1024,
                    f"{seed_dir / arc} exceeds 25 MiB plain-Git target ({size_bytes} bytes)",
                )

        # Ensure build_provenance.json has zero ASLR runtime addresses in ldd lines
        prov_text = (PROFILE_DIR / "build_provenance.json").read_text(encoding="utf-8")
        self.assertIsNone(
            re.search(r"\(0x[0-9a-fA-F]+\)", prov_text),
            "build_provenance.json must not contain ASLR hex addresses",
        )

    def test_all_10_seeds_ondisk_checksums_and_canonical_metadata(self) -> None:
        res = verify_snapshot_profile(PROFILE_DIR, deep=False)
        self.assertTrue(res["valid"])
        self.assertEqual(res["indexed_seeds_count"], 10)
        self.assertEqual(res["distinct_rcg_hashes"], 10)

        for s in EXPECTED_SEEDS:
            comp = json.loads((PROFILE_DIR / f"seed_{s}" / "completion_report.json").read_text(encoding="utf-8"))
            self.assertNotIn("elapsed_sec", comp, f"seed_{s} completion_report.json leaked wall-clock elapsed_sec")
            self.assertNotIn(
                "total_polls",
                comp.get("datagram_accounting", {}),
                f"seed_{s} completion_report.json leaked non-deterministic total_polls",
            )
            self.assertEqual(comp["effective_simulator_seed"], s)
            self.assertEqual(comp["effective_hetero_seed"], s)

    def test_lazy_component_extraction(self) -> None:
        with tempfile.TemporaryDirectory(prefix="lisan_lazy_extract_") as tmp:
            art_dir, diag_dir = extract_snapshot_seed(
                PROFILE_DIR,
                42,
                Path(tmp) / "rcg_only",
                components=("rcg", "commit_diag"),
                verify_checksums=True,
            )
            self.assertEqual(sorted(p.name for p in art_dir.iterdir()), ["match.rcg"])
            self.assertTrue((diag_dir / "commit_diag.jsonl").is_file())
            self.assertTrue((diag_dir / "manifest.json").is_file())
            self.assertTrue((diag_dir / "completion_report.json").is_file())

            # Confirm canonical commit_diag.jsonl has zero 'polls' keys
            first_line = (diag_dir / "commit_diag.jsonl").read_text(encoding="utf-8").splitlines()[0]
            rec = json.loads(first_line)
            self.assertNotIn("polls", rec)
            self.assertIn("perm", rec)
            self.assertIn("rng_before", rec)

            art_cmd, _ = extract_snapshot_seed(
                PROFILE_DIR,
                42,
                Path(tmp) / "cmd_only",
                components=("cmd",),
                verify_checksums=True,
            )
            cmd_names = sorted(p.name for p in art_cmd.iterdir())
            self.assertEqual(len(cmd_names), 24)
            self.assertTrue(all(n.endswith(".cmd") for n in cmd_names))

    def test_deep_extraction_and_49_artifact_validation(self) -> None:
        verify_all = os.environ.get("LISAN_VERIFY_ALL_SNAPSHOTS", "0") == "1"
        seeds_to_check = EXPECTED_SEEDS if verify_all else [42]
        for s in seeds_to_check:
            res = verify_snapshot_seed(PROFILE_DIR, s, deep=True)
            self.assertTrue(res["valid"])
            self.assertTrue(res["deep_verified"])
            self.assertEqual(res["rcg"]["max_cycle"], 6000)

    def test_tamper_detection_fail_closed(self) -> None:
        # 1. Flip 1 byte in match.rcg.xz
        with tempfile.TemporaryDirectory(prefix="lisan_tamper_rcg_") as tmp:
            prof = Path(tmp) / "prof"
            _copy_single_seed_profile(prof, 42)
            p = prof / "seed_42" / "match.rcg.xz"
            raw = bytearray(p.read_bytes())
            raw[-1] ^= 0x01
            p.write_bytes(bytes(raw))
            with self.assertRaises(SnapshotError):
                verify_snapshot_seed(prof, 42, deep=False)

        # 2. Mutate frozen overlay config
        with tempfile.TemporaryDirectory(prefix="lisan_tamper_cfg_") as tmp:
            prof = Path(tmp) / "prof"
            _copy_single_seed_profile(prof, 42)
            cfg = prof / "configs" / "server_d_e1.conf"
            cfg.write_text(cfg.read_text(encoding="utf-8") + "\n/* tamper */\n", encoding="utf-8")
            with self.assertRaises(SnapshotError):
                verify_snapshot_seed(prof, 42, deep=False)

        # 3. Mutate uncompressed hash inside artifacts.sha256 (and update checksums.sha256)
        with tempfile.TemporaryDirectory(prefix="lisan_tamper_art_") as tmp:
            prof = Path(tmp) / "prof"
            _copy_single_seed_profile(prof, 42)
            art_sha_path = prof / "seed_42" / "artifacts.sha256"
            entries = parse_sha256sums(art_sha_path)
            orig = entries["artifacts/match.rcg"]
            entries["artifacts/match.rcg"] = ("0" if orig[0] != "0" else "1") + orig[1:]
            write_sha256sums(art_sha_path, entries)
            csum_path = prof / "seed_42" / "checksums.sha256"
            ondisk = parse_sha256sums(csum_path)
            ondisk["artifacts.sha256"] = sha256_file(art_sha_path)
            write_sha256sums(csum_path, ondisk)
            with self.assertRaises(SnapshotError):
                extract_snapshot_seed(prof, 42, Path(tmp) / "out", components=("rcg",), verify_checksums=True)

        # 4. Unexpected stray file inside seed directory
        with tempfile.TemporaryDirectory(prefix="lisan_tamper_stray_") as tmp:
            prof = Path(tmp) / "prof"
            _copy_single_seed_profile(prof, 42)
            (prof / "seed_42" / "stray.txt").write_text("oops\n", encoding="utf-8")
            with self.assertRaises(SnapshotError):
                verify_snapshot_seed(prof, 42, deep=False)

    def test_parity_cli_reference_snapshot(self) -> None:
        parity_py = REFERENCE_ROOT / "parity.py"
        with tempfile.TemporaryDirectory(prefix="lisan_parity_snap_") as tmp:
            tmp_path = Path(tmp)

            # 1. Standalone snapshot verification mode
            res_standalone = subprocess.run(
                [
                    sys.executable,
                    str(parity_py),
                    "--reference-snapshot",
                    str(PROFILE_DIR),
                    "--seed",
                    "42",
                    "--out",
                    str(tmp_path / "standalone_out"),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(res_standalone.returncode, 0, res_standalone.stderr)
            self.assertTrue((tmp_path / "standalone_out" / "parity_report.json").is_file())

            # Extract seed_42 once to serve as mock candidate payload source
            src_art, src_diag = extract_snapshot_seed(
                PROFILE_DIR,
                42,
                tmp_path / "mock_src",
                verify_checksums=True,
            )

            # 2. Passing mock --embedded runner
            mock_pass = tmp_path / "mock_pass.py"
            mock_pass.write_text(
                f"""#!/usr/bin/env python3
import os, shutil
from pathlib import Path
src_art = Path({str(src_art)!r})
src_diag = Path({str(src_diag)!r})
out_art = Path(os.environ["OUTPUT_DIR"])
out_diag = Path(os.environ["DIAGNOSTICS_DIR"])
for p in src_art.iterdir():
    shutil.copyfile(p, out_art / p.name)
for p in src_diag.iterdir():
    shutil.copyfile(p, out_diag / p.name)
""",
                encoding="utf-8",
            )
            mock_pass.chmod(mock_pass.stat().st_mode | stat.S_IXUSR)

            res_pass = subprocess.run(
                [
                    sys.executable,
                    str(parity_py),
                    "--reference-snapshot",
                    str(PROFILE_DIR),
                    "--embedded",
                    str(mock_pass),
                    "--seed",
                    "42",
                    "--out",
                    str(tmp_path / "parity_pass"),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(res_pass.returncode, 0, res_pass.stderr)
            rep_pass = json.loads((tmp_path / "parity_pass" / "parity_report.json").read_text(encoding="utf-8"))
            self.assertTrue(rep_pass["passed"])
            self.assertEqual(len(rep_pass["comparisons"]), 2)

            # 3. Failing mock --embedded runner (flips 1 byte in match.rcg)
            mock_fail = tmp_path / "mock_fail.py"
            mock_fail.write_text(
                f"""#!/usr/bin/env python3
import os, shutil
from pathlib import Path
src_art = Path({str(src_art)!r})
src_diag = Path({str(src_diag)!r})
out_art = Path(os.environ["OUTPUT_DIR"])
out_diag = Path(os.environ["DIAGNOSTICS_DIR"])
for p in src_art.iterdir():
    shutil.copyfile(p, out_art / p.name)
for p in src_diag.iterdir():
    shutil.copyfile(p, out_diag / p.name)
rcg = out_art / "match.rcg"
text = rcg.read_text(encoding="utf-8")
# Flip one valid digit in the first (show ...) record so ULG6 stays structurally valid
idx = text.find("(show 1 ")
assert idx != -1
target_pos = idx + len("(show 1 ")
while target_pos < len(text) and text[target_pos] not in "0123456789":
    target_pos += 1
replacement_digit = "9" if text[target_pos] != "9" else "8"
rcg.write_text(text[:target_pos] + replacement_digit + text[target_pos + 1:], encoding="utf-8")
""",
                encoding="utf-8",
            )
            mock_fail.chmod(mock_fail.stat().st_mode | stat.S_IXUSR)

            res_fail = subprocess.run(
                [
                    sys.executable,
                    str(parity_py),
                    "--reference-snapshot",
                    str(PROFILE_DIR),
                    "--embedded",
                    str(mock_fail),
                    "--seed",
                    "42",
                    "--out",
                    str(tmp_path / "parity_fail"),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertNotEqual(res_fail.returncode, 0)
            rep_fail = json.loads((tmp_path / "parity_fail" / "parity_report.json").read_text(encoding="utf-8"))
            self.assertFalse(rep_fail["passed"])
            cross = rep_fail["comparisons"][1]
            self.assertFalse(cross["equal"])
            self.assertEqual(cross["earliest_causal_mismatch"]["filename"], "match.rcg")


if __name__ == "__main__":
    unittest.main()
