"""Strict 49-artifact run validator, byte-for-byte comparator, and triage engine."""

from __future__ import annotations

import hashlib
import json
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from harness.manifest import (
    EXPECTED_ROSTER,
    ManifestError,
    compare_common_manifest_fields,
    load_manifest,
    manifest_sha256,
    sha256_file,
    verify_effective_player_params,
    verify_effective_server_params,
)
from harness.rcg_validator import RcgValidationError, locate_offset_in_rcg, validate_ulg6_file
from harness.trace_v1 import (
    AgentRole,
    Direction,
    EventKind,
    TraceFormatError,
    locate_offset_in_trace,
    parse_agent_id,
    read_trace_file,
)

MANDATORY_OBS_FILES: tuple[str, ...] = tuple(f"{aid}.obs" for aid in EXPECTED_ROSTER)
MANDATORY_CMD_FILES: tuple[str, ...] = tuple(f"{aid}.cmd" for aid in EXPECTED_ROSTER)
MANDATORY_ARTIFACTS: tuple[str, ...] = ("match.rcg",) + MANDATORY_OBS_FILES + MANDATORY_CMD_FILES
assert len(MANDATORY_ARTIFACTS) == 49


class ValidationError(ValueError):
    """Raised when a run fails structural, manifest, protocol, or completion validation."""


@dataclass(frozen=True)
class ByteMismatch:
    filename: str
    first_diff_offset: int
    len_expected: int
    len_actual: int
    byte_expected: int | None  # None == EOF
    byte_actual: int | None  # None == EOF
    context_expected: dict[str, Any]
    context_actual: dict[str, Any]

    def causal_sort_key(self) -> tuple[int, int, int, int, str]:
        ctx = self.context_expected
        cycle = int(ctx.get("cycle", 10**9))
        stopped = int(ctx.get("stopped_count", 10**9))
        phase_code = int(ctx.get("phase_code", 10**9))
        if self.filename.endswith(".obs"):
            dir_rank = 0
        elif self.filename.endswith(".cmd"):
            dir_rank = 1
        else:
            dir_rank = 2
        return (cycle, stopped, phase_code, dir_rank, self.filename)

    def to_dict(self) -> dict[str, Any]:
        return {
            "filename": self.filename,
            "first_diff_offset": self.first_diff_offset,
            "len_expected": self.len_expected,
            "len_actual": self.len_actual,
            "byte_expected": f"0x{self.byte_expected:02x}" if self.byte_expected is not None else "EOF",
            "byte_actual": f"0x{self.byte_actual:02x}" if self.byte_actual is not None else "EOF",
            "context_expected": self.context_expected,
            "context_actual": self.context_actual,
        }


def _first_byte_diff(path_a: Path, path_b: Path) -> tuple[int, int, int, int | None, int | None] | None:
    """Compare two files byte-for-byte including trailing bytes. Returns None if identical."""
    data_a = path_a.read_bytes()
    data_b = path_b.read_bytes()
    if data_a == data_b:
        return None
    len_a = len(data_a)
    len_b = len(data_b)
    common = min(len_a, len_b)
    for i in range(common):
        if data_a[i] != data_b[i]:
            return (i, len_a, len_b, data_a[i], data_b[i])
    byte_a = data_a[common] if common < len_a else None
    byte_b = data_b[common] if common < len_b else None
    return (common, len_a, len_b, byte_a, byte_b)


