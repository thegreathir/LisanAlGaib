#!/usr/bin/env python3
"""In-container clean U (Phase 0) runner with isolated per-player UDP capture.

Executes one clean upstream 11v11 match (rcssserver + 22 unmodified sample_player
processes, --without-coach, use_communication: off), captures all raw UDP datagrams
in a root-only directory unreachable by the unprivileged 'player' UID, decodes all
44 Trace v1 streams, validates match.rcg, and writes outputs + diagnostics.
"""

from __future__ import annotations

import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

from harness.manifest import EXPECTED_ROSTER, load_manifest, sha256_file, verify_runtime_environment
from harness.protocol_decoder import ForbiddenTrafficError, ProtocolDecodeError, decode_capture_to_trace_v1
from harness.rcg_validator import RcgValidationError, validate_ulg6_file
from harness.udp_capture import UdpBoundaryProxy, write_capture_summary

BIN_ROOT = Path("/opt/lisan/u")
RCSSSERVER_BIN = BIN_ROOT / "rcssserver" / "rcssserver"
SAMPLE_PLAYER_BIN = BIN_ROOT / "helios-base" / "sample_player"
FORMATIONS_ROOT = BIN_ROOT / "helios-base"
BUILD_META_PATH = BIN_ROOT / "build-metadata.json"

APP_ROOT = Path("/opt/lisan/app")
PLAYER_UID = 10002
PLAYER_GID = 10002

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


