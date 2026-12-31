#!/usr/bin/env python3
"""Freeze and verify deterministic reference snapshots into snapshots/<profile>/.

Supports two mutually exclusive sources:
  1. --from-matrix <DIR>: Re-verify D1 == D2 on every seed inside an existing
     verify_d_determinism.py output directory and pack deterministic .xz snapshots.
  2. --run-docker: Execute fresh D1 and D2 live Docker runs via reference/run-docker
     for every requested seed, verify D1 == D2, and pack deterministic .xz snapshots.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import shutil
import sys
import tempfile
import time
from pathlib import Path
from typing import Any

REFERENCE_ROOT = Path(__file__).resolve().parent.parent
if str(REFERENCE_ROOT) not in sys.path:
    sys.path.insert(0, str(REFERENCE_ROOT))

from harness.manifest import load_manifest, manifest_sha256, sha256_file
from harness.snapshots import (
    DEFAULT_XZ_PRESET,
    SNAPSHOT_SCHEMA_VERSION,
    SnapshotError,
    canonicalize_build_provenance,
    pack_seed_snapshot,
    profile_slug,
    verify_snapshot_profile,
)
from parity import DEFAULT_MANIFEST, DEFAULT_RUNNER, execute_runner

DEFAULT_SEEDS: list[int] = [0, 1, 7, 42, 1337, 2026, 99999, 1234567, 1000000007, 2147483647]


def _run_fresh_d_pair(
    *,
    runner: str,
    manifest_path: Path,
    seed: int,
    work_dir: Path,
    timeout_sec: int,
) -> tuple[Path, Path]:
    d1_root = work_dir / "d1"
    d2_root = work_dir / "d2"
    _, d1_diag, d1_rc = execute_runner(
        runner_cmd=runner,
        run_label=f"freeze_s{seed}_d1",
        seed=seed,
        run_root=d1_root,
        manifest_path=manifest_path,
        timeout_sec=timeout_sec,
    )
    if d1_rc != 0:
        raise SnapshotError(f"seed={seed} D1 runner failed (rc={d1_rc}, diag={d1_diag})")

    _, d2_diag, d2_rc = execute_runner(
        runner_cmd=runner,
        run_label=f"freeze_s{seed}_d2",
        seed=seed,
        run_root=d2_root,
        manifest_path=manifest_path,
        timeout_sec=timeout_sec,
    )
    if d2_rc != 0:
        raise SnapshotError(f"seed={seed} D2 runner failed (rc={d2_rc}, diag={d2_diag})")
    return d1_root, d2_root


def _freeze_one_seed(
    *,
    seed: int,
    from_matrix: Path | None,
    runner: str,
    manifest_path: Path,
    manifest: dict[str, Any],
    out_profile_dir: Path,
    preset: int,
    timeout_sec: int,
) -> tuple[dict[str, Any], Path]:
    t0 = time.monotonic()
    out_seed_dir = out_profile_dir / f"seed_{seed}"

    if from_matrix is not None:
        seed_matrix_dir = from_matrix / "seeds" / f"seed_{seed}"
        d1_root = seed_matrix_dir / "d1"
        d2_root = seed_matrix_dir / "d2"
        if not d1_root.is_dir() or not d2_root.is_dir():
            raise SnapshotError(f"Expected verified d1/ and d2/ under {seed_matrix_dir}")
        entry = pack_seed_snapshot(
            d1_root=d1_root,
            d2_root=d2_root,
            manifest=manifest,
            seed=seed,
            out_seed_dir=out_seed_dir,
            preset=preset,
        )
        prov_src = d1_root / "diagnostics" / "build_metadata.json"
        elapsed = round(time.monotonic() - t0, 2)
        print(
            f"  [FROZEN] seed={seed:<10} score={entry['score_l']}-{entry['score_r']} "
            f"rounds={entry['commit_rounds']} rcg={entry['match_rcg_sha256'][:12]} "
            f"compressed={entry['total_compressed_bytes'] / (1024 * 1024):.2f} MiB ({elapsed}s)",
            flush=True,
        )
        return entry, prov_src

    with tempfile.TemporaryDirectory(prefix=f"lisan_freeze_s{seed}_") as tmp_dir:
        d1_root, d2_root = _run_fresh_d_pair(
            runner=runner,
            manifest_path=manifest_path,
            seed=seed,
            work_dir=Path(tmp_dir),
            timeout_sec=timeout_sec,
        )
        entry = pack_seed_snapshot(
            d1_root=d1_root,
            d2_root=d2_root,
            manifest=manifest,
            seed=seed,
            out_seed_dir=out_seed_dir,
            preset=preset,
        )
        prov_bytes = (d1_root / "diagnostics" / "build_metadata.json").read_bytes()
        tmp_prov = out_profile_dir / f".tmp_prov_seed_{seed}.json"
        tmp_prov.write_bytes(prov_bytes)
        elapsed = round(time.monotonic() - t0, 2)
        print(
            f"  [FROZEN] seed={seed:<10} score={entry['score_l']}-{entry['score_r']} "
            f"rounds={entry['commit_rounds']} rcg={entry['match_rcg_sha256'][:12]} "
            f"compressed={entry['total_compressed_bytes'] / (1024 * 1024):.2f} MiB ({elapsed}s)",
            flush=True,
        )
        return entry, tmp_prov


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Freeze deterministic Runtime D snapshots for unit testing")
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument(
        "--from-matrix",
        help="Path to verified verify_d_determinism.py output directory (containing seeds/seed_<N>/{d1,d2})",
    )
    src.add_argument(
        "--run-docker",
        action="store_true",
        help="Execute fresh D1 and D2 live Docker runs via --runner for every seed",
    )
    ap.add_argument("--runner", default=str(DEFAULT_RUNNER), help="D runner script when using --run-docker")
    ap.add_argument("--manifest", default=str(DEFAULT_MANIFEST), help="Immutable scenario manifest JSON")
    ap.add_argument("--seeds", type=int, nargs="+", default=DEFAULT_SEEDS, help="Seeds to freeze")
    ap.add_argument("--out", help="Output profile directory (default: snapshots/<profile-slug>)")
    ap.add_argument("--preset", type=int, default=DEFAULT_XZ_PRESET, help="LZMA/xz compression preset (default: 6)")
    ap.add_argument("--jobs", type=int, default=5, help="Parallel worker count (default: 5)")
    ap.add_argument("--timeout", type=int, default=600, help="Per-run watchdog timeout when using --run-docker")
    ap.add_argument("--skip-final-verify", action="store_true", help="Skip deep verify_snapshot_profile() after packing")
    args = ap.parse_args(argv)

    manifest_path = Path(args.manifest).resolve()
    manifest = load_manifest(manifest_path)
    out_profile_dir = (
        Path(args.out).resolve()
        if args.out
        else (REFERENCE_ROOT.parent / "snapshots" / profile_slug(manifest["profile"])).resolve()
    )

    from_matrix = Path(args.from_matrix).resolve() if args.from_matrix else None
    if from_matrix is not None and not from_matrix.is_dir():
        print(f"ERROR: --from-matrix directory does not exist: {from_matrix}", file=sys.stderr)
        return 2

    try:
        out_profile_dir.mkdir(parents=True, exist_ok=False)
    except FileExistsError:
        ap.error(f"Output already exists: {out_profile_dir}. Choose a fresh --out directory.")

    # 1. Stage manifest.json & frozen overlay configs
    shutil.copyfile(manifest_path, out_profile_dir / "manifest.json")
    configs_dir = out_profile_dir / "configs"
    configs_dir.mkdir(parents=True, exist_ok=True)
    config_hashes: dict[str, str] = {}
    for key in ("server_overlay", "player_overlay", "coach_overlay"):
        ov = manifest["match"][key]
        src_ov = (REFERENCE_ROOT / ov["path"]).resolve()
        if not src_ov.is_file():
            raise SnapshotError(f"Missing overlay config file: {src_ov}")
        actual_hash = sha256_file(src_ov)
        if actual_hash != ov["sha256"]:
            raise SnapshotError(f"Overlay {src_ov} SHA-256 {actual_hash} != manifest {ov['sha256']}")
        dst_ov = configs_dir / src_ov.name
        shutil.copyfile(src_ov, dst_ov)
        config_hashes[src_ov.name] = actual_hash

    print(
        f"=== Freezing {len(args.seeds)} seeds for profile {manifest['profile']} "
        f"into {out_profile_dir} (jobs={args.jobs}, xz=-{args.preset}) ===",
        flush=True,
    )

    seed_entries: dict[int, dict[str, Any]] = {}
    prov_paths: dict[int, Path] = {}

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futs = {
            pool.submit(
                _freeze_one_seed,
                seed=seed,
                from_matrix=from_matrix,
                runner=args.runner,
                manifest_path=manifest_path,
                manifest=manifest,
                out_profile_dir=out_profile_dir,
                preset=args.preset,
                timeout_sec=args.timeout,
            ): seed
            for seed in args.seeds
        }
        for fut in concurrent.futures.as_completed(futs):
            seed = futs[fut]
            entry, prov_src = fut.result()
            seed_entries[seed] = entry
            prov_paths[seed] = prov_src

    # 2. Canonicalize & verify identical build_provenance.json across all seeds
    canonical_provs: dict[int, bytes] = {}
    for seed in args.seeds:
        raw_meta = json.loads(prov_paths[seed].read_text(encoding="utf-8"))
        canon = canonicalize_build_provenance(raw_meta)
        canonical_provs[seed] = (json.dumps(canon, indent=2, sort_keys=True) + "\n").encode("utf-8")
        if prov_paths[seed].name.startswith(".tmp_prov_seed_"):
            prov_paths[seed].unlink()

    first_prov = canonical_provs[args.seeds[0]]
    for seed in args.seeds[1:]:
        if canonical_provs[seed] != first_prov:
            raise SnapshotError(f"build_provenance.json differs between seed {args.seeds[0]} and seed {seed}")

    prov_out = out_profile_dir / "build_provenance.json"
    prov_out.write_bytes(first_prov)

    # 3. Write master index.json
    ordered_entries = [seed_entries[s] for s in args.seeds]
    unique_rcg_hashes = {e["match_rcg_sha256"] for e in ordered_entries}
    if len(unique_rcg_hashes) != len(ordered_entries):
        raise SnapshotError(
            f"Degenerate snapshot set: only {len(unique_rcg_hashes)}/{len(ordered_entries)} distinct match.rcg hashes"
        )

    index_data: dict[str, Any] = {
        "snapshot_schema_version": SNAPSHOT_SCHEMA_VERSION,
        "profile": manifest["profile"],
        "scenario_id": manifest["scenario_id"],
        "runtime_kind": manifest["runtime_kind"],
        "schedule_version": manifest["schedule_version"],
        "trace_schema_version": manifest["trace_schema_version"],
        "manifest_sha256": manifest_sha256(manifest),
        "build_provenance_sha256": sha256_file(prov_out),
        "configs_sha256": config_hashes,
        "compression": {
            "format": "xz",
            "preset": args.preset,
            "tar_format": "ustar-deterministic",
        },
        "distinct_rcg_hashes": len(unique_rcg_hashes),
        "total_compressed_bytes": sum(e["total_compressed_bytes"] for e in ordered_entries),
        "seeds": ordered_entries,
    }
    (out_profile_dir / "index.json").write_text(
        json.dumps(index_data, indent=2) + "\n",
        encoding="utf-8",
    )

    if not args.skip_final_verify:
        print("=== Running deep end-to-end verification across all frozen seeds ===", flush=True)
        verify_snapshot_profile(out_profile_dir, deep=True)
        print(f"=== VERIFIED: {len(ordered_entries)}/{len(ordered_entries)} seeds valid ===", flush=True)

    print(
        f"Total compressed archive size: {index_data['total_compressed_bytes'] / (1024 * 1024):.2f} MiB "
        f"across {len(ordered_entries)} seeds.",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
