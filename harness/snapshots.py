"""Frozen Profile E1 snapshot packer, verifier, and lazy/full extractor.

Produces and consumes deterministic, profile-scoped snapshots under
``snapshots/<profile-slug>/`` containing:
  - Shared scenario inputs: ``manifest.json``, ``build_provenance.json``,
    ``configs/{server,player,coach}_d_e1.conf``, and ``index.json``.
  - Per-seed expected outputs under ``seed_<N>/``:
      * ``match.rcg.xz``          - compressed ULG6 game log (1 file)
      * ``cmd.tar.xz``            - compressed 24 Trace v1 .cmd streams
      * ``obs.tar.xz``            - compressed 24 Trace v1 .obs streams
      * ``commit_diag.jsonl.xz``  - compressed canonical poll-free commit schedule & RNG checkpoints
      * ``completion_report.json``- canonicalized match summary (no wall-clock/poll fields)
      * ``artifacts.sha256``      - sha256sum-compatible checksums for all 49 artifacts + commit_diag.jsonl
      * ``checksums.sha256``      - sha256sum-compatible checksums for all committed files in seed_<N>/
"""

from __future__ import annotations

import copy
import hashlib
import io
import json
import lzma
import re
import shutil
import tarfile
import tempfile
from pathlib import Path
from typing import Any, Iterable

from harness.comparator import (
    MANDATORY_ARTIFACTS,
    MANDATORY_CMD_FILES,
    MANDATORY_OBS_FILES,
    ValidationError,
    compare_runs,
    validate_run,
)
from harness.manifest import load_manifest, manifest_sha256, sha256_file

SNAPSHOT_SCHEMA_VERSION = 1
DEFAULT_XZ_PRESET = 6

VALID_COMPONENTS: frozenset[str] = frozenset({"rcg", "cmd", "obs", "commit_diag"})
ALL_COMPONENTS: tuple[str, ...] = ("rcg", "cmd", "obs", "commit_diag")

SEED_ARCHIVE_FILES: tuple[str, ...] = (
    "match.rcg.xz",
    "cmd.tar.xz",
    "obs.tar.xz",
    "commit_diag.jsonl.xz",
)
SEED_ONDISK_FILES: tuple[str, ...] = (
    "artifacts.sha256",
    "cmd.tar.xz",
    "commit_diag.jsonl.xz",
    "completion_report.json",
    "match.rcg.xz",
    "obs.tar.xz",
)
EXPECTED_UNCOMPRESSED_KEYS: tuple[str, ...] = tuple(
    sorted([f"artifacts/{name}" for name in MANDATORY_ARTIFACTS] + ["diagnostics/commit_diag.jsonl"])
)
assert len(EXPECTED_UNCOMPRESSED_KEYS) == 50

_SHA256_LINE_RE = re.compile(r"^([0-9a-f]{64})  (.+)$")
_LDD_ADDR_RE = re.compile(r"\s*\(0x[0-9a-fA-F]+\)")

_COMMIT_DIAG_CANONICAL_KEYS: tuple[str, ...] = (
    "round",
    "cycle",
    "stopped",
    "playmode",
    "rng_before",
    "rng_after",
    "perm",
    "dgrams",
)


class SnapshotError(ValueError):
    """Raised when a frozen snapshot is missing, malformed, tampered, or invalid."""


def profile_slug(profile_name: str) -> str:
    """Convert a manifest profile name (e.g. 'E1-D-reference-phase1') into a directory slug."""
    slug = re.sub(r"[^a-zA-Z0-9._-]+", "-", profile_name.strip()).strip("-").lower()
    if not slug:
        raise SnapshotError(f"Cannot derive profile slug from {profile_name!r}")
    return slug


def write_sha256sums(path: Path, entries: dict[str, str]) -> None:
    """Write standard ``sha256sum``-compatible file (sorted by relative path)."""
    lines = []
    for relpath in sorted(entries.keys()):
        digest = entries[relpath]
        if len(digest) != 64 or any(c not in "0123456789abcdef" for c in digest):
            raise SnapshotError(f"Invalid SHA-256 digest for {relpath!r}: {digest!r}")
        lines.append(f"{digest}  {relpath}\n")
    path.write_text("".join(lines), encoding="utf-8")


