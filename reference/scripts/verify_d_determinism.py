#!/usr/bin/env python3
"""Automated multi-seed, adversarial stress, and fail-closed verification for Runtime D.

Executes:
  1. Multi-seed D1 == D2 strict 49-artifact + commit_diag verification across all requested seeds
     (plus non-degeneracy check confirming distinct seeds yield distinct match.rcg hashes).
  2. Adversarial stress invariance suite (comparing stressed D runs 49/49 byte-for-byte against
     clean D1 on the same seed):
       - Extra empty socket polls (LISAN_EXTRA_POLLS=5)
       - Flipped admission + packet arrival order (LISAN_STRESS_DELAY_PROFILE=flip_order)
       - Deliberately delayed players & online coach (LISAN_STRESS_DELAY_PROFILE=delayed_clients)
       - Heavy CPU contention (LISAN_CPU_STRESS_WORKERS=16)
  3. Fail-closed negative tests (invalid seeds, missing player, missing coach, forbidden privileges).
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

REFERENCE_ROOT = Path(__file__).resolve().parent.parent
if str(REFERENCE_ROOT) not in sys.path:
    sys.path.insert(0, str(REFERENCE_ROOT))

from harness.comparator import compare_runs
from harness.manifest import load_manifest
from parity import DEFAULT_MANIFEST, DEFAULT_RUNNER, execute_runner

DEFAULT_SEEDS = [0, 1, 7, 42, 1337, 2026, 99999, 1234567, 1000000007, 2147483647]


def _run_seed_pair(
    *,
    runner: str,
    manifest_path: Path,
    manifest: dict[str, Any],
    seed: int,
    seed_out: Path,
    timeout_sec: int,
) -> dict[str, Any]:
    t0 = time.monotonic()
    r1_art, r1_diag, r1_rc = execute_runner(
        runner_cmd=runner,
        run_label=f"s{seed}_d1",
        seed=seed,
        run_root=seed_out / "d1",
        manifest_path=manifest_path,
        timeout_sec=timeout_sec,
    )
    if r1_rc != 0:
        raise RuntimeError(f"seed={seed} D1 failed (rc={r1_rc}, diag={r1_diag})")

    r2_art, r2_diag, r2_rc = execute_runner(
        runner_cmd=runner,
        run_label=f"s{seed}_d2",
        seed=seed,
        run_root=seed_out / "d2",
        manifest_path=manifest_path,
        timeout_sec=timeout_sec,
    )
    if r2_rc != 0:
        raise RuntimeError(f"seed={seed} D2 failed (rc={r2_rc}, diag={r2_diag})")

    cmp_res = compare_runs(
        label_a=f"seed{seed}_D1",
        artifacts_a=r1_art,
        diagnostics_a=r1_diag,
        label_b=f"seed{seed}_D2",
        artifacts_b=r2_art,
        diagnostics_b=r2_diag,
        expected_manifest=manifest,
        expected_seed=seed,
        require_exact_manifest_hash=True,
    )
    elapsed = round(time.monotonic() - t0, 2)
    rep1 = cmp_res["validation_a"]["completion_report"]
    rcg_info = cmp_res["validation_a"]["rcg"]
    commit_cmp = cmp_res.get("commit_diag_comparison") or {}
    return {
        "seed": seed,
        "equal": bool(cmp_res["equal"]),
        "files_checked": cmp_res["files_checked"],
        "mismatched_files_count": cmp_res["mismatched_files_count"],
        "earliest_causal_mismatch": cmp_res["earliest_causal_mismatch"],
        "match_rcg_sha256": cmp_res["validation_a"]["checksums"]["match.rcg"],
        "match_rcg_bytes": rcg_info.get("size_bytes"),
        "final_cycle": rcg_info.get("max_cycle"),
        "score_l": rcg_info.get("score_l"),
        "score_r": rcg_info.get("score_r"),
        "commit_rounds": commit_cmp.get("rounds"),
        "commit_diag_equal": commit_cmp.get("equal"),
        "polls_d1": commit_cmp.get("total_polls_a"),
        "polls_d2": commit_cmp.get("total_polls_b"),
        "datagram_accounting": rep1.get("datagram_accounting"),
        "oob_isolation_probe": rep1.get("oob_isolation_probe"),
        "elapsed_sec": elapsed,
        "d1_root": str(seed_out / "d1"),
    }


def _run_stress_case(
    *,
    name: str,
    runner: str,
    manifest_path: Path,
    manifest: dict[str, Any],
    seed: int,
    clean_d1_root: Path,
    stress_root: Path,
    extra_env: dict[str, str],
    timeout_sec: int,
) -> dict[str, Any]:
    t0 = time.monotonic()
    s_art, s_diag, s_rc = execute_runner(
        runner_cmd=runner,
        run_label=f"stress_{name}_s{seed}",
        seed=seed,
        run_root=stress_root,
        manifest_path=manifest_path,
        timeout_sec=timeout_sec,
        extra_env=extra_env,
    )
    if s_rc != 0:
        raise RuntimeError(f"stress {name} (seed={seed}) exited {s_rc} (diag={s_diag})")

    cmp_res = compare_runs(
        label_a=f"clean_D1_s{seed}",
        artifacts_a=clean_d1_root / "artifacts",
        diagnostics_a=clean_d1_root / "diagnostics",
        label_b=f"stress_{name}_s{seed}",
        artifacts_b=s_art,
        diagnostics_b=s_diag,
        expected_manifest=manifest,
        expected_seed=seed,
        require_exact_manifest_hash=True,
    )
    commit_cmp = cmp_res.get("commit_diag_comparison") or {}
    return {
        "name": name,
        "seed": seed,
        "extra_env": extra_env,
        "equal": bool(cmp_res["equal"]),
        "files_checked": cmp_res["files_checked"],
        "mismatched_files_count": cmp_res["mismatched_files_count"],
        "earliest_causal_mismatch": cmp_res["earliest_causal_mismatch"],
        "commit_diag_equal": commit_cmp.get("equal"),
        "polls_clean": commit_cmp.get("total_polls_a"),
        "polls_stressed": commit_cmp.get("total_polls_b"),
        "elapsed_sec": round(time.monotonic() - t0, 2),
    }


def _run_negative_tests(
    *,
    runner: str,
    manifest_path: Path,
    neg_out: Path,
) -> list[dict[str, Any]]:
    results: list[dict[str, Any]] = []

    # 1. Invalid seeds via parity.py CLI (-1 and 2147483648)
    for bad_seed in (-1, 2_147_483_648):
        p = subprocess.run(
            [
                sys.executable,
                str(REFERENCE_ROOT / "parity.py"),
                "--reference",
                runner,
                "--manifest",
                str(manifest_path),
                "--seed",
                str(bad_seed),
                "--out",
                str(neg_out / f"bad_seed_{bad_seed}"),
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        results.append(
            {
                "name": f"invalid_seed_{bad_seed}",
                "expected_fail": True,
                "actual_rc": p.returncode,
                "passed": p.returncode != 0,
                "stderr_snippet": (p.stderr or p.stdout).strip()[:240],
            }
        )

    # 2. Direct rcssserver negative tests inside frozen Docker image via run-docker
    cases = [
        (
            "missing_player_L07",
            {"LISAN_SKIP_AGENT": "L07", "LISAN_WATCHDOG_MS": "3000"},
        ),
        (
            "missing_coach_RC",
            {"LISAN_SKIP_AGENT": "RC", "LISAN_WATCHDOG_MS": "3000"},
        ),
        (
            "forbidden_fullstate_l",
            {"LISAN_SERVER_EXTRA_ARG": "server::fullstate_l=true", "LISAN_WATCHDOG_MS": "3000"},
        ),
        (
            "forbidden_offline_trainer",
            {"LISAN_SERVER_EXTRA_ARG": "server::coach=true", "LISAN_WATCHDOG_MS": "3000"},
        ),
    ]
    for name, extra_env in cases:
        _, diag_dir, rc = execute_runner(
            runner_cmd=runner,
            run_label=f"neg_{name}",
            seed=42,
            run_root=neg_out / name,
            manifest_path=manifest_path,
            timeout_sec=120,
            extra_env=extra_env,
        )
        err_snip = ""
        comp_p = diag_dir / "completion_report.json"
        if comp_p.is_file():
            err_snip = str(json.loads(comp_p.read_text(encoding="utf-8")).get("error", ""))[:240]
        results.append(
            {
                "name": name,
                "expected_fail": True,
                "actual_rc": rc,
                "passed": rc != 0,
                "error_snippet": err_snip,
            }
        )
    return results


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify Runtime D determinism across seeds, stress, and negative tests")
    ap.add_argument("--runner", default=str(DEFAULT_RUNNER), help="D runner script (default: reference/run-docker)")
    ap.add_argument("--manifest", default=str(DEFAULT_MANIFEST), help="D manifest JSON")
    ap.add_argument("--seeds", type=int, nargs="+", default=DEFAULT_SEEDS, help="Seeds to compare (D1==D2)")
    ap.add_argument("--stress-seeds", type=int, nargs="+", default=[42, 2026], help="Seeds for adversarial stress suite")
    ap.add_argument("--jobs", type=int, default=4, help="Max concurrent Docker seed pairs (default: 4)")
    ap.add_argument("--timeout", type=int, default=600, help="Per-run watchdog timeout seconds")
    ap.add_argument("--skip-stress", action="store_true")
    ap.add_argument("--skip-negative", action="store_true")
    ap.add_argument("--out", required=True, help="Output directory for matrix results and summary JSON")
    args = ap.parse_args()

    manifest_path = Path(args.manifest).resolve()
    manifest = load_manifest(manifest_path)
    out_dir = Path(args.out).resolve()
    try:
        out_dir.mkdir(parents=True, exist_ok=False)
    except FileExistsError:
        ap.error(f"Output already exists: {out_dir}. Choose a fresh --out directory.")

    summary: dict[str, Any] = {
        "manifest": str(manifest_path),
        "profile": manifest["profile"],
        "docker_digest": manifest["docker"]["image_digest"],
        "seeds": [],
        "distinct_rcg_hashes": 0,
        "stress": [],
        "negative": [],
        "all_passed": False,
    }

    print(f"=== Running {len(args.seeds)}-seed D1==D2 parity matrix (jobs={args.jobs}) ===", flush=True)
    seed_results: dict[int, dict[str, Any]] = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futs = {
            pool.submit(
                _run_seed_pair,
                runner=args.runner,
                manifest_path=manifest_path,
                manifest=manifest,
                seed=s,
                seed_out=out_dir / "seeds" / f"seed_{s}",
                timeout_sec=args.timeout,
            ): s
            for s in args.seeds
        }
        for fut in concurrent.futures.as_completed(futs):
            s = futs[fut]
            res = fut.result()
            seed_results[s] = res
            tag = "PASS" if res["equal"] else "FAIL"
            print(
                f"  [{tag}] seed={s:<10} score={res['score_l']}-{res['score_r']} "
                f"rounds={res['commit_rounds']} polls=({res['polls_d1']},{res['polls_d2']}) "
                f"rcg={res['match_rcg_sha256'][:12]} ({res['elapsed_sec']}s)",
                flush=True,
            )

    ordered_seeds = [seed_results[s] for s in args.seeds]
    summary["seeds"] = ordered_seeds
    unique_hashes = {r["match_rcg_sha256"] for r in ordered_seeds}
    summary["distinct_rcg_hashes"] = len(unique_hashes)
    seeds_ok = all(r["equal"] and r["commit_diag_equal"] for r in ordered_seeds) and (
        len(unique_hashes) == len(args.seeds)
    )
    print(
        f"Seed matrix: {sum(1 for r in ordered_seeds if r['equal'])}/{len(ordered_seeds)} PASS, "
        f"distinct match.rcg hashes={len(unique_hashes)}/{len(args.seeds)}",
        flush=True,
    )

    stress_ok = True
    if not args.skip_stress:
        print(f"=== Running adversarial stress invariance suite on seeds {args.stress_seeds} ===", flush=True)
        stress_specs = [
            ("extra_empty_polls", {"LISAN_EXTRA_POLLS": "5"}),
            ("flipped_arrival_order", {"LISAN_STRESS_DELAY_PROFILE": "flip_order"}),
            ("delayed_clients", {"LISAN_STRESS_DELAY_PROFILE": "delayed_clients"}),
            ("cpu_contention", {"LISAN_CPU_STRESS_WORKERS": "16"}),
        ]
        for s in args.stress_seeds:
            if s not in seed_results:
                raise RuntimeError(f"Stress seed {s} was not in --seeds list")
            clean_d1 = Path(seed_results[s]["d1_root"])
            for sname, senv in stress_specs:
                # Run CPU contention sequentially so it actually stresses cleanly without colliding with other runs
                res = _run_stress_case(
                    name=sname,
                    runner=args.runner,
                    manifest_path=manifest_path,
                    manifest=manifest,
                    seed=s,
                    clean_d1_root=clean_d1,
                    stress_root=out_dir / "stress" / f"seed_{s}_{sname}",
                    extra_env=senv,
                    timeout_sec=args.timeout,
                )
                summary["stress"].append(res)
                tag = "PASS" if res["equal"] else "FAIL"
                print(
                    f"  [{tag}] stress={sname:<22} seed={s} "
                    f"polls=({res['polls_clean']} -> {res['polls_stressed']}) "
                    f"commit_diag_eq={res['commit_diag_equal']} ({res['elapsed_sec']}s)",
                    flush=True,
                )
                if not res["equal"]:
                    stress_ok = False

    neg_ok = True
    if not args.skip_negative:
        print("=== Running fail-closed negative tests ===", flush=True)
        neg_res = _run_negative_tests(
            runner=args.runner,
            manifest_path=manifest_path,
            neg_out=out_dir / "negative",
        )
        summary["negative"] = neg_res
        for nr in neg_res:
            tag = "PASS" if nr["passed"] else "FAIL"
            print(f"  [{tag}] neg={nr['name']:<26} rc={nr['actual_rc']}", flush=True)
            if not nr["passed"]:
                neg_ok = False

    summary["all_passed"] = bool(seeds_ok and stress_ok and neg_ok)
    (out_dir / "d_verification_summary.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    print(f"=== OVERALL: {'PASS' if summary['all_passed'] else 'FAIL'} ===", flush=True)
    return 0 if summary["all_passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
