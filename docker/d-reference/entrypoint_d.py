#!/usr/bin/env python3
"""In-container Deterministic Distributed Reference (D) runner (Profile E1 Phase 1).

Executes one deterministic 11v11 + 2 online coaches competition match using
D-reference patched rcssserver + unmodified HELIOS Base sample_player / sample_coach:
  - Strict validated seed [0, 2147483647] with zero wall-clock fallback
  - Zero-sleep scripted 24-agent roster admission & setup completion confirmation
  - OS-level out-of-band isolation (24 dedicated UIDs 10002..10025, 0700 workdirs,
    root-only /tmp, /var/tmp, /dev/shm, /run/lisan)
  - Full 24-agent UDP capture, outgoing-vs-intake datagram accounting, Trace v1 decode,
    ULG6 + rcgvalidator validation, and commit permutation / RNG checkpoint archiving
"""

from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Callable

from harness.manifest import (
    EXPECTED_COACH_ROSTER,
    EXPECTED_PLAYER_ROSTER,
    EXPECTED_ROSTER,
    load_manifest,
    verify_effective_player_params,
    verify_effective_server_params,
    verify_formations_dir,
    verify_runtime_environment,
)
from harness.protocol_decoder import decode_capture_to_trace_v1
from harness.rcg_validator import validate_ulg6_file
from harness.udp_capture import (
    DIR_PLAYER_TO_SERVER,
    DIR_SERVER_TO_PLAYER,
    AgentSlot,
    SlotSpec,
    UdpBoundaryProxy,
    read_raw_udp_capture,
    write_capture_summary,
)

BIN_ROOT = Path("/opt/lisan/d")
RCSSSERVER_BIN = BIN_ROOT / "rcssserver" / "rcssserver"
SAMPLE_PLAYER_BIN = BIN_ROOT / "helios-base" / "sample_player"
SAMPLE_COACH_BIN = BIN_ROOT / "helios-base" / "sample_coach"
RCGVALIDATOR_BIN = BIN_ROOT / "librcsc" / "rcgvalidator"
FORMATIONS_ROOT = BIN_ROOT / "helios-base"
BUILD_META_PATH = BIN_ROOT / "build-metadata.json"

APP_ROOT = Path("/opt/lisan/app")
BASE_AGENT_UID = 10002  # 24 dedicated UIDs: 10002..10025
MAX_SEED = 2_147_483_647

_SIM_SEED_RE = re.compile(r"Simulator Random Seed:\s+(-?\d+)")
_HETERO_SEED_RE = re.compile(r"Hetero Player Seed:\s+(-?\d+)")


def _chown_tree(path: Path, uid: int, gid: int) -> None:
    if uid < 0 or gid < 0:
        return
    for root, dirs, files in os.walk(path):
        os.chown(root, uid, gid)
        for d in dirs:
            os.chown(os.path.join(root, d), uid, gid)
        for f in files:
            os.chown(os.path.join(root, f), uid, gid)


def _terminate_procs(procs: list[subprocess.Popen[bytes]]) -> None:
    for p in procs:
        if p.poll() is None:
            try:
                p.terminate()
            except OSError:
                pass
    deadline = time.monotonic() + 3.0
    for p in procs:
        if p.poll() is None:
            rem = max(0.0, deadline - time.monotonic())
            try:
                p.wait(timeout=rem)
            except subprocess.TimeoutExpired:
                try:
                    p.kill()
                except OSError:
                    pass


def _lock_shared_directories() -> None:
    """Block all non-root agent UIDs from reading/writing shared paths during a match."""
    for p in (Path("/run/lisan"), Path("/tmp"), Path("/var/tmp"), Path("/dev/shm")):
        if p.exists():
            try:
                os.chmod(p, 0o700)
            except OSError:
                pass


