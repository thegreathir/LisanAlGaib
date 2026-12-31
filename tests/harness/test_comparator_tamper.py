"""Comparator tamper & negative-detection tests required by Phase 0 exit criteria (49 artifacts)."""

from __future__ import annotations

import copy
import json
import struct
import tempfile
import unittest
from pathlib import Path

from harness.comparator import ValidationError, compare_runs
from harness.manifest import EXPECTED_ROSTER, ManifestError, load_manifest, validate_manifest_structure
from harness.trace_v1 import (
    PRE_INIT_CYCLE,
    AgentRole,
    Direction,
    EventKind,
    HearSenderKind,
    ParamTag,
    Phase,
    Side,
    TraceWriter,
    pack_f64,
    pack_param_entries,
    pack_str,
    parse_agent_id,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
BASELINE_MANIFEST_PATH = REPO_ROOT / "scenarios" / "e1_u_baseline.json"
ARM64_MANIFEST_PATH = REPO_ROOT / "scenarios" / "e1_u_baseline_arm64.json"


def _build_synthetic_rcg(
    team_l: str,
    team_r: str,
    *,
    include_time_over: bool = True,
    fullstate_l: int = 0,
) -> bytes:
    lines = [
        "ULG6",
        (
            "(server_param (goal_width 14.02) (game_log_version 6) (game_log_compression 0) "
            f"(synch_mode 1) (fullstate_l {fullstate_l}) (fullstate_r 0) "
            "(coach 0) (coach_w_referee 0) (send_comms 0) (max_monitors 0) "
            "(nr_normal_halfs 2) (half_time 300) (nr_extra_halfs 0) (penalty_shoot_outs 0))"
        ),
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
    fullstate_l: int = 0,
    illegal_violations: int = 0,
    obs_cycle5_turn_val: float = 1.0,
) -> tuple[Path, Path]:
    art = root / "artifacts"
    diag = root / "diagnostics"
    art.mkdir(parents=True, exist_ok=True)
    diag.mkdir(parents=True, exist_ok=True)

    team_l = manifest["match"]["teams"]["L"]["name"]
    team_r = manifest["match"]["teams"]["R"]["name"]
    (art / "match.rcg").write_bytes(
        _build_synthetic_rcg(team_l, team_r, include_time_over=include_time_over, fullstate_l=fullstate_l)
    )

    for aid in EXPECTED_ROSTER:
        side, unum, role = parse_agent_id(aid)
        team_name = team_l if side is Side.L else team_r

        with TraceWriter(art / f"{aid}.obs", side, unum, Direction.OBS, role) as w:
            if role is AgentRole.PLAYER:
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.INIT,
                    message_ordinal=0,
                    event_kind=EventKind.OBS_INIT,
                    presence_bitmap=0,
                    fields_bytes=struct.pack("!BB", int(side), unum) + pack_str("before_kick_off"),
                )
            else:
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.INIT,
                    message_ordinal=0,
                    event_kind=EventKind.OBS_COACH_INIT,
                    presence_bitmap=0,
                    fields_bytes=struct.pack("!B", int(side)),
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
            w.write_record(
                cycle=5,
                stopped_count=0,
                phase=Phase.AUDIO,
                message_ordinal=0,
                event_kind=EventKind.OBS_HEAR,
                presence_bitmap=1 << 3,
                fields_bytes=struct.pack("!iB", 5, int(HearSenderKind.REFEREE)) + pack_str("play_on"),
            )
            w.write_record(
                cycle=10,
                stopped_count=0,
                phase=Phase.AUDIO,
                message_ordinal=0,
                event_kind=EventKind.OBS_HEAR,
                presence_bitmap=1 << 3,
                fields_bytes=struct.pack("!iB", 10, int(HearSenderKind.REFEREE)) + pack_str(f"val_{obs_cycle5_turn_val}"),
            )

        with TraceWriter(art / f"{aid}.cmd", side, unum, Direction.CMD, role) as w:
            w.write_record(
                cycle=PRE_INIT_CYCLE,
                stopped_count=0,
                phase=Phase.PRE_INIT,
                message_ordinal=0,
                event_kind=EventKind.CMD_INIT,
                presence_bitmap=1 if (role is AgentRole.PLAYER and unum == 1) else 0,
                fields_bytes=pack_str(team_name) + pack_f64(18.0),
            )
            if role is AgentRole.PLAYER:
                w.write_record(
                    cycle=5,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_TURN,
                    presence_bitmap=0,
                    fields_bytes=pack_f64(obs_cycle5_turn_val),
                )
            else:
                w.write_record(
                    cycle=5,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_COACH_SAY,
                    presence_bitmap=0,
                    fields_bytes=pack_str('(freeform "ok")'),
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
        "players_count": 22,
        "online_coaches_count": 2,
        "offline_trainers_count": 0,
        "monitors_count": 0,
        "illegal_protocol_violations_count": illegal_violations,
        "udp_endpoint_violations_count": 0,
    }
    (diag / "completion_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return art, diag


class TestComparatorTamper(unittest.TestCase):
    def setUp(self) -> None:
        self.manifest = load_manifest(BASELINE_MANIFEST_PATH)

    def test_both_arch_manifests_valid_and_extra_keys_rejected(self) -> None:
        m_arm64 = load_manifest(ARM64_MANIFEST_PATH)
        self.assertEqual(m_arm64["toolchain"]["target_arch"], "aarch64")
        self.assertEqual(self.manifest["toolchain"]["target_arch"], "x86_64")

        bad = copy.deepcopy(self.manifest)
        bad["unexpected_extra_key"] = 123
        with self.assertRaises(ManifestError):
            validate_manifest_structure(bad)

    def test_valid_identical_49_artifact_runs_pass(self) -> None:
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
            self.assertEqual(res["files_checked"], 49)
            self.assertIsNone(res["earliest_causal_mismatch"])

    def test_tamper_1_byte_match_rcg(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            rcg_b = art_b / "match.rcg"
            raw = bytearray(rcg_b.read_bytes())
            idx = raw.index(b"0.5")
            raw[idx + 2] = ord("6")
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

    def test_tamper_1_player_and_coach_observation_field(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            obs_b = art_b / "LC.obs"
            raw = bytearray(obs_b.read_bytes())
            idx = raw.index(b"play_on")
            raw[idx] = ord("P")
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
            self.assertEqual(em["filename"], "LC.obs")
            self.assertEqual(em["first_diff_offset"], idx)
            self.assertEqual(em["context_expected"]["agent"], "LC")
            self.assertEqual(em["context_expected"]["role"], "ONLINE_COACH")
            self.assertEqual(em["context_expected"]["cycle"], 5)
            self.assertEqual(em["context_expected"]["phase"], "AUDIO")
            self.assertEqual(em["context_expected"]["event_kind"], "OBS_HEAR")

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

    def test_tamper_deleted_coach_cmd_file_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

            (art_b / "RC.cmd").unlink()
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
            self.assertIn("RC.cmd", str(ctx.exception))

    def test_equal_empty_files_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest)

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

    def test_effective_server_param_fullstate_violation_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            art_a, diag_a = _write_synthetic_run(t / "a", self.manifest, fullstate_l=1)
            art_b, diag_b = _write_synthetic_run(t / "b", self.manifest, fullstate_l=1)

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
            self.assertIn("fullstate_l", str(ctx.exception))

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
            self.assertEqual(res["earliest_causal_mismatch"]["filename"], "L02.cmd")
            self.assertEqual(res["earliest_causal_mismatch"]["context_expected"]["cycle"], 5)

    def test_parity_cli_compare_dirs_and_seed_validation(self) -> None:
        import parity

        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            _write_synthetic_run(t / "a", self.manifest)
            _write_synthetic_run(t / "b", self.manifest)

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