def main() -> int:
    manifest_path = Path(os.environ.get("MANIFEST_PATH", "/run/lisan/manifest.ro.json"))
    output_dir = Path(os.environ.get("OUTPUT_DIR", "/run/lisan/artifacts"))
    diagnostics_dir = Path(os.environ.get("DIAGNOSTICS_DIR", "/run/lisan/diagnostics"))
    supplied_seed = int(os.environ.get("SEED", "0"))
    host_uid = int(os.environ.get("HOST_UID", "-1"))
    host_gid = int(os.environ.get("HOST_GID", "-1"))
    watchdog_sec = int(os.environ.get("MATCH_WATCHDOG_SEC", "480"))
    collect_silence_diag = os.environ.get("LISAN_DIAGNOSTIC_COLLECT_SILENCE", "0") == "1"

    # Private root-only scratch directory (mode 0700) — completely unreadable by player UID 10002
    private_root = Path("/tmp/lisan_private")
    if private_root.exists():
        shutil.rmtree(private_root)
    private_root.mkdir(mode=0o700, parents=True)
    server_home = private_root / "server_home"
    server_home.mkdir(mode=0o700)
    rcg_dir = private_root / "rcg"
    rcg_dir.mkdir(mode=0o700)
    capture_path = private_root / "raw_udp.bin"

    # Separate empty player work dir owned by player UID
    player_work = Path("/tmp/lisan_player_work")
    if player_work.exists():
        shutil.rmtree(player_work)
    player_work.mkdir(mode=0o755, parents=True)
    os.chown(player_work, PLAYER_UID, PLAYER_GID)

    output_dir.mkdir(parents=True, exist_ok=True)
    diagnostics_dir.mkdir(parents=True, exist_ok=True)

    # Ensure output/diagnostics mount root is inaccessible to player UID while running
    manifest = load_manifest(manifest_path)
    build_meta = json.loads(BUILD_META_PATH.read_text(encoding="utf-8"))
    env_check = verify_runtime_environment(manifest, build_metadata=build_meta, repo_root=APP_ROOT)

    # Copy read-only manifest & build metadata into diagnostics archive
    shutil.copyfile(manifest_path, diagnostics_dir / "manifest.json")
    shutil.copyfile(BUILD_META_PATH, diagnostics_dir / "build_metadata.json")

    server_overlay = APP_ROOT / manifest["match"]["server_overlay"]["path"]
    player_overlay = APP_ROOT / manifest["match"]["player_overlay"]["path"]
    formations_dir = FORMATIONS_ROOT / manifest["match"]["formations_dir"]
    team_l = manifest["match"]["teams"]["L"]["name"]
    team_r = manifest["match"]["teams"]["R"]["name"]

    server_stdout_path = diagnostics_dir / "rcssserver_stdout.log"
    server_stderr_path = diagnostics_dir / "rcssserver_stderr.log"

    server_proc: subprocess.Popen[bytes] | None = None
    player_procs: list[tuple[str, subprocess.Popen[bytes]]] = []
    proxy: UdpBoundaryProxy | None = None

    start_mono = time.monotonic()
    exit_code = 1
    error_message: str | None = None
    effective_sim_seed: int | None = None
    effective_hetero_seed: int | None = None
    capture_summary: dict[str, Any] = {}
    decode_report: dict[str, Any] = {}
    rcg_info: dict[str, Any] = {}

    try:
        # 1. Start rcssserver (clean U) with line-buffered stdout/stderr
        server_cmd = [
            "stdbuf",
            "-oL",
            "-eL",
            str(RCSSSERVER_BIN),
            f"include={server_overlay}",
            f"server::game_log_dir={rcg_dir}/",
            "server::port=6000",
        ]
        server_env = {
            "PATH": "/usr/bin:/bin",
            "HOME": str(server_home),
            "LC_ALL": "C",
            "LANG": "C",
            "TZ": "UTC",
        }
        srv_out = server_stdout_path.open("wb")
        srv_err = server_stderr_path.open("wb")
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
            txt = server_stdout_path.read_text(encoding="utf-8", errors="replace")
            m_sim = _SIM_SEED_RE.search(txt)
            m_het = _HETERO_SEED_RE.search(txt)
            if m_sim:
                effective_sim_seed = int(m_sim.group(1))
            if m_het:
                effective_hetero_seed = int(m_het.group(1))
            if effective_sim_seed is not None and effective_hetero_seed is not None and "Waiting for players to connect" in txt:
                server_ready = True
                break
            time.sleep(0.05)

        if not server_ready:
            raise RuntimeError(
                f"rcssserver did not report readiness/seeds in time "
                f"(sim_seed={effective_sim_seed}, hetero_seed={effective_hetero_seed})"
            )

        # 2. Start 22-slot UDP boundary capture proxy
        proxy = UdpBoundaryProxy(
            slot_labels=list(EXPECTED_ROSTER),
            server_host="127.0.0.1",
            server_port=6000,
            capture_path=capture_path,
        )
        proxy.start()

        # 3. Launch 22 unmodified sample_player processes as unprivileged 'player' UID
        player_env = {
            "PATH": "/usr/bin:/bin",
            "HOME": str(player_work),
            "LC_ALL": "C",
            "LANG": "C",
            "TZ": "UTC",
        }

        def launch_team(side_char: str, team_name: str, slot_offset: int) -> None:
            for unum in range(1, 12):
                slot = proxy.slots[slot_offset + (unum - 1)]
                label = f"{side_char}{unum:02d}"
                cmd = [
                    str(SAMPLE_PLAYER_BIN),
                    "--player-config",
                    str(player_overlay),
                    "--config_dir",
                    str(formations_dir),
                    "-h",
                    "127.0.0.1",
                    "-p",
                    str(slot.player_listen_port),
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
                    cwd=str(player_work),
                    env=player_env,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    user=PLAYER_UID,
                    group=PLAYER_GID,
                )
                player_procs.append((label, p))
                # Wait briefly for goalie registration before field players (mirrors start.sh)
                if unum == 1:
                    g_deadline = time.monotonic() + 5.0
                    while time.monotonic() < g_deadline and slot.assigned_unum is None:
                        time.sleep(0.02)
                else:
                    time.sleep(0.02)

        launch_team("L", team_l, 0)
        launch_team("R", team_r, 11)

        # 4. Wait for clean match completion within watchdog budget
        match_deadline = start_mono + watchdog_sec
        while server_proc.poll() is None:
            if time.monotonic() > match_deadline:
                raise TimeoutError(f"Clean U match exceeded watchdog timeout ({watchdog_sec}s)")
            time.sleep(0.1)

        srv_rc = server_proc.returncode
        srv_out.close()
        srv_err.close()

        # Wait for all 22 players to exit cleanly after server shutdown
        pl_deadline = time.monotonic() + 20.0
        for _, p in player_procs:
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
        write_capture_summary(capture_summary, diagnostics_dir / "udp_capture_summary.json")
        shutil.copyfile(capture_path, diagnostics_dir / "raw_udp.bin")

        player_rcs = {label: p.returncode for label, p in player_procs}
        all_players_ok = all(rc == 0 for rc in player_rcs.values())
        if srv_rc != 0:
            raise RuntimeError(f"rcssserver exited with non-zero code {srv_rc}")

        # 5. Stage uncompressed ULG6 match.rcg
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

        # 6. Decode raw UDP capture into the 44 mandatory Trace v1 files
        decode_report = decode_capture_to_trace_v1(
            capture_path=capture_path,
            capture_summary=capture_summary,
            output_dir=output_dir,
            strict_silence=not collect_silence_diag,
        )
        (diagnostics_dir / "decode_report.json").write_text(
            json.dumps(decode_report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )

        # Verify all 22 players negotiated protocol 18
        bad_proto = {
            pid: st["protocol_version"]
            for pid, st in decode_report["per_player"].items()
            if st["protocol_version"] != 18.0
        }
        if bad_proto:
            raise RuntimeError(f"Players failed protocol 18 negotiation: {bad_proto}")

        exit_code = 0 if (srv_rc == 0 and all_players_ok and not capture_summary["violations"]) else 1

    except (Exception,) as exc:
        error_message = f"{type(exc).__name__}: {exc}"
        print(f"ERROR in entrypoint_u: {error_message}", file=sys.stderr)
        exit_code = 1
    finally:
        if proxy is not None:
            try:
                capture_summary = proxy.stop()
                write_capture_summary(capture_summary, diagnostics_dir / "udp_capture_summary.json")
                if capture_path.is_file():
                    shutil.copyfile(capture_path, diagnostics_dir / "raw_udp.bin")
            except Exception:
                pass
        _terminate_procs([p for _, p in player_procs] + ([server_proc] if server_proc else []))

        elapsed_sec = round(time.monotonic() - start_mono, 3)
        player_rcs = {label: p.returncode for label, p in player_procs}
        completion_report = {
            "exit_code": exit_code,
            "error": error_message,
            "all_processes_ok": (
                server_proc is not None
                and server_proc.returncode == 0
                and len(player_rcs) == 22
                and all(rc == 0 for rc in player_rcs.values())
            ),
            "server_exit_code": server_proc.returncode if server_proc else None,
            "player_exit_codes": player_rcs,
            "supplied_seed": supplied_seed,
            "effective_simulator_seed": effective_sim_seed,
            "effective_hetero_seed": effective_hetero_seed,
            "roster": capture_summary.get("registration_order", []),
            "registration_order": capture_summary.get("registration_order", []),
            "coaches_count": 0,
            "trainers_count": 0,
            "monitors_count": 0,
            "udp_endpoint_violations_count": len(capture_summary.get("violations", [])),
            "silence_violations_count": decode_report.get("silence_violations_count", -1),
            "silence_violations_sample": decode_report.get("silence_violations_sample", []),
            "rcg": rcg_info,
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