def parse_sha256sums(path: Path) -> dict[str, str]:
    """Parse a standard ``sha256sum`` file strictly, rejecting malformed or duplicate entries."""
    if not path.is_file():
        raise SnapshotError(f"Missing checksum file: {path}")
    result: dict[str, str] = {}
    for lineno, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        if not raw_line.strip():
            continue
        m = _SHA256_LINE_RE.match(raw_line)
        if not m:
            raise SnapshotError(f"Malformed sha256sum line in {path}:{lineno}: {raw_line!r}")
        digest, relpath = m.group(1), m.group(2)
        if relpath in result:
            raise SnapshotError(f"Duplicate path {relpath!r} in {path}:{lineno}")
        result[relpath] = digest
    if not result:
        raise SnapshotError(f"Empty checksum file: {path}")
    return result


def canonicalize_commit_diag(src_path: Path) -> bytes:
    """Strip host-timing 'polls' field and produce canonical poll-independent commit_diag.jsonl bytes."""
    if not src_path.is_file():
        raise SnapshotError(f"Missing commit_diag.jsonl: {src_path}")
    out_chunks: list[bytes] = []
    rounds = 0
    with src_path.open("r", encoding="utf-8") as f:
        for lineno, raw_line in enumerate(f, start=1):
            line = raw_line.strip()
            if not line:
                continue
            try:
                rec = json.loads(line)
            except json.JSONDecodeError as exc:
                raise SnapshotError(f"Malformed JSON in {src_path}:{lineno}: {exc}") from exc
            for req in _COMMIT_DIAG_CANONICAL_KEYS:
                if req not in rec:
                    raise SnapshotError(f"Missing key {req!r} in {src_path}:{lineno}")
            canonical = {k: rec[k] for k in _COMMIT_DIAG_CANONICAL_KEYS}
            out_chunks.append(
                json.dumps(canonical, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("utf-8")
            )
            out_chunks.append(b"\n")
            rounds += 1
    if rounds == 0:
        raise SnapshotError(f"Empty commit_diag.jsonl: {src_path}")
    return b"".join(out_chunks)


def canonicalize_completion_report(report: dict[str, Any]) -> dict[str, Any]:
    """Strip non-deterministic wall-clock and socket-poll fields from completion_report.json."""
    clean = copy.deepcopy(report)
    clean.pop("elapsed_sec", None)
    dgram_acct = clean.get("datagram_accounting")
    if isinstance(dgram_acct, dict):
        dgram_acct.pop("total_polls", None)
    return clean


def canonicalize_build_provenance(build_meta: dict[str, Any]) -> dict[str, Any]:
    """Strip ASLR hex addresses from ldd lines so build_provenance.json is byte-reproducible."""
    clean = copy.deepcopy(build_meta)
    ldd_map = clean.get("ldd")
    if isinstance(ldd_map, dict):
        for bin_name, lines in list(ldd_map.items()):
            if isinstance(lines, list):
                ldd_map[bin_name] = [_LDD_ADDR_RE.sub("", str(line)).rstrip() for line in lines]
    return clean


def _write_xz_file(dst: Path, raw_bytes: bytes, *, preset: int = DEFAULT_XZ_PRESET) -> None:
    """Compress raw bytes deterministically into an .xz file."""
    with lzma.open(
        dst,
        mode="wb",
        format=lzma.FORMAT_XZ,
        check=lzma.CHECK_CRC64,
        preset=preset,
    ) as xz_f:
        xz_f.write(raw_bytes)


def _write_deterministic_tar_xz(
    dst: Path,
    members: list[tuple[str, Path]],
    *,
    preset: int = DEFAULT_XZ_PRESET,
) -> None:
    """Pack named regular files into a reproducible USTAR .tar.xz archive (zero mtime/uid/gid)."""
    sorted_members = sorted(members, key=lambda pair: pair[0])
    with lzma.open(
        dst,
        mode="wb",
        format=lzma.FORMAT_XZ,
        check=lzma.CHECK_CRC64,
        preset=preset,
    ) as xz_f:
        with tarfile.open(fileobj=xz_f, mode="w", format=tarfile.USTAR_FORMAT) as tf:
            for arcname, src_path in sorted_members:
                data = src_path.read_bytes()
                info = tarfile.TarInfo(name=arcname)
                info.size = len(data)
                info.mtime = 0
                info.mode = 0o644
                info.uid = 0
                info.gid = 0
                info.uname = ""
                info.gname = ""
                info.type = tarfile.REGTYPE
                tf.addfile(info, io.BytesIO(data))


def _decompress_xz_to_file(src: Path, dst: Path) -> str:
    """Decompress a single .xz file to dst in streaming chunks, returning uncompressed SHA-256."""
    h = hashlib.sha256()
    with lzma.open(src, mode="rb", format=lzma.FORMAT_XZ) as xz_f, dst.open("wb") as out_f:
        while True:
            chunk = xz_f.read(262144)
            if not chunk:
                break
            h.update(chunk)
            out_f.write(chunk)
    return h.hexdigest()


def _extract_tar_xz_checked(
    src: Path,
    dst_dir: Path,
    expected_names: tuple[str, ...],
) -> dict[str, str]:
    """Extract a .tar.xz archive into dst_dir enforcing an exact filename allowlist."""
    expected_set = set(expected_names)
    seen: set[str] = set()
    extracted_hashes: dict[str, str] = {}

    try:
        with lzma.open(src, mode="rb", format=lzma.FORMAT_XZ) as xz_f:
            with tarfile.open(fileobj=xz_f, mode="r:*") as tf:
                for member in tf:
                    name = member.name
                    if "/" in name or "\\" in name or name in ("", ".", ".."):
                        raise SnapshotError(f"Unsafe tar member path {name!r} in {src}")
                    if not member.isfile():
                        raise SnapshotError(f"Non-regular tar member {name!r} in {src}")
                    if name not in expected_set:
                        raise SnapshotError(f"Unexpected tar member {name!r} in {src}")
                    if name in seen:
                        raise SnapshotError(f"Duplicate tar member {name!r} in {src}")
                    seen.add(name)

                    extracted_f = tf.extractfile(member)
                    if extracted_f is None:
                        raise SnapshotError(f"Failed to read tar member {name!r} in {src}")
                    out_path = dst_dir / name
                    h = hashlib.sha256()
                    with out_path.open("wb") as out_f:
                        while True:
                            chunk = extracted_f.read(262144)
                            if not chunk:
                                break
                            h.update(chunk)
                            out_f.write(chunk)
                    extracted_hashes[name] = h.hexdigest()
    except (lzma.LZMAError, tarfile.TarError, EOFError) as exc:
        raise SnapshotError(f"Corrupt archive {src}: {exc}") from exc

    missing = sorted(expected_set - seen)
    if missing:
        raise SnapshotError(f"Archive {src} missing expected members ({len(missing)}): {missing}")
    return extracted_hashes


def pack_seed_snapshot(
    *,
    d1_root: Path,
    d2_root: Path | None,
    manifest: dict[str, Any],
    seed: int,
    out_seed_dir: Path,
    preset: int = DEFAULT_XZ_PRESET,
) -> dict[str, Any]:
    """Validate D1 (and D1==D2 when d2_root is provided) and write a frozen seed snapshot directory."""
    art_1 = d1_root / "artifacts"
    diag_1 = d1_root / "diagnostics"

    if d2_root is not None:
        cmp_res = compare_runs(
            label_a=f"seed{seed}_D1",
            artifacts_a=art_1,
            diagnostics_a=diag_1,
            label_b=f"seed{seed}_D2",
            artifacts_b=d2_root / "artifacts",
            diagnostics_b=d2_root / "diagnostics",
            expected_manifest=manifest,
            expected_seed=seed,
            require_exact_manifest_hash=True,
        )
        if not cmp_res["equal"]:
            raise SnapshotError(
                f"Refusing to freeze seed {seed}: D1 != D2 "
                f"(mismatched_files={cmp_res['mismatched_files_count']}, "
                f"earliest={cmp_res['earliest_causal_mismatch']})"
            )
        commit_cmp = cmp_res.get("commit_diag_comparison")
        if not commit_cmp or not commit_cmp.get("equal"):
            raise SnapshotError(f"Refusing to freeze seed {seed}: commit_diag.jsonl mismatch or missing")
        val_info = cmp_res["validation_a"]
    else:
        val_info = validate_run(
            artifacts_dir=art_1,
            diagnostics_dir=diag_1,
            expected_manifest=manifest,
            expected_seed=seed,
            require_exact_manifest_hash=True,
        )
        if not val_info.get("commit_diag"):
            raise SnapshotError(f"Refusing to freeze seed {seed}: commit_diag.jsonl missing")

    if out_seed_dir.exists():
        shutil.rmtree(out_seed_dir)
    out_seed_dir.mkdir(parents=True, exist_ok=True)

    # 1. Canonical completion_report.json
    clean_report = canonicalize_completion_report(val_info["completion_report"])
    comp_path = out_seed_dir / "completion_report.json"
    comp_path.write_text(json.dumps(clean_report, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    # 2. Compressed ULG6 game log (match.rcg.xz)
    rcg_raw = (art_1 / "match.rcg").read_bytes()
    _write_xz_file(out_seed_dir / "match.rcg.xz", rcg_raw, preset=preset)

    # 3. Compressed 24 Trace v1 .cmd streams (cmd.tar.xz)
    _write_deterministic_tar_xz(
        out_seed_dir / "cmd.tar.xz",
        [(name, art_1 / name) for name in MANDATORY_CMD_FILES],
        preset=preset,
    )

    # 4. Compressed 24 Trace v1 .obs streams (obs.tar.xz)
    _write_deterministic_tar_xz(
        out_seed_dir / "obs.tar.xz",
        [(name, art_1 / name) for name in MANDATORY_OBS_FILES],
        preset=preset,
    )

    # 5. Compressed canonical poll-free commit_diag.jsonl (commit_diag.jsonl.xz)
    canonical_commit_bytes = canonicalize_commit_diag(diag_1 / "commit_diag.jsonl")
    commit_canonical_sha = hashlib.sha256(canonical_commit_bytes).hexdigest()
    if commit_canonical_sha != val_info["commit_diag"]["canonical_sha256"]:
        raise SnapshotError(
            f"Internal canonical commit_diag hash mismatch for seed {seed}: "
            f"{commit_canonical_sha} != {val_info['commit_diag']['canonical_sha256']}"
        )
    _write_xz_file(out_seed_dir / "commit_diag.jsonl.xz", canonical_commit_bytes, preset=preset)

    # 6. Uncompressed artifacts.sha256 (all 49 mandatory files + canonical commit_diag.jsonl)
    uncompressed_hashes = {f"artifacts/{name}": digest for name, digest in val_info["checksums"].items()}
    uncompressed_hashes["diagnostics/commit_diag.jsonl"] = commit_canonical_sha
    write_sha256sums(out_seed_dir / "artifacts.sha256", uncompressed_hashes)

    # 7. On-disk checksums.sha256 (all committed files in seed_<N>/)
    ondisk_hashes = {name: sha256_file(out_seed_dir / name) for name in SEED_ONDISK_FILES}
    write_sha256sums(out_seed_dir / "checksums.sha256", ondisk_hashes)

    rcg_info = val_info["rcg"]
    archive_sizes = {name: (out_seed_dir / name).stat().st_size for name in SEED_ARCHIVE_FILES}
    return {
        "seed": seed,
        "dir": f"seed_{seed}",
        "final_cycle": rcg_info["max_cycle"],
        "score_l": rcg_info["score_l"],
        "score_r": rcg_info["score_r"],
        "commit_rounds": val_info["commit_diag"]["rounds"],
        "round_datagrams": clean_report.get("datagram_accounting", {}).get("total_round_dgrams"),
        "match_rcg_bytes": rcg_info["size_bytes"],
        "match_rcg_sha256": val_info["checksums"]["match.rcg"],
        "commit_diag_canonical_sha256": commit_canonical_sha,
        "checksums_sha256": sha256_file(out_seed_dir / "checksums.sha256"),
        "artifacts_sha256": ondisk_hashes["artifacts.sha256"],
        "archives": {
            name: {
                "size_bytes": archive_sizes[name],
                "sha256": ondisk_hashes[name],
            }
            for name in SEED_ARCHIVE_FILES
        },
        "total_compressed_bytes": sum(archive_sizes.values()),
    }


def verify_profile_inputs(profile_dir: Path) -> dict[str, Any]:
    """Verify profile-level manifest.json and frozen overlay configs under configs/."""
    manifest_path = profile_dir / "manifest.json"
    if not manifest_path.is_file():
        raise SnapshotError(f"Missing profile manifest: {manifest_path}")
    manifest = load_manifest(manifest_path)

    configs_dir = profile_dir / "configs"
    if not configs_dir.is_dir():
        raise SnapshotError(f"Missing profile configs directory: {configs_dir}")

    expected_overlays: dict[str, str] = {}
    for key in ("server_overlay", "player_overlay", "coach_overlay"):
        ov = manifest["match"][key]
        fname = Path(ov["path"]).name
        expected_overlays[fname] = ov["sha256"]

    actual_files = sorted(p.name for p in configs_dir.iterdir())
    if actual_files != sorted(expected_overlays.keys()):
        raise SnapshotError(
            f"Unexpected configs/ file set in {configs_dir}: actual={actual_files}, "
            f"expected={sorted(expected_overlays.keys())}"
        )

    for fname, expected_hash in expected_overlays.items():
        actual_hash = sha256_file(configs_dir / fname)
        if actual_hash != expected_hash:
            raise SnapshotError(
                f"Frozen config SHA-256 mismatch for {configs_dir / fname}: "
                f"actual={actual_hash} != manifest={expected_hash}"
            )

    return manifest


def verify_seed_ondisk(seed_dir: Path) -> tuple[dict[str, str], dict[str, str]]:
    """Verify exact on-disk file allowlist and checksums.sha256 for one seed directory."""
    if not seed_dir.is_dir():
        raise SnapshotError(f"Missing seed snapshot directory: {seed_dir}")

    expected_entries = sorted(list(SEED_ONDISK_FILES) + ["checksums.sha256"])
    actual_entries = sorted(p.name for p in seed_dir.iterdir())
    if actual_entries != expected_entries:
        raise SnapshotError(
            f"Unexpected file set in {seed_dir}: actual={actual_entries}, expected={expected_entries}"
        )

    ondisk_expected = parse_sha256sums(seed_dir / "checksums.sha256")
    if sorted(ondisk_expected.keys()) != sorted(SEED_ONDISK_FILES):
        raise SnapshotError(
            f"{seed_dir / 'checksums.sha256'} key mismatch: "
            f"got={sorted(ondisk_expected.keys())}, expected={sorted(SEED_ONDISK_FILES)}"
        )

    for relpath, expected_hash in ondisk_expected.items():
        actual_hash = sha256_file(seed_dir / relpath)
        if actual_hash != expected_hash:
            raise SnapshotError(
                f"On-disk checksum mismatch for {seed_dir / relpath}: "
                f"actual={actual_hash} != expected={expected_hash}"
            )

    uncompressed_expected = parse_sha256sums(seed_dir / "artifacts.sha256")
    if tuple(sorted(uncompressed_expected.keys())) != EXPECTED_UNCOMPRESSED_KEYS:
        raise SnapshotError(
            f"{seed_dir / 'artifacts.sha256'} must list exact 50 keys "
            f"(49 artifacts + diagnostics/commit_diag.jsonl)"
        )

    return ondisk_expected, uncompressed_expected


def extract_snapshot_seed(
    profile_dir: Path,
    seed: int,
    dest_root: Path,
    *,
    components: Iterable[str] = ALL_COMPONENTS,
    verify_checksums: bool = True,
) -> tuple[Path, Path]:
    """Extract selected snapshot components into dest_root/{artifacts,diagnostics} with fail-closed verification."""
    comp_set = set(components)
    unknown = sorted(comp_set - VALID_COMPONENTS)
    if unknown:
        raise SnapshotError(f"Unknown snapshot components requested: {unknown} (valid: {sorted(VALID_COMPONENTS)})")
    if not comp_set:
        raise SnapshotError("At least one snapshot component must be requested")

    verify_profile_inputs(profile_dir)
    seed_dir = profile_dir / f"seed_{seed}"
    if verify_checksums:
        _, expected_uncompressed = verify_seed_ondisk(seed_dir)
    else:
        expected_uncompressed = parse_sha256sums(seed_dir / "artifacts.sha256")

    if dest_root.exists() and any(dest_root.iterdir()):
        raise SnapshotError(f"Refusing to extract snapshot into non-empty directory: {dest_root}")
    artifacts_dir = (dest_root / "artifacts").resolve()
    diagnostics_dir = (dest_root / "diagnostics").resolve()
    artifacts_dir.mkdir(parents=True, exist_ok=True)
    diagnostics_dir.mkdir(parents=True, exist_ok=True)

    # Always stage profile manifest & canonical completion_report in diagnostics/
    shutil.copyfile(profile_dir / "manifest.json", diagnostics_dir / "manifest.json")
    shutil.copyfile(seed_dir / "completion_report.json", diagnostics_dir / "completion_report.json")

    extracted_hashes: dict[str, str] = {}

    if "rcg" in comp_set:
        try:
            rcg_hash = _decompress_xz_to_file(seed_dir / "match.rcg.xz", artifacts_dir / "match.rcg")
        except (lzma.LZMAError, EOFError) as exc:
            raise SnapshotError(f"Corrupt archive {seed_dir / 'match.rcg.xz'}: {exc}") from exc
        extracted_hashes["artifacts/match.rcg"] = rcg_hash

    if "cmd" in comp_set:
        cmd_hashes = _extract_tar_xz_checked(seed_dir / "cmd.tar.xz", artifacts_dir, MANDATORY_CMD_FILES)
        for name, digest in cmd_hashes.items():
            extracted_hashes[f"artifacts/{name}"] = digest

    if "obs" in comp_set:
        obs_hashes = _extract_tar_xz_checked(seed_dir / "obs.tar.xz", artifacts_dir, MANDATORY_OBS_FILES)
        for name, digest in obs_hashes.items():
            extracted_hashes[f"artifacts/{name}"] = digest

    if "commit_diag" in comp_set:
        try:
            cd_hash = _decompress_xz_to_file(
                seed_dir / "commit_diag.jsonl.xz",
                diagnostics_dir / "commit_diag.jsonl",
            )
        except (lzma.LZMAError, EOFError) as exc:
            raise SnapshotError(f"Corrupt archive {seed_dir / 'commit_diag.jsonl.xz'}: {exc}") from exc
        extracted_hashes["diagnostics/commit_diag.jsonl"] = cd_hash

    if verify_checksums:
        for relpath, actual_hash in extracted_hashes.items():
            expected_hash = expected_uncompressed[relpath]
            if actual_hash != expected_hash:
                raise SnapshotError(
                    f"Extracted payload SHA-256 mismatch for {relpath} (seed={seed}): "
                    f"actual={actual_hash} != expected={expected_hash}"
                )

    return artifacts_dir, diagnostics_dir


def verify_snapshot_seed(
    profile_dir: Path,
    seed: int,
    *,
    deep: bool = True,
) -> dict[str, Any]:
    """Verify a single frozen seed snapshot (fast checksums, plus optional deep 49-artifact validation)."""
    manifest = verify_profile_inputs(profile_dir)
    seed_dir = profile_dir / f"seed_{seed}"
    ondisk_hashes, uncompressed_hashes = verify_seed_ondisk(seed_dir)

    # Cross-check against index.json if present
    index_path = profile_dir / "index.json"
    if index_path.is_file():
        index_data = json.loads(index_path.read_text(encoding="utf-8"))
        by_seed = {int(entry["seed"]): entry for entry in index_data.get("seeds", [])}
        if seed not in by_seed:
            raise SnapshotError(f"Seed {seed} missing from {index_path}")
        entry = by_seed[seed]
        if entry.get("match_rcg_sha256") != uncompressed_hashes["artifacts/match.rcg"]:
            raise SnapshotError(
                f"index.json match_rcg_sha256 mismatch for seed {seed}: "
                f"index={entry.get('match_rcg_sha256')} != artifacts.sha256={uncompressed_hashes['artifacts/match.rcg']}"
            )
        if entry.get("commit_diag_canonical_sha256") != uncompressed_hashes["diagnostics/commit_diag.jsonl"]:
            raise SnapshotError(f"index.json commit_diag_canonical_sha256 mismatch for seed {seed}")
        if entry.get("checksums_sha256") != sha256_file(seed_dir / "checksums.sha256"):
            raise SnapshotError(f"index.json checksums_sha256 mismatch for seed {seed}")
        if entry.get("artifacts_sha256") != ondisk_hashes["artifacts.sha256"]:
            raise SnapshotError(f"index.json artifacts_sha256 mismatch for seed {seed}")
        for arc_name in SEED_ARCHIVE_FILES:
            arc_entry = entry.get("archives", {}).get(arc_name, {})
            if arc_entry.get("sha256") != ondisk_hashes[arc_name]:
                raise SnapshotError(f"index.json archive hash mismatch for seed {seed} {arc_name}")

    result: dict[str, Any] = {
        "seed": seed,
        "valid": True,
        "deep_verified": False,
        "match_rcg_sha256": uncompressed_hashes["artifacts/match.rcg"],
        "commit_diag_canonical_sha256": uncompressed_hashes["diagnostics/commit_diag.jsonl"],
    }

    if deep:
        with tempfile.TemporaryDirectory(prefix=f"lisan_snap_verify_s{seed}_") as tmp_dir:
            art_dir, diag_dir = extract_snapshot_seed(
                profile_dir,
                seed,
                Path(tmp_dir),
                components=ALL_COMPONENTS,
                verify_checksums=True,
            )
            try:
                val = validate_run(
                    artifacts_dir=art_dir,
                    diagnostics_dir=diag_dir,
                    expected_manifest=manifest,
                    expected_seed=seed,
                    require_exact_manifest_hash=True,
                )
            except ValidationError as exc:
                raise SnapshotError(f"Deep run validation failed for seed {seed}:\n{exc}") from exc
            result["deep_verified"] = True
            result["rcg"] = val["rcg"]
            result["commit_rounds"] = val["commit_diag"]["rounds"]

    return result


def verify_snapshot_profile(
    profile_dir: Path,
    *,
    deep: bool = True,
    seeds: list[int] | None = None,
) -> dict[str, Any]:
    """Verify an entire frozen snapshot profile directory (index, manifest, configs, provenance, seeds)."""
    manifest = verify_profile_inputs(profile_dir)
    index_path = profile_dir / "index.json"
    if not index_path.is_file():
        raise SnapshotError(f"Missing snapshot index.json: {index_path}")
    index_data = json.loads(index_path.read_text(encoding="utf-8"))

    if index_data.get("snapshot_schema_version") != SNAPSHOT_SCHEMA_VERSION:
        raise SnapshotError(
            f"Unsupported snapshot_schema_version: {index_data.get('snapshot_schema_version')}"
        )
    if index_data.get("profile") != manifest["profile"]:
        raise SnapshotError(
            f"index.json profile {index_data.get('profile')!r} != manifest profile {manifest['profile']!r}"
        )
    if index_data.get("manifest_sha256") != manifest_sha256(manifest):
        raise SnapshotError(
            f"index.json manifest_sha256 mismatch: "
            f"{index_data.get('manifest_sha256')} != {manifest_sha256(manifest)}"
        )

    prov_path = profile_dir / "build_provenance.json"
    if not prov_path.is_file():
        raise SnapshotError(f"Missing build_provenance.json: {prov_path}")
    if index_data.get("build_provenance_sha256") != sha256_file(prov_path):
        raise SnapshotError("index.json build_provenance_sha256 mismatch")

    indexed_seeds = [int(s["seed"]) for s in index_data.get("seeds", [])]
    if not indexed_seeds:
        raise SnapshotError(f"No seeds listed in {index_path}")

    # Enforce distinct match.rcg hashes across all indexed seeds (non-degeneracy)
    rcg_hashes = [s["match_rcg_sha256"] for s in index_data["seeds"]]
    if len(set(rcg_hashes)) != len(indexed_seeds):
        raise SnapshotError(
            f"Non-unique match.rcg hashes across snapshot seeds: "
            f"{len(set(rcg_hashes))}/{len(indexed_seeds)} distinct"
        )

    target_seeds = indexed_seeds if seeds is None else seeds
    seed_results = []
    for seed in target_seeds:
        seed_results.append(verify_snapshot_seed(profile_dir, seed, deep=deep))

    return {
        "valid": True,
        "profile": manifest["profile"],
        "manifest_sha256": manifest_sha256(manifest),
        "indexed_seeds_count": len(indexed_seeds),
        "distinct_rcg_hashes": len(set(rcg_hashes)),
        "verified_seeds": seed_results,
    }
