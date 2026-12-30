"""Comparator tamper & negative-detection tests required by Phase 0 exit criteria."""

from __future__ import annotations

import copy
import json
import struct
import tempfile
import unittest
from pathlib import Path

from harness.comparator import ValidationError, compare_runs
from harness.manifest import EXPECTED_ROSTER, load_manifest
from harness.trace_v1 import (
    PRE_INIT_CYCLE,
    Direction,
    EventKind,
    ParamTag,
    Phase,
    Side,
    TraceWriter,
    pack_f64,
    pack_param_entries,
    pack_str,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
BASELINE_MANIFEST_PATH = REPO_ROOT / "scenarios" / "e1_u_baseline.json"


def _build_synthetic_rcg(team_l: str, team_r: str, include_time_over: bool = True) -> bytes:
    lines = [
        "ULG6",
        "(server_param (goal_width 14.02) (game_log_version 6))",
        "(player_param (player_types 18) (random_seed -1))",
    ]
    for pt_id in range(18):
        lines.append(f"(player_type (id {pt_id}) (player_speed_max 1.05))")
    lines.append(f"(team 0 {team_l} {team_r} 0 0)")
    lines.append("(playmode 0 before_kick_off)")
    lines.append("(show 1 ((b) 0 0 0 0))")
    lines.append("(show 2 ((b) 0.5 0.1 0.2 0.0))")
    if include_time_over:
        lines.append("(playmode 6000 time_over)")
    return ("\n".join(lines) + "\n").encode("ascii")


def _write_synthetic_run(
    root: Path,
    manifest: dict,
    *,
    seed: int = 42,
    include_time_over: bool = True,
    silence_violations: int = 0,
    obs_cycle5_turn_val: float = 1.0,
) -> tuple[Path, Path]:
    art = root / "artifacts"
    diag = root / "diagnostics"
    art.mkdir(parents=True, exist_ok=True)
    diag.mkdir(parents=True, exist_ok=True)

    team_l = manifest["match"]["teams"]["L"]["name"]
    team_r = manifest["match"]["teams"]["R"]["name"]
    (art / "match.rcg").write_bytes(_build_synthetic_rcg(team_l, team_r, include_time_over=include_time_over))

    for pid in EXPECTED_ROSTER:
        side = Side.from_str(pid[0])
        unum = int(pid[1:])
        team_name = team_l if side is Side.L else team_r

        with TraceWriter(art / f"{pid}.obs", side, unum, Direction.OBS) as w:
            w.write_record(
                cycle=0,
                stopped_count=0,
                phase=Phase.INIT,
                message_ordinal=0,
                event_kind=EventKind.OBS_INIT,
                presence_bitmap=0,
                fields_bytes=struct.pack("!BB", int(side), unum) + pack_str("before_kick_off"),
            )
            w.write_record(
                cycle=0,
                stopped_count=0,
                phase=Phase.PARAM_SETUP,
                message_ordinal=0,
                event_kind=EventKind.OBS_SERVER_PARAM,
                presence_bitmap=0,
                fields_bytes=pack_param_entries([("goal_width", ParamTag.F64, 14.02)]),
            )
            w.write_record(
                cycle=0,
                stopped_count=0,
                phase=Phase.PARAM_SETUP,
                message_ordinal=1,
                event_kind=EventKind.OBS_PLAYER_PARAM,
                presence_bitmap=0,
                fields_bytes=pack_param_entries([("player_types", ParamTag.INT64, 18)]),
            )
            for pt_id in range(18):
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.PARAM_SETUP,
                    message_ordinal=2 + pt_id,
                    event_kind=EventKind.OBS_PLAYER_TYPE,
                    presence_bitmap=0,
                    fields_bytes=pack_param_entries([("id", ParamTag.INT64, pt_id)]),
                )
            # Cycle 5 and Cycle 10 referee hear observations
            w.write_record(
                cycle=5,
                stopped_count=0,
                phase=Phase.AUDIO,
                message_ordinal=0,
                event_kind=EventKind.OBS_HEAR_REFEREE,
                presence_bitmap=0,
                fields_bytes=struct.pack("!i", 5) + pack_str("play_on"),
            )
            w.write_record(
                cycle=10,
                stopped_count=0,
                phase=Phase.AUDIO,
                message_ordinal=0,
                event_kind=EventKind.OBS_HEAR_REFEREE,
                presence_bitmap=0,
                fields_bytes=struct.pack("!i", 10) + pack_str(f"val_{obs_cycle5_turn_val}"),
            )

        with TraceWriter(art / f"{pid}.cmd", side, unum, Direction.CMD) as w:
            w.write_record(
                cycle=PRE_INIT_CYCLE,
                stopped_count=0,
                phase=Phase.PRE_INIT,
                message_ordinal=0,
                event_kind=EventKind.CMD_INIT,
                presence_bitmap=1 if unum == 1 else 0,
                fields_bytes=pack_str(team_name) + pack_f64(18.0),
            )
            w.write_record(
                cycle=5,
                stopped_count=0,
                phase=Phase.DECISION_CMD,
                message_ordinal=0,
                event_kind=EventKind.CMD_TURN,
                presence_bitmap=0,
                fields_bytes=pack_f64(obs_cycle5_turn_val),
            )
            w.write_record(
                cycle=5,
                stopped_count=0,
                phase=Phase.DECISION_CMD,
                message_ordinal=1,
                event_kind=EventKind.CMD_DONE,
                presence_bitmap=0,
                fields_bytes=b"",
            )

    (diag / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    report = {
        "exit_code": 0,
        "all_processes_ok": True,
        "effective_simulator_seed": seed,
        "effective_hetero_seed": seed,
        "roster": list(EXPECTED_ROSTER),
        "coaches_count": 0,
        "trainers_count": 0,
        "monitors_count": 0,
        "silence_violations_count": silence_violations,
        "udp_endpoint_violations_count": 0,
    }
    (diag / "completion_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return art, diag


class TestComparatorTamper(unittest.TestCase):
    def setUp(self) -> None:
        self.manifest = load_manifest(BASELINE_MANIFEST_PATH)

    def test_valid_identical_45_artifact_runs_pass(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)
            res = compare_runs(
                label_a="A",
                artifacts_a=art_a,
                diagnostics_a=diag_a,
                label_b="B",
                artifacts_b=art_b,
                diagnostics_b=diag_b,
                expected_manifest=self.manifest,
                expected_seed=42,
            )
            self.assertTrue(res["equal"])
            self.assertEqual(res["files_checked"], 45)
            self.assertIsNone(res["earliest_causal_mismatch"])

    def test_tamper_1_byte_match_rcg(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            rcg_b = art_b / "match.rcg"
            raw = bytearray(rcg_b.read_bytes())
            idx = raw.index(b"0.5")
            raw[idx + 2] = ord("6")  # 1-byte flip: 0.5 -> 0.6
            rcg_b.write_bytes(bytes(raw))

            res = compare_runs(
                label_a="A",
                artifacts_a=art_a,
                diagnostics_a=diag_a,
                label_b="B",
                artifacts_b=art_b,
                diagnostics_b=diag_b,
                expected_manifest=self.manifest,
            )
            self.assertFalse(res["equal"])
            self.assertEqual(res["earliest_causal_mismatch"]["filename"], "match.rcg")
            self.assertEqual(res["earliest_causal_mismatch"]["first_diff_offset"], idx + 2)

    def test_tamper_1_observation_field(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            obs_b = art_b / "L05.obs"
            raw = bytearray(obs_b.read_bytes())
            idx = raw.index(b"play_on")
            raw[idx] = ord("P")  # alter 1 observation character
            obs_b.write_bytes(bytes(raw))

            res = compare_runs(
                label_a="A",
                artifacts_a=art_a,
                diagnostics_a=diag_a,
                label_b="B",
                artifacts_b=art_b,
                diagnostics_b=diag_b,
                expected_manifest=self.manifest,
            )
            self.assertFalse(res["equal"])
            em = res["earliest_causal_mismatch"]
            self.assertEqual(em["filename"], "L05.obs")
            self.assertEqual(em["first_diff_offset"], idx)
            self.assertEqual(em["context_expected"]["player"], "L05")
            self.assertEqual(em["context_expected"]["cycle"], 5)
            self.assertEqual(em["context_expected"]["phase"], "AUDIO")
            self.assertEqual(em["context_expected"]["event_kind"], "OBS_HEAR_REFEREE")

    def test_tamper_truncated_stream_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            obs_b = art_b / "R11.obs"
            obs_b.write_bytes(obs_b.read_bytes()[:-3])

            with self.assertRaises(ValidationError) as ctx:
                compare_runs(
                    label_a="A",
                    artifacts_a=art_a,
                    diagnostics_a=diag_a,
                    label_b="B",
                    artifacts_b=art_b,
                    diagnostics_b=diag_b,
                    expected_manifest=self.manifest,
                )
            self.assertIn("R11.obs", str(ctx.exception))

    def test_tamper_deleted_cmd_file_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            (art_b / "R03.cmd").unlink()
            with self.assertRaises(ValidationError) as ctx:
                compare_runs(
                    label_a="A",
                    artifacts_a=art_a,
                    diagnostics_a=diag_a,
                    label_b="B",
                    artifacts_b=art_b,
                    diagnostics_b=diag_b,
                    expected_manifest=self.manifest,
                )
            self.assertIn("R03.cmd", str(ctx.exception))

    def test_equal_empty_files_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            # Zero out the exact same file on BOTH sides — must NEVER pass!
            (art_a / "L01.obs").write_bytes(b"")
            (art_b / "L01.obs").write_bytes(b"")
            with self.assertRaises(ValidationError) as ctx:
                compare_runs(
                    label_a="A",
                    artifacts_a=art_a,
                    diagnostics_a=diag_a,
                    label_b="B",
                    artifacts_b=art_b,
                    diagnostics_b=diag_b,
                    expected_manifest=self.manifest,
                )
            self.assertIn("Empty (0-byte)", str(ctx.exception))

    def test_tamper_mutated_manifest_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            mutated = copy.deepcopy(self.manifest)
            mutated["match"]["half_time"] = 299
            (diag_b / "manifest.json").write_text(json.dumps(mutated), encoding="utf-8")

            with self.assertRaises(ValidationError) as ctx:
                compare_runs(
                    label_a="A",
                    artifacts_a=art_a,
                    diagnostics_a=diag_a,
                    label_b="B",
                    artifacts_b=art_b,
                    diagnostics_b=diag_b,
                    expected_manifest=self.manifest,
                )
            self.assertIn("manifest SHA-256 mismatch", str(ctx.exception))

    def test_incomplete_match_without_time_over_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest, include_time_over=False)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest, include_time_over=False)

            with self.assertRaises(ValidationError) as ctx:
                compare_runs(
                    label_a="A",
                    artifacts_a=art_a,
                    diagnostics_a=diag_a,
                    label_b="B",
                    artifacts_b=art_b,
                    diagnostics_b=diag_b,
                    expected_manifest=self.manifest,
                )
            self.assertIn("time_over", str(ctx.exception))

    def test_earliest_causal_mismatch_picks_earlier_cycle(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest, obs_cycle5_turn_val=1.0)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest, obs_cycle5_turn_val=1.0)

            # Mutate R07.obs at cycle 10 AND L02.cmd at cycle 5
            obs_r07 = art_b / "R07.obs"
            raw_obs = bytearray(obs_r07.read_bytes())
            i_obs = raw_obs.index(b"val_1.0")
            raw_obs[i_obs] = ord("X")
            obs_r07.write_bytes(bytes(raw_obs))

            cmd_l02 = art_b / "L02.cmd"
            raw_cmd = bytearray(cmd_l02.read_bytes())
            old_f = struct.pack("!d", 1.0)
            new_f = struct.pack("!d", 2.0)
            i_cmd = raw_cmd.index(old_f)
            raw_cmd[i_cmd : i_cmd + 8] = new_f
            cmd_l02.write_bytes(bytes(raw_cmd))

            res = compare_runs(
                label_a="A",
                artifacts_a=art_a,
                diagnostics_a=diag_a,
                label_b="B",
                artifacts_b=art_b,
                diagnostics_b=diag_b,
                expected_manifest=self.manifest,
            )
            self.assertFalse(res["equal"])
            self.assertEqual(res["mismatched_files_count"], 2)
            # Cycle 5 L02.cmd MUST precede cycle 10 R07.obs
            self.assertEqual(res["earliest_causal_mismatch"]["filename"], "L02.cmd")
            self.assertEqual(res["earliest_causal_mismatch"]["context_expected"]["cycle"], 5)

    def test_parity_cli_compare_dirs_and_seed_validation(self) -> None:
        import parity

        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            _write_synthetic_run(t / "a", self.manifest)
            _write_synthetic_run(t / "b", self.manifest)

            # Identical dirs -> exit 0
            rc_ok = parity.main(
                [
                    "--compare-dirs",
                    str(t / "a"),
                    str(t / "b"),
                    "--manifest",
                    str(BASELINE_MANIFEST_PATH),
                    "--seed",
                    "42",
                ]
            )
            self.assertEqual(rc_ok, 0)

            # Invalid negative seed -> exit 2
            rc_bad_seed = parity.main(
                [
                    "--compare-dirs",
                    str(t / "a"),
                    str(t / "b"),
                    "--manifest",
                    str(BASELINE_MANIFEST_PATH),
                    "--seed",
                    "-1",
                ]
            )
            self.assertEqual(rc_bad_seed, 2)

            # 1-byte flip in match.rcg -> exit 1
            rcg_b = t / "b" / "artifacts" / "match.rcg"
            raw = bytearray(rcg_b.read_bytes())
            idx = raw.index(b"0.5")
            raw[idx + 2] = ord("9")
            rcg_b.write_bytes(bytes(raw))

            rc_diff = parity.main(
                [
                    "--compare-dirs",
                    str(t / "a"),
                    str(t / "b"),
                    "--manifest",
                    str(BASELINE_MANIFEST_PATH),
                    "--seed",
                    "42",
                ]
            )
            self.assertEqual(rc_diff, 1)


if __name__ == "__main__":
    unittest.main()