def _probe_oob_isolation(private_root: Path) -> dict[str, bool]:
    """Verify an unprivileged agent UID is blocked by the kernel from OOB channels."""
    probe_code = (
        "import os, sys\n"
        "results = {}\n"
        "for name, path in [('tmp_write', '/tmp/.oob_test'), ('shm_write', '/dev/shm/.oob_test'), "
        "('vartmp_write', '/var/tmp/.oob_test'), ('run_write', '/run/lisan/.oob_test')]:\n"
        "    try:\n"
        "        with open(path, 'w') as f: f.write('x')\n"
        "        results[name] = False\n"
        "    except PermissionError:\n"
        "        results[name] = True\n"
        f"try:\n    os.listdir({str(private_root)!r})\n    results['private_read'] = False\n"
        "except PermissionError:\n    results['private_read'] = True\n"
        "import json; print(json.dumps(results))\n"
    )
    res = subprocess.run(
        [sys.executable, "-c", probe_code],
        capture_output=True,
        text=True,
        user=BASE_AGENT_UID,
        group=BASE_AGENT_UID,
        check=False,
    )
    if res.returncode != 0:
        raise RuntimeError(f"OOB isolation probe failed: {res.stderr.strip()}")
    results: dict[str, bool] = json.loads(res.stdout.strip())
    if not all(results.values()):
        raise RuntimeError(f"OOB isolation breach detected: {results}")
    return results


def _build_delay_schedule(profile: str) -> Callable[[AgentSlot, bytes], float] | None:
    """Build opt-in adversarial UDP delay schedule for stress invariance tests."""
    if not profile:
        return None
    if profile == "flip_order":
        def _flip(slot: AgentSlot, _payload: bytes) -> float:
            if slot.think_count < 1:
                return 0.0
            is_left = slot.expected_label.startswith("L")
            odd_round = (slot.p2s_done_count % 2) == 1
            if (odd_round and is_left) or ((not odd_round) and (not is_left)):
                return 0.008  # 8ms flip across teams every round
            return 0.0
        return _flip
    if profile == "delayed_clients":
        def _delayed(slot: AgentSlot, _payload: bytes) -> float:
            if slot.think_count < 1 or (slot.p2s_done_count % 5) != 0:
                return 0.0
            if slot.expected_label == "L03":
                return 0.025
            if slot.expected_label == "R09":
                return 0.040
            if slot.expected_label == "LC":
                return 0.030
            return 0.0
        return _delayed
    raise ValueError(f"Unknown LISAN_STRESS_DELAY_PROFILE: {profile!r}")


def _verify_outgoing_vs_intake_accounting(
    capture_path: Path,
    capture_summary: dict[str, Any],
    commit_diag_path: Path,
) -> dict[str, Any]:
    """Verify every captured agent->server round datagram equals server intake accounting."""
    if not commit_diag_path.is_file():
        raise RuntimeError(f"Missing server commit diagnostics file: {commit_diag_path}")

    intake_totals: dict[str, int] = {aid: 0 for aid in EXPECTED_ROSTER}
    rounds = 0
    total_polls = 0
    with commit_diag_path.open("r", encoding="utf-8") as f:
        for line in f:
            s = line.strip()
            if not s:
                continue
            rec = json.loads(s)
            rounds += 1
            total_polls += int(rec.get("polls", 0))
            dgrams = rec["dgrams"]
            for aid in EXPECTED_ROSTER:
                intake_totals[aid] += int(dgrams[aid])

    slot_to_aid = {s["slot_id"]: s["assigned_agent_id"] for s in capture_summary["slots"]}
    saw_first_think: dict[str, bool] = {aid: False for aid in EXPECTED_ROSTER}
    captured_round_totals: dict[str, int] = {aid: 0 for aid in EXPECTED_ROSTER}
    captured_startup_totals: dict[str, int] = {aid: 0 for aid in EXPECTED_ROSTER}
    captured_bye_totals: dict[str, int] = {aid: 0 for aid in EXPECTED_ROSTER}

    for dg in read_raw_udp_capture(capture_path):
        aid = slot_to_aid.get(dg.slot_id)
        if aid is None:
            continue
        if dg.direction == DIR_SERVER_TO_PLAYER:
            if dg.payload.startswith(b"(think)"):
                saw_first_think[aid] = True
        elif dg.direction == DIR_PLAYER_TO_SERVER:
            trimmed = dg.payload.rstrip(b"\x00 \t\r\n")
            if not saw_first_think[aid]:
                captured_startup_totals[aid] += 1
            elif trimmed == b"(bye)":
                captured_bye_totals[aid] += 1
            else:
                captured_round_totals[aid] += 1

    mismatches: list[str] = []
    for aid in EXPECTED_ROSTER:
        if captured_round_totals[aid] != intake_totals[aid]:
            mismatches.append(
                f"{aid}: captured_round_dgrams={captured_round_totals[aid]} != "
                f"server_intake_dgrams={intake_totals[aid]}"
            )
        if captured_bye_totals[aid] != 1:
            mismatches.append(f"{aid}: expected exactly 1 shutdown (bye) datagram, got {captured_bye_totals[aid]}")

    if mismatches:
        raise RuntimeError("Outgoing-vs-intake datagram accounting failed: " + "; ".join(mismatches[:8]))

    return {
        "verified": True,
        "rounds": rounds,
        "total_polls": total_polls,
        "total_round_dgrams": sum(intake_totals.values()),
    }


