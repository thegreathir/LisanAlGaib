#!/usr/bin/env python3
"""LisanAlGaib Profile E1 Parity Runner & Strict 49-Artifact Comparator.

Usage (cross-runtime parity):
    python3 parity.py \
      --reference ./run-docker \
      --embedded ./run-embedded \
      --seed 42 \
      --out results/seed42

Usage (reference self-comparison, e.g. Phase 0 U diagnostics or Phase 1 D1==D2):
    python3 parity.py \
      --reference ./run-u-docker \
      --manifest scenarios/e1_u_baseline_arm64.json \
      --seed 42 \
      --out results/u_seed42

Usage (compare embedded runtime against frozen D snapshot without Docker):
    python3 parity.py \
      --reference-snapshot snapshots/e1-d-reference-phase1 \
      --embedded ./run-embedded \
      --seed 42 \
      --out results/q_seed42

Usage (compare two existing run directories):
    python3 parity.py \
      --compare-dirs results/runA results/runB \
      --manifest scenarios/e1_u_baseline_arm64.json
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import signal
import stat
import subprocess
import sys
import uuid
from pathlib import Path
from typing import Any

from harness.comparator import MANDATORY_ARTIFACTS, ValidationError, compare_runs
from harness.manifest import ManifestError, load_manifest, manifest_sha256
from harness.snapshots import ALL_COMPONENTS, SnapshotError, extract_snapshot_seed, verify_snapshot_seed

MAX_SEED = 2_147_483_647


def _validate_seed(seed_val: int) -> int:
    if not isinstance(seed_val, int) or isinstance(seed_val, bool):
        raise ValueError(f"SEED must be an integer, got {seed_val!r}")
    if not (0 <= seed_val <= MAX_SEED):
        raise ValueError(f"SEED {seed_val} out of valid range [0, {MAX_SEED}]")
    return seed_val


def _cleanup_docker_label(run_id: str) -> None:
    """Best-effort teardown of any lingering Docker containers tagged with lisan.run_id."""
    docker_bin = shutil.which("docker")
    if not docker_bin:
        return
    try:
        res = subprocess.run(
            [docker_bin, "ps", "-aq", "--filter", f"label=lisan.run_id={run_id}"],
            capture_output=True,
            text=True,
            timeout=10,
            check=False,
        )
        cids = [c.strip() for c in res.stdout.splitlines() if c.strip()]
        if cids:
            subprocess.run(
                [docker_bin, "rm", "-f", *cids],
                capture_output=True,
                timeout=20,
                check=False,
            )
    except Exception:
        pass


def _stage_readonly_manifest(src_manifest: Path, dst_dir: Path) -> Path:
    dst_dir.mkdir(parents=True, exist_ok=True)
    staged = dst_dir / "manifest.ro.json"
    if staged.exists():
        staged.chmod(0o600)
    shutil.copyfile(src_manifest, staged)
    staged.chmod(stat.S_IRUSR | stat.S_IRGRP | stat.S_IROTH)  # 0444 read-only
    return staged


def execute_runner(
    *,
    runner_cmd: str,
    run_label: str,
    seed: int,
    run_root: Path,
    manifest_path: Path,
    timeout_sec: int,
    extra_env: dict[str, str] | None = None,
) -> tuple[Path, Path, int]:
    """Execute one isolated live match runner in a fresh empty root directory."""
    if run_root.exists():
        raise RuntimeError(f"Refusing to reuse non-empty run root: {run_root}")
    artifacts_dir = (run_root / "artifacts").resolve()
    diagnostics_dir = (run_root / "diagnostics").resolve()
    manifest_stage_dir = (run_root / "manifest_ro").resolve()
    artifacts_dir.mkdir(parents=True, exist_ok=False)
    diagnostics_dir.mkdir(parents=True, exist_ok=False)
    staged_manifest = _stage_readonly_manifest(manifest_path, manifest_stage_dir)

    run_id = f"{run_label}-{uuid.uuid4().hex[:12]}"
    env = {
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "HOME": os.environ.get("HOME", "/tmp"),
        "LC_ALL": "C",
        "LANG": "C",
        "TZ": "UTC",
        "SEED": str(seed),
        "OUTPUT_DIR": str(artifacts_dir),
        "DIAGNOSTICS_DIR": str(diagnostics_dir),
        "MANIFEST_PATH": str(staged_manifest),
        "LISAN_RUN_ID": run_id,
        "LISAN_RUN_LABEL": run_label,
    }
    if "DOCKER_HOST" in os.environ:
        env["DOCKER_HOST"] = os.environ["DOCKER_HOST"]
    if extra_env:
        env.update(extra_env)

    runner_path = Path(runner_cmd)
    cmd = [str(runner_path.resolve())] if runner_path.exists() else [runner_cmd]

    stdout_log = diagnostics_dir / "runner_stdout.log"
    stderr_log = diagnostics_dir / "runner_stderr.log"

    proc: subprocess.Popen[bytes] | None = None
    try:
        with stdout_log.open("wb") as out_f, stderr_log.open("wb") as err_f:
            proc = subprocess.Popen(
                cmd,
                env=env,
                stdout=out_f,
                stderr=err_f,
                start_new_session=True,
            )
            try:
                rc = proc.wait(timeout=timeout_sec)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(proc.pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                _cleanup_docker_label(run_id)
                raise TimeoutError(
                    f"Runner {run_label!r} exceeded watchdog timeout ({timeout_sec}s); "
                    f"diagnostics preserved at {diagnostics_dir}"
                )
    except KeyboardInterrupt:
        if proc is not None and proc.poll() is None:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        _cleanup_docker_label(run_id)
        raise
    finally:
        _cleanup_docker_label(run_id)

    return artifacts_dir, diagnostics_dir, rc


def _print_comparison_summary(res: dict[str, Any]) -> None:
    status = "PASS" if res["equal"] else "FAIL"
    print(
        f"[{status}] {res['pair']} — checked {res['files_checked']}/{len(MANDATORY_ARTIFACTS)} artifacts",
        file=sys.stderr,
    )
    if not res["equal"]:
        em = res["earliest_causal_mismatch"]
        print(
            f"  Earliest causal mismatch: {em['filename']} @ byte {em['first_diff_offset']} "
            f"(expected={em['byte_expected']} len={em['len_expected']}, "
            f"actual={em['byte_actual']} len={em['len_actual']})",
            file=sys.stderr,
        )
        print(f"  Context (expected): {json.dumps(em['context_expected'])}", file=sys.stderr)
        print(f"  Context (actual):   {json.dumps(em['context_actual'])}", file=sys.stderr)
        print(
            f"  Total differing artifacts: {res['mismatched_files_count']}",
            file=sys.stderr,
        )


def parse_args(argv: list[str]) -> argparse.Namespace:
    p = argparse.ArgumentParser(description="LisanAlGaib Profile E1 strict 49-artifact parity runner & comparator")
    p.add_argument("--reference", help="Executable runner for reference runtime (e.g. ./run-u-docker or ./run-docker)")
    p.add_argument(
        "--reference-snapshot",
        help="Frozen snapshot profile directory (e.g. snapshots/e1-d-reference-phase1) used as reference",
    )
    p.add_argument("--embedded", help="Executable runner for candidate embedded runtime (e.g. ./run-embedded)")
    p.add_argument(
        "--compare-dirs",
        nargs=2,
        metavar=("RUN_A_ROOT", "RUN_B_ROOT"),
        help="Compare two existing run roots (each containing artifacts/ and diagnostics/)",
    )
    p.add_argument("--seed", type=int, default=42, help="Nonnegative integer seed in [0, 2147483647]")
    p.add_argument(
        "--manifest",
        default=None,
        help=(
            "Path to immutable scenario manifest JSON for reference runtime "
            "(defaults to <reference-snapshot>/manifest.json when --reference-snapshot is used, "
            "otherwise scenarios/e1_u_baseline.json)"
        ),
    )
    p.add_argument(
        "--embedded-manifest",
        help="Optional separate manifest JSON for --embedded candidate (defaults to --manifest)",
    )
    p.add_argument("--out", help="Output directory for isolated run artifacts, diagnostics, and parity_report.json")
    p.add_argument("--timeout", type=int, default=600, help="Per-run watchdog timeout in seconds (default: 600)")
    return p.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv if argv is not None else sys.argv[1:])

    mode_count = sum(bool(x) for x in (args.reference, args.reference_snapshot, args.compare_dirs))
    if mode_count > 1:
        print(
            "ERROR: --reference, --reference-snapshot, and --compare-dirs are mutually exclusive.",
            file=sys.stderr,
        )
        return 2
    if mode_count == 0:
        print(
            "ERROR: One of --reference, --reference-snapshot, or --compare-dirs must be supplied.",
            file=sys.stderr,
        )
        return 2

    try:
        seed = _validate_seed(args.seed)
        if args.reference_snapshot:
            snapshot_dir = Path(args.reference_snapshot).resolve()
            default_manifest_path = snapshot_dir / "manifest.json"
            manifest_path = Path(args.manifest).resolve() if args.manifest else default_manifest_path
        else:
            snapshot_dir = None
            manifest_path = Path(args.manifest or "scenarios/e1_u_baseline.json").resolve()
        manifest = load_manifest(manifest_path)
        embedded_manifest_path = (
            Path(args.embedded_manifest).resolve() if args.embedded_manifest else manifest_path
        )
        embedded_manifest = load_manifest(embedded_manifest_path)
    except (ValueError, ManifestError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2

    if snapshot_dir is not None:
        snap_manifest = load_manifest(snapshot_dir / "manifest.json")
        if manifest_sha256(snap_manifest) != manifest_sha256(manifest):
            print(
                f"ERROR: Supplied --manifest ({manifest_path}) does not match frozen snapshot manifest "
                f"({snapshot_dir / 'manifest.json'}).",
                file=sys.stderr,
            )
            return 2

        if not args.embedded:
            try:
                res = verify_snapshot_seed(snapshot_dir, seed, deep=True)
            except SnapshotError as exc:
                print(f"SNAPSHOT VERIFICATION FAILED:\n{exc}", file=sys.stderr)
                return 1
            print(
                f"[PASS] snapshot {snapshot_dir.name}/seed_{seed} — verified 49/49 artifacts "
                f"(rcg={res['match_rcg_sha256'][:12]})",
                file=sys.stderr,
            )
            if args.out:
                out_dir = Path(args.out).resolve()
                out_dir.mkdir(parents=True, exist_ok=True)
                (out_dir / "parity_report.json").write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
            return 0

        if not args.out:
            print("ERROR: --out is required when executing --embedded against --reference-snapshot.", file=sys.stderr)
            return 2

        out_dir = Path(args.out).resolve()
        out_dir.mkdir(parents=True, exist_ok=True)
        runs_dir = out_dir / "runs"

        report: dict[str, Any] = {
            "seed": seed,
            "reference_snapshot": str(snapshot_dir),
            "manifest": str(manifest_path),
            "runtime_kind": manifest["runtime_kind"],
            "comparisons": [],
            "passed": False,
        }

        try:
            ref_art, ref_diag = extract_snapshot_seed(
                snapshot_dir,
                seed,
                runs_dir / "ref_snapshot",
                components=ALL_COMPONENTS,
                verify_checksums=True,
            )
            cand1_art, cand1_diag, cand1_rc = execute_runner(
                runner_cmd=args.embedded,
                run_label="cand1",
                seed=seed,
                run_root=runs_dir / "cand1",
                manifest_path=embedded_manifest_path,
                timeout_sec=args.timeout,
            )
            if cand1_rc != 0:
                raise RuntimeError(f"Embedded runner cand1 exited with code {cand1_rc} (diagnostics: {cand1_diag})")

            cand2_art, cand2_diag, cand2_rc = execute_runner(
                runner_cmd=args.embedded,
                run_label="cand2",
                seed=seed,
                run_root=runs_dir / "cand2",
                manifest_path=embedded_manifest_path,
                timeout_sec=args.timeout,
            )
            if cand2_rc != 0:
                raise RuntimeError(f"Embedded runner cand2 exited with code {cand2_rc} (diagnostics: {cand2_diag})")

            cand_cmp = compare_runs(
                label_a="cand1",
                artifacts_a=cand1_art,
                diagnostics_a=cand1_diag,
                label_b="cand2",
                artifacts_b=cand2_art,
                diagnostics_b=cand2_diag,
                expected_manifest=embedded_manifest,
                expected_seed=seed,
                require_exact_manifest_hash=True,
            )
            report["comparisons"].append(cand_cmp)
            _print_comparison_summary(cand_cmp)

            cross_cmp = compare_runs(
                label_a="ref_snapshot",
                artifacts_a=ref_art,
                diagnostics_a=ref_diag,
                label_b="cand1",
                artifacts_b=cand1_art,
                diagnostics_b=cand1_diag,
                expected_manifest=manifest,
                expected_seed=seed,
                require_exact_manifest_hash=False,
            )
            report["comparisons"].append(cross_cmp)
            _print_comparison_summary(cross_cmp)

            report["passed"] = bool(cand_cmp["equal"]) and bool(cross_cmp["equal"])
        except (RuntimeError, TimeoutError, ValidationError, SnapshotError) as exc:
            report["error"] = str(exc)
            print(f"ERROR: {exc}", file=sys.stderr)
            (out_dir / "parity_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            return 1

        (out_dir / "parity_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        return 0 if report["passed"] else 1

    if args.compare_dirs:
        root_a = Path(args.compare_dirs[0]).resolve()
        root_b = Path(args.compare_dirs[1]).resolve()
        try:
            res = compare_runs(
                label_a=root_a.name,
                artifacts_a=root_a / "artifacts",
                diagnostics_a=root_a / "diagnostics",
                label_b=root_b.name,
                artifacts_b=root_b / "artifacts",
                diagnostics_b=root_b / "diagnostics",
                expected_manifest=manifest,
                expected_seed=seed,
                require_exact_manifest_hash=True,
            )
        except ValidationError as exc:
            print(f"VALIDATION FAILED:\n{exc}", file=sys.stderr)
            return 1

        _print_comparison_summary(res)
        if args.out:
            out_dir = Path(args.out).resolve()
            out_dir.mkdir(parents=True, exist_ok=True)
            (out_dir / "parity_report.json").write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
        return 0 if res["equal"] else 1

    if not args.reference:
        print("ERROR: Either --reference or --compare-dirs must be supplied.", file=sys.stderr)
        return 2
    if not args.out:
        print("ERROR: --out is required when executing runners.", file=sys.stderr)
        return 2

    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    runs_dir = out_dir / "runs"

    report: dict[str, Any] = {
        "seed": seed,
        "manifest": str(manifest_path),
        "runtime_kind": manifest["runtime_kind"],
        "comparisons": [],
        "passed": False,
    }

    try:
        ref1_art, ref1_diag, ref1_rc = execute_runner(
            runner_cmd=args.reference,
            run_label="ref1",
            seed=seed,
            run_root=runs_dir / "ref1",
            manifest_path=manifest_path,
            timeout_sec=args.timeout,
        )
        if ref1_rc != 0:
            raise RuntimeError(f"Reference runner ref1 exited with code {ref1_rc} (diagnostics: {ref1_diag})")

        ref2_art, ref2_diag, ref2_rc = execute_runner(
            runner_cmd=args.reference,
            run_label="ref2",
            seed=seed,
            run_root=runs_dir / "ref2",
            manifest_path=manifest_path,
            timeout_sec=args.timeout,
        )
        if ref2_rc != 0:
            raise RuntimeError(f"Reference runner ref2 exited with code {ref2_rc} (diagnostics: {ref2_diag})")

        ref_cmp = compare_runs(
            label_a="ref1",
            artifacts_a=ref1_art,
            diagnostics_a=ref1_diag,
            label_b="ref2",
            artifacts_b=ref2_art,
            diagnostics_b=ref2_diag,
            expected_manifest=manifest,
            expected_seed=seed,
            require_exact_manifest_hash=True,
        )
        report["comparisons"].append(ref_cmp)
        _print_comparison_summary(ref_cmp)

        all_equal = bool(ref_cmp["equal"])

        if args.embedded:
            cand1_art, cand1_diag, cand1_rc = execute_runner(
                runner_cmd=args.embedded,
                run_label="cand1",
                seed=seed,
                run_root=runs_dir / "cand1",
                manifest_path=embedded_manifest_path,
                timeout_sec=args.timeout,
            )
            if cand1_rc != 0:
                raise RuntimeError(f"Embedded runner cand1 exited with code {cand1_rc} (diagnostics: {cand1_diag})")

            cand2_art, cand2_diag, cand2_rc = execute_runner(
                runner_cmd=args.embedded,
                run_label="cand2",
                seed=seed,
                run_root=runs_dir / "cand2",
                manifest_path=embedded_manifest_path,
                timeout_sec=args.timeout,
            )
            if cand2_rc != 0:
                raise RuntimeError(f"Embedded runner cand2 exited with code {cand2_rc} (diagnostics: {cand2_diag})")

            cand_cmp = compare_runs(
                label_a="cand1",
                artifacts_a=cand1_art,
                diagnostics_a=cand1_diag,
                label_b="cand2",
                artifacts_b=cand2_art,
                diagnostics_b=cand2_diag,
                expected_manifest=embedded_manifest,
                expected_seed=seed,
                require_exact_manifest_hash=True,
            )
            report["comparisons"].append(cand_cmp)
            _print_comparison_summary(cand_cmp)

            cross_cmp = compare_runs(
                label_a="ref1",
                artifacts_a=ref1_art,
                diagnostics_a=ref1_diag,
                label_b="cand1",
                artifacts_b=cand1_art,
                diagnostics_b=cand1_diag,
                expected_manifest=manifest,
                expected_seed=seed,
                require_exact_manifest_hash=False,
            )
            report["comparisons"].append(cross_cmp)
            _print_comparison_summary(cross_cmp)

            all_equal = all_equal and bool(cand_cmp["equal"]) and bool(cross_cmp["equal"])

        report["passed"] = all_equal
    except (RuntimeError, TimeoutError, ValidationError) as exc:
        report["error"] = str(exc)
        print(f"ERROR: {exc}", file=sys.stderr)
        (out_dir / "parity_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        return 1

    (out_dir / "parity_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