def validate_run(
    *,
    artifacts_dir: Path,
    diagnostics_dir: Path,
    expected_manifest: dict[str, Any],
    expected_seed: int | None = None,
    require_exact_manifest_hash: bool = True,
) -> dict[str, Any]:
    """Validate all 49 mandatory artifacts, manifest integrity, effective params, and diagnostics."""
    errors: list[str] = []

    if not artifacts_dir.is_dir():
        raise ValidationError(f"Artifacts directory missing: {artifacts_dir}")
    if not diagnostics_dir.is_dir():
        raise ValidationError(f"Diagnostics directory missing: {diagnostics_dir}")

    # 1. Exact 49 mandatory files present and non-empty
    actual_entries = sorted(p.name for p in artifacts_dir.iterdir())
    expected_set = set(MANDATORY_ARTIFACTS)
    actual_set = set(actual_entries)
    missing = sorted(expected_set - actual_set)
    extra = sorted(actual_set - expected_set)
    if missing:
        errors.append(f"Missing mandatory artifacts ({len(missing)}): {missing}")
    if extra:
        errors.append(f"Unexpected extra entries in OUTPUT_DIR ({len(extra)}): {extra}")

    empty_files = []
    for name in MANDATORY_ARTIFACTS:
        p = artifacts_dir / name
        if p.is_file() and p.stat().st_size == 0:
            empty_files.append(name)
    if empty_files:
        errors.append(f"Empty (0-byte) mandatory artifacts prohibited: {empty_files}")

    # 2. Archived manifest integrity
    archived_manifest_path = diagnostics_dir / "manifest.json"
    archived_manifest: dict[str, Any] | None = None
    if not archived_manifest_path.is_file():
        errors.append(f"Missing archived manifest: {archived_manifest_path}")
    else:
        try:
            archived_manifest = load_manifest(archived_manifest_path)
            if require_exact_manifest_hash:
                if manifest_sha256(archived_manifest) != manifest_sha256(expected_manifest):
                    errors.append(
                        f"Archived manifest SHA-256 mismatch: "
                        f"archived={manifest_sha256(archived_manifest)} != expected={manifest_sha256(expected_manifest)}"
                    )
            else:
                common_diffs = compare_common_manifest_fields(expected_manifest, archived_manifest)
                errors.extend(common_diffs)
        except ManifestError as exc:
            errors.append(f"Archived manifest invalid: {exc}")

    # 3. Completion report validation
    report_path = diagnostics_dir / "completion_report.json"
    report: dict[str, Any] | None = None
    if not report_path.is_file():
        errors.append(f"Missing completion_report.json: {report_path}")
    else:
        try:
            report = json.loads(report_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError as exc:
            errors.append(f"Malformed completion_report.json: {exc}")
        if isinstance(report, dict):
            if report.get("exit_code") != 0:
                errors.append(f"Non-zero run exit_code: {report.get('exit_code')}")
            if report.get("all_processes_ok") is not True:
                errors.append(f"Not all processes exited cleanly: all_processes_ok={report.get('all_processes_ok')}")
            if report.get("online_coaches_count", -1) != 2:
                errors.append(
                    f"Profile E1 requires exactly 2 online coaches (LC, RC), got online_coaches_count={report.get('online_coaches_count')}"
                )
            if report.get("offline_trainers_count", -1) != 0:
                errors.append(
                    f"Offline trainers forbidden in E1: offline_trainers_count={report.get('offline_trainers_count')}"
                )
            if report.get("monitors_count", -1) != 0:
                errors.append(f"Monitors forbidden in E1: monitors_count={report.get('monitors_count')}")
            if report.get("udp_endpoint_violations_count", 0) != 0:
                errors.append(
                    f"UDP endpoint violations detected: count={report.get('udp_endpoint_violations_count')}"
                )
            if report.get("illegal_protocol_violations_count", -1) != 0:
                errors.append(
                    f"Illegal protocol/privilege violations detected: "
                    f"count={report.get('illegal_protocol_violations_count')}"
                )
            roster = report.get("roster")
            if roster is None or sorted(roster) != sorted(EXPECTED_ROSTER):
                errors.append(f"Invalid 24-agent roster in completion_report.json: {roster!r}")

            sim_seed = report.get("effective_simulator_seed")
            hetero_seed = report.get("effective_hetero_seed")
            if not isinstance(sim_seed, int) or isinstance(sim_seed, bool):
                errors.append(f"Unknown or missing effective_simulator_seed: {sim_seed!r}")
            if not isinstance(hetero_seed, int) or isinstance(hetero_seed, bool):
                errors.append(f"Unknown or missing effective_hetero_seed: {hetero_seed!r}")

            runtime_kind = (archived_manifest or expected_manifest)["runtime_kind"]
            if runtime_kind != "U" and expected_seed is not None:
                if sim_seed != expected_seed:
                    errors.append(
                        f"Effective simulator seed {sim_seed} != requested SEED {expected_seed}"
                    )
                if hetero_seed != expected_seed:
                    errors.append(
                        f"Effective heteroplayer seed {hetero_seed} != requested SEED {expected_seed}"
                    )

    # 4. Validate match.rcg (ULG6 uncompressed, effective server_param & normal completion)
    rcg_info: dict[str, Any] = {}
    rcg_path = artifacts_dir / "match.rcg"
    if rcg_path.is_file() and rcg_path.stat().st_size > 0:
        try:
            rcg_info = validate_ulg6_file(
                rcg_path,
                expected_team_l=expected_manifest["match"]["teams"]["L"]["name"],
                expected_team_r=expected_manifest["match"]["teams"]["R"]["name"],
                require_time_over=True,
            )
            sp_errors = verify_effective_server_params(expected_manifest, rcg_info.get("server_params", {}))
            for err in sp_errors:
                errors.append(f"match.rcg {err}")
            pp_errors = verify_effective_player_params(expected_manifest, rcg_info.get("player_params", {}))
            for err in pp_errors:
                errors.append(f"match.rcg {err}")
        except RcgValidationError as exc:
            errors.append(f"match.rcg validation failed: {exc}")

    # 5. Validate all 48 Trace v1 streams (44 player + 4 online coach)
    trace_stats: dict[str, Any] = {}
    synch_mode = bool(expected_manifest["match"]["synch_mode"])
    for aid in EXPECTED_ROSTER:
        side, unum, role = parse_agent_id(aid)

        obs_path = artifacts_dir / f"{aid}.obs"
        if obs_path.is_file() and obs_path.stat().st_size > 0:
            try:
                _, recs, _ = read_trace_file(
                    obs_path,
                    expected_side=side,
                    expected_uniform=unum,
                    expected_direction=Direction.OBS,
                    expected_role=role,
                )
                kinds = [r.event_kind for r in recs]
                expected_init = EventKind.OBS_INIT if role is AgentRole.PLAYER else EventKind.OBS_COACH_INIT
                if expected_init not in kinds:
                    errors.append(f"{obs_path.name}: missing {expected_init.name} record")
                if EventKind.OBS_SERVER_PARAM not in kinds:
                    errors.append(f"{obs_path.name}: missing OBS_SERVER_PARAM record")
                if EventKind.OBS_PLAYER_PARAM not in kinds:
                    errors.append(f"{obs_path.name}: missing OBS_PLAYER_PARAM record")
                pt_count = sum(1 for k in kinds if k is EventKind.OBS_PLAYER_TYPE)
                if pt_count < 18:
                    errors.append(f"{obs_path.name}: expected >= 18 OBS_PLAYER_TYPE records, got {pt_count}")
                trace_stats[obs_path.name] = {"records": len(recs), "size_bytes": obs_path.stat().st_size}
            except TraceFormatError as exc:
                errors.append(f"{obs_path.name}: {exc}")

        cmd_path = artifacts_dir / f"{aid}.cmd"
        if cmd_path.is_file() and cmd_path.stat().st_size > 0:
            try:
                _, recs, _ = read_trace_file(
                    cmd_path,
                    expected_side=side,
                    expected_uniform=unum,
                    expected_direction=Direction.CMD,
                    expected_role=role,
                )
                kinds = [r.event_kind for r in recs]
                if EventKind.CMD_INIT not in kinds:
                    errors.append(f"{cmd_path.name}: missing CMD_INIT record")
                if synch_mode and EventKind.CMD_DONE not in kinds:
                    errors.append(f"{cmd_path.name}: synch_mode enabled but zero CMD_DONE records found")
                trace_stats[cmd_path.name] = {"records": len(recs), "size_bytes": cmd_path.stat().st_size}
            except TraceFormatError as exc:
                errors.append(f"{cmd_path.name}: {exc}")

    if errors:
        raise ValidationError("Run validation failed:\n  - " + "\n  - ".join(errors))

    checksums = {name: sha256_file(artifacts_dir / name) for name in MANDATORY_ARTIFACTS}
    rcg_summary = {k: v for k, v in rcg_info.items() if k not in ("server_params", "player_params")}

    commit_diag_info: dict[str, Any] | None = None
    commit_diag_path = diagnostics_dir / "commit_diag.jsonl"
    if commit_diag_path.is_file():
        commit_diag_info = _summarize_commit_diag(commit_diag_path)

    return {
        "valid": True,
        "artifact_count": len(MANDATORY_ARTIFACTS),
        "rcg": rcg_summary,
        "manifest_sha256": manifest_sha256(archived_manifest) if archived_manifest else None,
        "completion_report": report,
        "trace_stats": trace_stats,
        "checksums": checksums,
        "commit_diag": commit_diag_info,
    }


def _summarize_commit_diag(path: Path) -> dict[str, Any]:
    """Validate deterministic commit diagnostics JSONL and hash poll-independent fields."""
    h = hashlib.sha256()
    rounds = 0
    total_polls = 0
    with path.open("r", encoding="utf-8") as f:
        for lineno, raw_line in enumerate(f, start=1):
            line = raw_line.strip()
            if not line:
                continue
            try:
                rec = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValidationError(f"Malformed JSON in {path.name}:{lineno}: {exc}") from exc
            for req in ("round", "cycle", "stopped", "playmode", "rng_before", "rng_after", "perm", "dgrams"):
                if req not in rec:
                    raise ValidationError(f"Missing key {req!r} in {path.name}:{lineno}")
            canonical = {
                "round": rec["round"],
                "cycle": rec["cycle"],
                "stopped": rec["stopped"],
                "playmode": rec["playmode"],
                "rng_before": rec["rng_before"],
                "rng_after": rec["rng_after"],
                "perm": rec["perm"],
                "dgrams": rec["dgrams"],
            }
            h.update(json.dumps(canonical, sort_keys=True, separators=(",", ":")).encode("utf-8"))
            h.update(b"\n")
            total_polls += int(rec.get("polls", 0))
            rounds += 1
    if rounds == 0:
        raise ValidationError(f"Empty commit_diag.jsonl: {path}")
    return {
        "rounds": rounds,
        "total_polls": total_polls,
        "canonical_sha256": h.hexdigest(),
    }


def _compare_commit_diags(path_a: Path, path_b: Path) -> dict[str, Any] | None:
    """Compare poll-independent commit permutations and RNG checkpoints across two D runs."""
    if not (path_a.is_file() and path_b.is_file()):
        return None
    lines_a = [json.loads(ln) for ln in path_a.read_text(encoding="utf-8").splitlines() if ln.strip()]
    lines_b = [json.loads(ln) for ln in path_b.read_text(encoding="utf-8").splitlines() if ln.strip()]
    keys = ("round", "cycle", "stopped", "playmode", "rng_before", "rng_after", "perm", "dgrams")
    common = min(len(lines_a), len(lines_b))
    for i in range(common):
        ca = {k: lines_a[i][k] for k in keys}
        cb = {k: lines_b[i][k] for k in keys}
        if ca != cb:
            return {
                "equal": False,
                "rounds_a": len(lines_a),
                "rounds_b": len(lines_b),
                "first_diff_round": i,
                "expected": ca,
                "actual": cb,
            }
    if len(lines_a) != len(lines_b):
        return {
            "equal": False,
            "rounds_a": len(lines_a),
            "rounds_b": len(lines_b),
            "first_diff_round": common,
            "expected": None,
            "actual": None,
        }
    return {
        "equal": True,
        "rounds": len(lines_a),
        "total_polls_a": sum(int(x.get("polls", 0)) for x in lines_a),
        "total_polls_b": sum(int(x.get("polls", 0)) for x in lines_b),
    }


def compare_runs(
    *,
    label_a: str,
    artifacts_a: Path,
    diagnostics_a: Path,
    label_b: str,
    artifacts_b: Path,
    diagnostics_b: Path,
    expected_manifest: dict[str, Any],
    expected_seed: int | None = None,
    require_exact_manifest_hash: bool = True,
) -> dict[str, Any]:
    """Validate both runs and perform strict byte-for-byte comparison across all 49 artifacts."""
    val_a = validate_run(
        artifacts_dir=artifacts_a,
        diagnostics_dir=diagnostics_a,
        expected_manifest=expected_manifest,
        expected_seed=expected_seed,
        require_exact_manifest_hash=require_exact_manifest_hash,
    )
    val_b = validate_run(
        artifacts_dir=artifacts_b,
        diagnostics_dir=diagnostics_b,
        expected_manifest=expected_manifest,
        expected_seed=expected_seed,
        require_exact_manifest_hash=require_exact_manifest_hash,
    )

    mismatches: list[ByteMismatch] = []
    for name in MANDATORY_ARTIFACTS:
        pa = artifacts_a / name
        pb = artifacts_b / name
        diff = _first_byte_diff(pa, pb)
        if diff is not None:
            offset, len_a, len_b, byte_a, byte_b = diff
            if name == "match.rcg":
                ctx_a = locate_offset_in_rcg(pa, offset)
                ctx_b = locate_offset_in_rcg(pb, offset)
            else:
                ctx_a = locate_offset_in_trace(pa, offset)
                ctx_b = locate_offset_in_trace(pb, offset)
            mismatches.append(
                ByteMismatch(
                    filename=name,
                    first_diff_offset=offset,
                    len_expected=len_a,
                    len_actual=len_b,
                    byte_expected=byte_a,
                    byte_actual=byte_b,
                    context_expected=ctx_a,
                    context_actual=ctx_b,
                )
            )

    commit_diag_cmp = _compare_commit_diags(
        diagnostics_a / "commit_diag.jsonl",
        diagnostics_b / "commit_diag.jsonl",
    )
    commit_diag_ok = True if commit_diag_cmp is None else bool(commit_diag_cmp["equal"])

    earliest = min(mismatches, key=lambda m: m.causal_sort_key()) if mismatches else None
    return {
        "pair": f"{label_a} == {label_b}",
        "equal": len(mismatches) == 0 and commit_diag_ok,
        "files_checked": len(MANDATORY_ARTIFACTS),
        "mismatched_files_count": len(mismatches),
        "earliest_causal_mismatch": earliest.to_dict() if earliest else None,
        "mismatches": [m.to_dict() for m in sorted(mismatches, key=lambda x: x.causal_sort_key())],
        "commit_diag_comparison": commit_diag_cmp,
        "validation_a": val_a,
        "validation_b": val_b,
    }