def main() -> int:
    manifest_path = Path(os.environ.get("MANIFEST_PATH", "/run/lisan/manifest.ro.json"))
    output_dir = Path(os.environ.get("OUTPUT_DIR", "/run/lisan/artifacts"))
    diagnostics_dir = Path(os.environ.get("DIAGNOSTICS_DIR", "/run/lisan/diagnostics"))
    raw_seed = os.environ.get("SEED", "")
    host_uid = int(os.environ.get("HOST_UID", "-1"))
    host_gid = int(os.environ.get("HOST_GID", "-1"))
    watchdog_sec = int(os.environ.get("MATCH_WATCHDOG_SEC", "480"))

    extra_polls = int(os.environ.get("LISAN_EXTRA_POLLS", "0"))
    stress_delay_profile = os.environ.get("LISAN_STRESS_DELAY_PROFILE", "").strip()
    cpu_stress_workers = int(os.environ.get("LISAN_CPU_STRESS_WORKERS", "0"))
    skip_agent = os.environ.get("LISAN_SKIP_AGENT", "").strip()
    server_extra_arg = os.environ.get("LISAN_SERVER_EXTRA_ARG", "").strip()
    server_watchdog_override = os.environ.get("LISAN_WATCHDOG_MS", "").strip()
    run_oob_probe = os.environ.get("LISAN_OOB_PROBE", "1") == "1"

    _lock_shared_directories()

    private_root = Path("/tmp/lisan_private")
    if private_root.exists():
        shutil.rmtree(private_root)
    private_root.mkdir(mode=0o700, parents=True)
    server_home = private_root / "server_home"
    server_home.mkdir(mode=0o700)
    rcg_dir = private_root / "rcg"
    rcg_dir.mkdir(mode=0o700)
    capture_path = private_root / "raw_udp.bin"
    commit_diag_path = private_root / "commit_diag.jsonl"
    server_stdout_stage = private_root / "rcssserver_stdout.log"
    server_stderr_stage = private_root / "rcssserver_stderr.log"

    agents_work_root = Path("/opt/lisan_agent_work")
    if agents_work_root.exists():
        shutil.rmtree(agents_work_root)
    agents_work_root.mkdir(mode=0o711, parents=True)
    os.chmod(agents_work_root, 0o711)

    output_dir.mkdir(parents=True, exist_ok=True)
    diagnostics_dir.mkdir(parents=True, exist_ok=True)

    manifest = load_manifest(manifest_path)
    build_meta = json.loads(BUILD_META_PATH.read_text(encoding="utf-8"))
    env_check = verify_runtime_environment(manifest, build_metadata=build_meta, repo_root=APP_ROOT)
    formations_dir = verify_formations_dir(manifest, FORMATIONS_ROOT)

    server_overlay = APP_ROOT / manifest["match"]["server_overlay"]["path"]
    player_overlay = APP_ROOT / manifest["match"]["player_overlay"]["path"]
    coach_overlay = APP_ROOT / manifest["match"]["coach_overlay"]["path"]
    team_l = manifest["match"]["teams"]["L"]["name"]
    team_r = manifest["match"]["teams"]["R"]["name"]

    server_proc: subprocess.Popen[bytes] | None = None
    agent_procs: list[tuple[str, subprocess.Popen[bytes]]] = []
    stress_procs: list[subprocess.Popen[bytes]] = []
    proxy: UdpBoundaryProxy | None = None

    start_mono = time.monotonic()
    exit_code = 1
    error_message: str | None = None
    supplied_seed: int | None = None
    effective_sim_seed: int | None = None
    effective_hetero_seed: int | None = None
    capture_summary: dict[str, Any] = {}
    decode_report: dict[str, Any] = {}
    rcg_info: dict[str, Any] = {}
    accounting_info: dict[str, Any] = {}
    oob_probe_result: dict[str, bool] | None = None
    rcgvalidator_rc: int | None = None
    server_param_errors: list[str] = []
    player_param_errors: list[str] = []

    try:
        try:
            supplied_seed = int(raw_seed, 10)
        except ValueError as exc:
            raise ValueError(f"Invalid SEED value: {raw_seed!r}") from exc
        if not (0 <= supplied_seed <= MAX_SEED):
            raise ValueError(f"SEED {supplied_seed} out of valid range [0, {MAX_SEED}]")

        if run_oob_probe:
            oob_probe_result = _probe_oob_isolation(private_root)

        # 1. Start D-reference rcssserver with validated seed and diagnostic commit log
        server_cmd = [
            "stdbuf",
            "-oL",
            "-eL",
            str(RCSSSERVER_BIN),
            f"include={server_overlay}",
            f"server::game_log_dir={rcg_dir}/",
            "server::port=6000",
            "server::olcoach_port=6002",
            f"server::random_seed={supplied_seed}",
            f"server::deterministic_diag_log={commit_diag_path}",
            f"server::deterministic_extra_polls={extra_polls}",
        ]
        if server_watchdog_override:
            server_cmd.append(f"server::deterministic_watchdog_ms={int(server_watchdog_override)}")
        if server_extra_arg:
            server_cmd.append(server_extra_arg)

        server_env = {
            "PATH": "/usr/bin:/bin",
            "HOME": str(server_home),
            "LC_ALL": "C",
            "LANG": "C",
            "TZ": "UTC",
        }
        srv_out = server_stdout_stage.open("wb")
        srv_err = server_stderr_stage.open("wb")
        server_proc = subprocess.Popen(
            server_cmd,
            cwd=str(rcg_dir),
            env=server_env,
            stdout=srv_out,
            stderr=srv_err,
        )

        # Wait for server banner, verified seeds, and deterministic Phase 0 readiness line
        wait_deadline = time.monotonic() + 15.0
        server_ready = False
        while time.monotonic() < wait_deadline:
            if server_proc.poll() is not None:
                err_txt = server_stderr_stage.read_text(encoding="utf-8", errors="replace").strip()
                raise RuntimeError(
                    f"rcssserver exited prematurely with code {server_proc.returncode}: {err_txt}"
                )
            txt = server_stdout_stage.read_text(encoding="utf-8", errors="replace")
            m_sim = _SIM_SEED_RE.search(txt)
            m_het = _HETERO_SEED_RE.search(txt)
            if m_sim:
                effective_sim_seed = int(m_sim.group(1))
            if m_het:
                effective_hetero_seed = int(m_het.group(1))
            if (
                effective_sim_seed is not None
                and effective_hetero_seed is not None
                and "Waiting for players to connect" in txt
            ):
                server_ready = True
                break
            time.sleep(0.02)

        if not server_ready:
            raise RuntimeError(
                f"rcssserver did not report readiness/seeds in time "
                f"(sim_seed={effective_sim_seed}, hetero_seed={effective_hetero_seed})"
            )
        if effective_sim_seed != supplied_seed or effective_hetero_seed != supplied_seed:
            raise RuntimeError(
                f"Seed mismatch: supplied={supplied_seed}, "
                f"effective_sim={effective_sim_seed}, effective_hetero={effective_hetero_seed}"
            )

        # Optional CPU contention stress workers
        for _ in range(max(0, cpu_stress_workers)):
            sp = subprocess.Popen(
                [sys.executable, "-c", "x=0\nwhile True:\n x=(x*1664525+1013904223)&0xffffffff\n"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            stress_procs.append(sp)

        # 2. Start 24-slot UDP boundary capture proxy
        slot_specs: list[SlotSpec] = []
        for lbl in EXPECTED_PLAYER_ROSTER:
            tname = team_l if lbl.startswith("L") else team_r
            slot_specs.append(SlotSpec(label=lbl, role="player", target_server_port=6000, expected_team_name=tname))
        for lbl in EXPECTED_COACH_ROSTER:
            tname = team_l if lbl == "LC" else team_r
            slot_specs.append(
                SlotSpec(label=lbl, role="online_coach", target_server_port=6002, expected_team_name=tname)
            )

        delay_schedule = _build_delay_schedule(stress_delay_profile)
        proxy = UdpBoundaryProxy(
            slot_specs=slot_specs,
            server_host="127.0.0.1",
            server_port=6000,
            olcoach_port=6002,
            capture_path=capture_path,
            delay_schedule=delay_schedule,
        )
        proxy.start()

        def _make_agent_env(slot_idx: int) -> tuple[int, Path, dict[str, str]]:
            uid = BASE_AGENT_UID + slot_idx
            work = agents_work_root / f"agent{slot_idx:02d}"
            work.mkdir(mode=0o700, parents=True)
            os.chown(work, uid, uid)
            os.chmod(work, 0o700)
            env = {
                "PATH": "/usr/bin:/bin",
                "HOME": str(work),
                "TMPDIR": str(work),
                "LC_ALL": "C",
                "LANG": "C",
                "TZ": "UTC",
            }
            return uid, work, env

        def _admit_player(side_char: str, team_name: str, unum: int, slot_idx: int) -> None:
            label = f"{side_char}{unum:02d}"
            if skip_agent == label:
                return
            slot = proxy.slots[slot_idx]
            uid, work, agent_env = _make_agent_env(slot_idx)
            cmd = [
                str(SAMPLE_PLAYER_BIN),
                "--player-config",
                str(player_overlay),
                "--config_dir",
                str(formations_dir),
                "-h",
                "127.0.0.1",
                "-p",
                str(slot.agent_listen_port),
                "-t",
                team_name,
                "--use_fullstate",
                "false",
                "--debug_fullstate",
                "false",
            ]
            if unum == 1:
                cmd.append("-g")
            p = subprocess.Popen(
                cmd,
                cwd=str(work),
                env=agent_env,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                user=uid,
                group=uid,
            )
            agent_procs.append((label, p))
            # Zero-sleep handshake confirmation: wait until init + 18 player_types + ok synch_see + ok clang
            deadline = time.monotonic() + 10.0
            while time.monotonic() < deadline:
                if server_proc.poll() is not None:
                    raise RuntimeError(f"rcssserver exited during player {label} admission (rc={server_proc.returncode})")
                if p.poll() is not None:
                    raise RuntimeError(f"Player {label} exited prematurely during admission (rc={p.returncode})")
                if (
                    slot.assigned_agent_id == label
                    and slot.saw_ok_synch_see
                    and slot.saw_ok_clang
                    and slot.player_type_count >= 18
                ):
                    return
                time.sleep(0.005)
            raise TimeoutError(
                f"Player {label} did not complete init+setup handshake "
                f"(assigned={slot.assigned_agent_id}, synch_see={slot.saw_ok_synch_see}, "
                f"clang={slot.saw_ok_clang}, ptypes={slot.player_type_count})"
            )

        def _admit_coach(side_char: str, team_name: str, coach_slot_idx: int) -> None:
            label = f"{side_char}C"
            if skip_agent == label:
                return
            slot = proxy.slots[coach_slot_idx]
            uid, work, agent_env = _make_agent_env(coach_slot_idx)
            cmd = [
                str(SAMPLE_COACH_BIN),
                "--coach-config",
                str(coach_overlay),
                "-h",
                "127.0.0.1",
                "-p",
                str(slot.agent_listen_port),
                "-t",
                team_name,
            ]
            cp = subprocess.Popen(
                cmd,
                cwd=str(work),
                env=agent_env,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                user=uid,
                group=uid,
            )
            agent_procs.append((label, cp))
            deadline = time.monotonic() + 10.0
            while time.monotonic() < deadline:
                if server_proc.poll() is not None:
                    raise RuntimeError(f"rcssserver exited during coach {label} admission (rc={server_proc.returncode})")
                if cp.poll() is not None:
                    raise RuntimeError(f"Coach {label} exited prematurely during admission (rc={cp.returncode})")
                if (
                    slot.assigned_agent_id == label
                    and slot.saw_ok_eye
                    and slot.player_type_count >= 18
                    and slot.clang_ver_count >= 11
                ):
                    return
                time.sleep(0.005)
            raise TimeoutError(
                f"Online coach {label} did not complete init+eye handshake "
                f"(assigned={slot.assigned_agent_id}, eye={slot.saw_ok_eye}, "
                f"ptypes={slot.player_type_count}, clangs={slot.clang_ver_count})"
            )

        # 3. Scripted 24-agent admission: all 22 players complete setup BEFORE either online coach connects
        # (so sendPlayerClangVer() is always emitted identically for all 11 players on coach init).
        if stress_delay_profile == "flip_order":
            # Adversarial admission order: L01 claims LEFT, R01 claims RIGHT, then interleave R/L, RC before LC
            _admit_player("L", team_l, 1, 0)
            _admit_player("R", team_r, 1, 11)
            for unum in range(2, 12):
                _admit_player("R", team_r, unum, 11 + (unum - 1))
                _admit_player("L", team_l, unum, unum - 1)
            _admit_coach("R", team_r, 23)
            _admit_coach("L", team_l, 22)
        else:
            for unum in range(1, 12):
                _admit_player("L", team_l, unum, unum - 1)
            for unum in range(1, 12):
                _admit_player("R", team_r, unum, 11 + (unum - 1))
            _admit_coach("L", team_l, 22)
            _admit_coach("R", team_r, 23)

        # 4. Wait for match completion within host watchdog budget
        match_deadline = start_mono + watchdog_sec
        while server_proc.poll() is None:
            if time.monotonic() > match_deadline:
                raise TimeoutError(f"Deterministic D match exceeded host watchdog timeout ({watchdog_sec}s)")
            time.sleep(0.05)

        srv_rc = server_proc.returncode
        srv_out.close()
        srv_err.close()

        # Wait for all agents to exit cleanly
        pl_deadline = time.monotonic() + 20.0
        for _, p in agent_procs:
            if p.poll() is None:
                rem = max(0.0, pl_deadline - time.monotonic())
                try:
                    p.wait(timeout=rem)
                except subprocess.TimeoutExpired:
                    p.terminate()
                    try:
                        p.wait(timeout=2.0)
                    except subprocess.TimeoutExpired:
                        p.kill()

        capture_summary = proxy.stop()
        proxy = None

        agent_rcs = {label: p.returncode for label, p in agent_procs}
        failed_agents = {lbl: rc for lbl, rc in agent_rcs.items() if rc != 0}
        if srv_rc != 0:
            err_txt = server_stderr_stage.read_text(encoding="utf-8", errors="replace").strip()
            raise RuntimeError(f"rcssserver exited with non-zero code {srv_rc}: {err_txt}")
        if len(agent_rcs) != 24:
            raise RuntimeError(f"Expected 24 launched agents, got {len(agent_rcs)}")
        if failed_agents:
            raise RuntimeError(f"Agents exited with non-zero codes: {failed_agents}")
        if capture_summary["violations"]:
            raise RuntimeError(f"UDP endpoint violations detected: {capture_summary['violations'][:5]}")

        # 5. Verify outgoing-vs-intake datagram accounting
        accounting_info = _verify_outgoing_vs_intake_accounting(
            capture_path=capture_path,
            capture_summary=capture_summary,
            commit_diag_path=commit_diag_path,
        )

        # 6. Stage uncompressed ULG6 match.rcg & validate (Python validator + rcgvalidator binary)
        rcg_candidates = list(rcg_dir.glob("*.rcg"))
        if len(rcg_candidates) != 1:
            raise RuntimeError(f"Expected exactly 1 .rcg file in {rcg_dir}, found {[p.name for p in rcg_candidates]}")
        dst_rcg = output_dir / "match.rcg"
        shutil.copyfile(rcg_candidates[0], dst_rcg)
        rcg_info = validate_ulg6_file(
            dst_rcg,
            expected_team_l=team_l,
            expected_team_r=team_r,
            require_time_over=True,
        )

        server_param_errors = verify_effective_server_params(manifest, rcg_info.get("server_params", {}))
        if server_param_errors:
            raise RuntimeError("Effective server_param verification failed: " + "; ".join(server_param_errors))
        player_param_errors = verify_effective_player_params(manifest, rcg_info.get("player_params", {}))
        if player_param_errors:
            raise RuntimeError("Effective player_param verification failed: " + "; ".join(player_param_errors))

        rcgv = subprocess.run(
            [str(RCGVALIDATOR_BIN), str(dst_rcg)],
            capture_output=True,
            text=True,
            check=False,
        )
        rcgvalidator_rc = rcgv.returncode
        if rcgvalidator_rc != 0:
            raise RuntimeError(f"rcgvalidator failed (rc={rcgvalidator_rc}): {(rcgv.stdout + rcgv.stderr).strip()}")

        # 7. Decode raw UDP capture into the 48 mandatory Trace v1 files
        decode_report = decode_capture_to_trace_v1(
            capture_path=capture_path,
            capture_summary=capture_summary,
            output_dir=output_dir,
        )
        bad_proto = {
            aid: st["protocol_version"]
            for aid, st in decode_report["per_agent"].items()
            if st["protocol_version"] != 18.0
        }
        if bad_proto:
            raise RuntimeError(f"Agents failed protocol 18 negotiation: {bad_proto}")

        exit_code = 0

    except (Exception,) as exc:
        error_message = f"{type(exc).__name__}: {exc}"
        print(f"ERROR in entrypoint_d: {error_message}", file=sys.stderr)
        exit_code = 1
    finally:
        _terminate_procs(stress_procs)
        if proxy is not None:
            try:
                capture_summary = proxy.stop()
            except Exception:
                pass
        _terminate_procs([p for _, p in agent_procs] + ([server_proc] if server_proc else []))

        shutil.copyfile(manifest_path, diagnostics_dir / "manifest.json")
        shutil.copyfile(BUILD_META_PATH, diagnostics_dir / "build_metadata.json")
        if server_stdout_stage.is_file():
            shutil.copyfile(server_stdout_stage, diagnostics_dir / "rcssserver_stdout.log")
        if server_stderr_stage.is_file():
            shutil.copyfile(server_stderr_stage, diagnostics_dir / "rcssserver_stderr.log")
        if commit_diag_path.is_file():
            shutil.copyfile(commit_diag_path, diagnostics_dir / "commit_diag.jsonl")
        if capture_summary:
            write_capture_summary(capture_summary, diagnostics_dir / "udp_capture_summary.json")
        if capture_path.is_file():
            shutil.copyfile(capture_path, diagnostics_dir / "raw_udp.bin")
        if decode_report:
            (diagnostics_dir / "decode_report.json").write_text(
                json.dumps(decode_report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
            )

        elapsed_sec = round(time.monotonic() - start_mono, 3)
        agent_rcs = {label: p.returncode for label, p in agent_procs}
        srv_params = rcg_info.get("server_params", {})
        pl_params = rcg_info.get("player_params", {})
        offline_trainer_enabled = bool(srv_params.get("coach", False)) or bool(srv_params.get("coach_w_referee", False))
        monitors_allowed = int(srv_params.get("max_monitors", -1)) if "max_monitors" in srv_params else 0
        online_coaches_count = int(capture_summary.get("online_coaches_registered_count", 0))
        rcg_summary = {k: v for k, v in rcg_info.items() if k not in ("server_params", "player_params")}

        completion_report = {
            "exit_code": exit_code,
            "error": error_message,
            "all_processes_ok": (
                server_proc is not None
                and server_proc.returncode == 0
                and len(agent_rcs) == 24
                and all(rc == 0 for rc in agent_rcs.values())
            ),
            "server_exit_code": server_proc.returncode if server_proc else None,
            "agent_exit_codes": agent_rcs,
            "supplied_seed": supplied_seed,
            "effective_simulator_seed": effective_sim_seed,
            "effective_hetero_seed": effective_hetero_seed,
            "roster": capture_summary.get("registration_order", []),
            "registration_order": capture_summary.get("registration_order", []),
            "players_count": int(capture_summary.get("players_registered_count", 0)),
            "online_coaches_count": online_coaches_count,
            "offline_trainers_count": 1 if offline_trainer_enabled else 0,
            "monitors_count": max(0, monitors_allowed),
            "udp_endpoint_violations_count": len(capture_summary.get("violations", [])),
            "illegal_protocol_violations_count": decode_report.get("illegal_protocol_violations_count", -1),
            "illegal_protocol_violations_sample": decode_report.get("illegal_protocol_violations_sample", []),
            "communication_summary": decode_report.get("communication_summary", {}),
            "datagram_accounting": accounting_info,
            "oob_isolation_probe": oob_probe_result,
            "stress_config": {
                "extra_polls": extra_polls,
                "delay_profile": stress_delay_profile,
                "cpu_stress_workers": cpu_stress_workers,
            },
            "effective_server_params_verified": len(server_param_errors) == 0 and bool(srv_params),
            "effective_server_param_errors": server_param_errors,
            "effective_player_params_verified": len(player_param_errors) == 0 and bool(pl_params),
            "effective_player_param_errors": player_param_errors,
            "formations_verified": True,
            "rcgvalidator_exit_code": rcgvalidator_rc,
            "rcg": rcg_summary,
            "runtime_env_verified": env_check,
            "elapsed_sec": elapsed_sec,
        }
        (diagnostics_dir / "completion_report.json").write_text(
            json.dumps(completion_report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )
        _chown_tree(output_dir, host_uid, host_gid)
        _chown_tree(diagnostics_dir, host_uid, host_gid)

    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
