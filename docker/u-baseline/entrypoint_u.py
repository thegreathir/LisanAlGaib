#!/usr/bin/env python3
"""In-container clean U (Phase 0) runner with isolated 24-agent UDP capture.

Executes one clean upstream 11v11 + 2 online coaches competition match
(rcssserver + 22 unmodified sample_player + 2 unmodified sample_coach processes),
runs every agent under its own dedicated Linux UID (10002..10025) with a private
0700 workdir and locks /tmp, /var/tmp, /dev/shm, and /run/lisan to root-only 0700
during the match so live agents physically cannot exchange files or read
diagnostics/seeds. Captures all raw UDP datagrams (ports 6000 and 6002), decodes
all 48 Trace v1 streams, validates match.rcg (+ rcgvalidator & effective
server_param), and writes outputs + diagnostics.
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
from typing import Any

from harness.manifest import (
    EXPECTED_COACH_ROSTER,
    EXPECTED_PLAYER_ROSTER,
    load_manifest,
    verify_effective_player_params,
    verify_effective_server_params,
    verify_formations_dir,
    verify_runtime_environment,
)
from harness.protocol_decoder import decode_capture_to_trace_v1
from harness.rcg_validator import validate_ulg6_file
from harness.udp_capture import SlotSpec, UdpBoundaryProxy, write_capture_summary

BIN_ROOT = Path("/opt/lisan/u")
RCSSSERVER_BIN = BIN_ROOT / "rcssserver" / "rcssserver"
SAMPLE_PLAYER_BIN = BIN_ROOT / "helios-base" / "sample_player"
SAMPLE_COACH_BIN = BIN_ROOT / "helios-base" / "sample_coach"
RCGVALIDATOR_BIN = BIN_ROOT / "librcsc" / "rcgvalidator"
FORMATIONS_ROOT = BIN_ROOT / "helios-base"
BUILD_META_PATH = BIN_ROOT / "build-metadata.json"

APP_ROOT = Path("/opt/lisan/app")
BASE_AGENT_UID = 10002  # 24 dedicated UIDs: 10002..10025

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


def main() -> int:
    manifest_path = Path(os.environ.get("MANIFEST_PATH", "/run/lisan/manifest.ro.json"))
    output_dir = Path(os.environ.get("OUTPUT_DIR", "/run/lisan/artifacts"))
    diagnostics_dir = Path(os.environ.get("DIAGNOSTICS_DIR", "/run/lisan/diagnostics"))
    supplied_seed = int(os.environ.get("SEED", "0"))
    host_uid = int(os.environ.get("HOST_UID", "-1"))
    host_gid = int(os.environ.get("HOST_GID", "-1"))
    watchdog_sec = int(os.environ.get("MATCH_WATCHDOG_SEC", "480"))

    # Lock /run/lisan, /tmp, /var/tmp, /dev/shm to root-only (0700) before launching any agents
    _lock_shared_directories()

    # Private root-only scratch directory (mode 0700) — completely unreachable by agent UIDs
    private_root = Path("/tmp/lisan_private")
    if private_root.exists():
        shutil.rmtree(private_root)
    private_root.mkdir(mode=0o700, parents=True)
    server_home = private_root / "server_home"
    server_home.mkdir(mode=0o700)
    rcg_dir = private_root / "rcg"
    rcg_dir.mkdir(mode=0o700)
    capture_path = private_root / "raw_udp.bin"
    server_stdout_stage = private_root / "rcssserver_stdout.log"
    server_stderr_stage = private_root / "rcssserver_stderr.log"

    # Dedicated per-agent workdir parent (0711 so each agent can traverse ONLY into its own 0700 dir)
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
    proxy: UdpBoundaryProxy | None = None

    start_mono = time.monotonic()
    exit_code = 1
    error_message: str | None = None
    effective_sim_seed: int | None = None
    effective_hetero_seed: int | None = None
    capture_summary: dict[str, Any] = {}
    decode_report: dict[str, Any] = {}
    rcg_info: dict[str, Any] = {}
    rcgvalidator_rc: int | None = None
    server_param_errors: list[str] = []
    player_param_errors: list[str] = []

    try:
        # 1. Start rcssserver (clean U) with line-buffered stdout/stderr staged in root-only dir
        server_cmd = [
            "stdbuf",
            "-oL",
            "-eL",
            str(RCSSSERVER_BIN),
            f"include={server_overlay}",
            f"server::game_log_dir={rcg_dir}/",
            "server::port=6000",
            "server::olcoach_port=6002",
        ]
        server_env = {
            "PATH": "/usr/bin:/bin",
            "HOME": str(server_home),
            "LC_ALL": "C",
            "LANG": "C",
            "TZ": "UTC",
        }
        if "RCSS_CONF_DIR" in server_env or any(server_home.iterdir()):
            raise RuntimeError("rcssserver HOME must be empty and RCSS_CONF_DIR unset to prevent stale config reads")
        srv_out = server_stdout_stage.open("wb")
        srv_err = server_stderr_stage.open("wb")
        server_proc = subprocess.Popen(
            server_cmd,
            cwd=str(rcg_dir),
            env=server_env,
            stdout=srv_out,
            stderr=srv_err,
        )

        # Wait for server banner, both effective seeds, and readiness line on stdout
        wait_deadline = time.monotonic() + 15.0
        server_ready = False
        while time.monotonic() < wait_deadline:
            if server_proc.poll() is not None:
                raise RuntimeError(f"rcssserver exited prematurely with code {server_proc.returncode}")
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
            time.sleep(0.05)

        if not server_ready:
            raise RuntimeError(
                f"rcssserver did not report readiness/seeds in time "
                f"(sim_seed={effective_sim_seed}, hetero_seed={effective_hetero_seed})"
            )

        # 2. Start 24-slot UDP boundary capture proxy (22 players -> 6000, 2 online coaches -> 6002)
        slot_specs: list[SlotSpec] = []
        for lbl in EXPECTED_PLAYER_ROSTER:
            tname = team_l if lbl.startswith("L") else team_r
            slot_specs.append(SlotSpec(label=lbl, role="player", target_server_port=6000, expected_team_name=tname))
        for lbl in EXPECTED_COACH_ROSTER:
            tname = team_l if lbl == "LC" else team_r
            slot_specs.append(
                SlotSpec(label=lbl, role="online_coach", target_server_port=6002, expected_team_name=tname)
            )

        proxy = UdpBoundaryProxy(
            slot_specs=slot_specs,
            server_host="127.0.0.1",
            server_port=6000,
            olcoach_port=6002,
            capture_path=capture_path,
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

        # 3. Launch 22 unmodified sample_player + 2 unmodified sample_coach under dedicated UIDs
        def launch_team(side_char: str, team_name: str, player_offset: int, coach_slot_idx: int) -> None:
            for unum in range(1, 12):
                slot_idx = player_offset + (unum - 1)
                slot = proxy.slots[slot_idx]
                label = f"{side_char}{unum:02d}"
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
                if unum == 1:
                    g_deadline = time.monotonic() + 5.0
                    while time.monotonic() < g_deadline and slot.assigned_agent_id is None:
                        time.sleep(0.02)
                else:
                    time.sleep(0.02)

            # Wait briefly for team's 11 players to register before attaching the online coach
            reg_deadline = time.monotonic() + 10.0
            while time.monotonic() < reg_deadline:
                if all(proxy.slots[player_offset + i].assigned_agent_id is not None for i in range(11)):
                    break
                time.sleep(0.02)

            coach_slot = proxy.slots[coach_slot_idx]
            coach_label = f"{side_char}C"
            c_uid, c_work, c_env = _make_agent_env(coach_slot_idx)
            coach_cmd = [
                str(SAMPLE_COACH_BIN),
                "--coach-config",
                str(coach_overlay),
                "-h",
                "127.0.0.1",
                "-p",
                str(coach_slot.agent_listen_port),
                "-t",
                team_name,
            ]
            cp = subprocess.Popen(
                coach_cmd,
                cwd=str(c_work),
                env=c_env,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                user=c_uid,
                group=c_uid,
            )
            agent_procs.append((coach_label, cp))
            c_deadline = time.monotonic() + 5.0
            while time.monotonic() < c_deadline and coach_slot.assigned_agent_id is None:
                time.sleep(0.02)

        launch_team("L", team_l, player_offset=0, coach_slot_idx=22)
        launch_team("R", team_r, player_offset=11, coach_slot_idx=23)

        # 4. Wait for clean match completion within watchdog budget
        match_deadline = start_mono + watchdog_sec
        while server_proc.poll() is None:
            if time.monotonic() > match_deadline:
                raise TimeoutError(f"Clean U match exceeded watchdog timeout ({watchdog_sec}s)")
            time.sleep(0.1)

        srv_rc = server_proc.returncode
        srv_out.close()
        srv_err.close()

        # Wait for all 24 agents to exit cleanly after server shutdown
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

        # Stop proxy and finalize raw UDP capture
        capture_summary = proxy.stop()
        proxy = None

        agent_rcs = {label: p.returncode for label, p in agent_procs}
        failed_agents = {lbl: rc for lbl, rc in agent_rcs.items() if rc != 0}
        if srv_rc != 0:
            raise RuntimeError(f"rcssserver exited with non-zero code {srv_rc}")
        if failed_agents:
            raise RuntimeError(f"Agents exited with non-zero codes: {failed_agents}")
        if capture_summary["violations"]:
            raise RuntimeError(f"UDP endpoint violations detected: {capture_summary['violations'][:5]}")

        # 5. Stage uncompressed ULG6 match.rcg & validate (Python validator + rcgvalidator binary)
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

        # Verify effective rcssserver server_param & player_param values match the immutable manifest
        server_param_errors = verify_effective_server_params(manifest, rcg_info.get("server_params", {}))
        if server_param_errors:
            raise RuntimeError("Effective server_param verification failed: " + "; ".join(server_param_errors))
        player_param_errors = verify_effective_player_params(manifest, rcg_info.get("player_params", {}))
        if player_param_errors:
            raise RuntimeError("Effective player_param verification failed: " + "; ".join(player_param_errors))

        # Run built librcsc rcgvalidator binary on match.rcg
        rcgv = subprocess.run(
            [str(RCGVALIDATOR_BIN), str(dst_rcg)],
            capture_output=True,
            text=True,
            check=False,
        )
        rcgvalidator_rc = rcgv.returncode
        if rcgvalidator_rc != 0:
            raise RuntimeError(f"rcgvalidator failed (rc={rcgvalidator_rc}): {(rcgv.stdout + rcgv.stderr).strip()}")

        # 6. Decode raw UDP capture into the 48 mandatory Trace v1 files (22 players + 2 online coaches)
        decode_report = decode_capture_to_trace_v1(
            capture_path=capture_path,
            capture_summary=capture_summary,
            output_dir=output_dir,
        )

        # Verify all 24 agents negotiated protocol 18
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
        print(f"ERROR in entrypoint_u: {error_message}", file=sys.stderr)
        exit_code = 1
    finally:
        if proxy is not None:
            try:
                capture_summary = proxy.stop()
            except Exception:
                pass
        _terminate_procs([p for _, p in agent_procs] + ([server_proc] if server_proc else []))

        # Copy staged logs/capture/metadata into diagnostics_dir ONLY AFTER all agent processes have terminated
        shutil.copyfile(manifest_path, diagnostics_dir / "manifest.json")
        shutil.copyfile(BUILD_META_PATH, diagnostics_dir / "build_metadata.json")
        if server_stdout_stage.is_file():
            shutil.copyfile(server_stdout_stage, diagnostics_dir / "rcssserver_stdout.log")
        if server_stderr_stage.is_file():
            shutil.copyfile(server_stderr_stage, diagnostics_dir / "rcssserver_stderr.log")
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

        # Derive verified counts from server_params & capture_summary (never hardcoded blindly)
        srv_params = rcg_info.get("server_params", {})
        pl_params = rcg_info.get("player_params", {})
        offline_trainer_enabled = bool(srv_params.get("coach", False)) or bool(srv_params.get("coach_w_referee", False))
        monitors_allowed = int(srv_params.get("max_monitors", -1)) if "max_monitors" in srv_params else 0
        online_coaches_count = int(capture_summary.get("online_coaches_registered_count", 0))

        # Exclude verbose server_params dict from completion_report.rcg summary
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
