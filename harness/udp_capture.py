"""Per-agent transparent UDP boundary capture proxy (22 players + 2 online coaches).

Captures exact raw UDP datagrams at each agent's send/receive boundary without
modifying server or client binaries, locking and validating both endpoints and
preserving exact datagram boundaries and per-slot sequence accounting across
player port (6000) and online coach port (6002).
"""

from __future__ import annotations

import heapq
import json
import re
import selectors
import socket
import struct
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, BinaryIO, Callable, Iterator

CAPTURE_MAGIC = b"LGUDP01\x00"
FRAME_FMT = "!QBBHHqI"
FRAME_SIZE = struct.calcsize(FRAME_FMT)  # 26 bytes

DIR_PLAYER_TO_SERVER = 0  # .cmd (agent -> server)
DIR_SERVER_TO_PLAYER = 1  # .obs (server -> agent)

_PLAYER_INIT_REPLY_RE = re.compile(rb"^\s*\(\s*init\s+([lrLR])\s+(\d+)\s+([^\s\)]+)\s*\)")
_COACH_INIT_REPLY_RE = re.compile(rb"^\s*\(\s*init\s+([lrLR])\s+ok\s*\)")
_COACH_INIT_CMD_RE = re.compile(rb"^\s*\(\s*init\s+([^\s\(\)]+)")


@dataclass(frozen=True)
class CapturedDatagram:
    seq: int
    slot_id: int
    direction: int
    src_port: int
    dst_port: int
    ts_ns: int
    payload: bytes


@dataclass(frozen=True)
class SlotSpec:
    label: str
    role: str  # "player" or "online_coach"
    target_server_port: int
    expected_team_name: str | None = None


def read_raw_udp_capture(path: Path) -> Iterator[CapturedDatagram]:
    """Stream CapturedDatagram records from a raw_udp.bin diagnostics file."""
    with path.open("rb") as f:
        magic = f.read(len(CAPTURE_MAGIC))
        if magic != CAPTURE_MAGIC:
            raise ValueError(f"Invalid raw UDP capture magic in {path}: {magic!r}")
        while True:
            hdr = f.read(FRAME_SIZE)
            if not hdr:
                break
            if len(hdr) != FRAME_SIZE:
                raise ValueError(f"Truncated UDP capture frame header in {path}")
            seq, slot_id, direction, src_port, dst_port, ts_ns, plen = struct.unpack(FRAME_FMT, hdr)
            payload = f.read(plen)
            if len(payload) != plen:
                raise ValueError(
                    f"Truncated UDP capture payload at seq={seq} in {path}: got {len(payload)}/{plen}"
                )
            yield CapturedDatagram(
                seq=seq,
                slot_id=slot_id,
                direction=direction,
                src_port=src_port,
                dst_port=dst_port,
                ts_ns=ts_ns,
                payload=payload,
            )


@dataclass
class AgentSlot:
    slot_id: int
    expected_label: str
    role: str  # "player" or "online_coach"
    target_server_port: int
    expected_team_name: str | None
    agent_sock: socket.socket
    server_sock: socket.socket
    agent_listen_port: int
    server_local_port: int
    agent_addr: tuple[str, int] | None = None
    server_addr: tuple[str, int] | None = None
    assigned_agent_id: str | None = None
    assigned_side: str | None = None
    assigned_unum: int | None = None
    init_play_mode: str | None = None
    coach_init_team: str | None = None
    registered_order: int | None = None
    registered_ts_ns: int | None = None
    p2s_packets: int = 0
    s2p_packets: int = 0
    p2s_bytes: int = 0
    s2p_bytes: int = 0
    saw_ok_synch_see: bool = False
    saw_ok_clang: bool = False
    saw_ok_eye: bool = False
    player_type_count: int = 0
    clang_ver_count: int = 0
    think_count: int = 0
    p2s_done_count: int = 0
    last_deliver_ns: int = 0
    violations: list[str] = field(default_factory=list)

    @property
    def player_listen_port(self) -> int:
        return self.agent_listen_port


class UdpBoundaryProxy:
    """Manages N isolated per-agent UDP capture proxies on 127.0.0.1."""

    def __init__(
        self,
        *,
        slot_specs: list[SlotSpec] | None = None,
        slot_labels: list[str] | None = None,
        server_host: str = "127.0.0.1",
        server_port: int = 6000,
        olcoach_port: int = 6002,
        capture_path: Path,
        delay_schedule: Callable[[AgentSlot, bytes], float] | None = None,
    ) -> None:
        self.server_host = server_host
        self.server_port = server_port
        self.olcoach_port = olcoach_port
        self.capture_path = capture_path
        self._delay_schedule = delay_schedule
        self._delayed_heap: list[tuple[int, int, AgentSlot, bytes, tuple[str, int]]] = []
        self._delay_seq = 0
        self._selector = selectors.DefaultSelector()
        self._slots: list[AgentSlot] = []
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None
        self._seq = 0
        self._reg_counter = 0
        self._fp: BinaryIO | None = None
        self.fatal_errors: list[str] = []

        if slot_specs is None:
            if slot_labels is None:
                raise ValueError("Either slot_specs or slot_labels must be provided")
            slot_specs = [
                SlotSpec(
                    label=lbl,
                    role="online_coach" if lbl.endswith("C") else "player",
                    target_server_port=olcoach_port if lbl.endswith("C") else server_port,
                )
                for lbl in slot_labels
            ]

        for idx, spec in enumerate(slot_specs):
            asock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            asock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
            asock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4 * 1024 * 1024)
            asock.bind(("127.0.0.1", 0))
            asock.setblocking(False)

            ssock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            ssock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
            ssock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4 * 1024 * 1024)
            ssock.bind(("127.0.0.1", 0))
            ssock.setblocking(False)

            slot = AgentSlot(
                slot_id=idx,
                expected_label=spec.label,
                role=spec.role,
                target_server_port=spec.target_server_port,
                expected_team_name=spec.expected_team_name,
                agent_sock=asock,
                server_sock=ssock,
                agent_listen_port=asock.getsockname()[1],
                server_local_port=ssock.getsockname()[1],
            )
            self._slots.append(slot)
            self._selector.register(asock, selectors.EVENT_READ, (slot, "agent"))
            self._selector.register(ssock, selectors.EVENT_READ, (slot, "server"))

    @property
    def slots(self) -> list[AgentSlot]:
        return self._slots

    def start(self) -> None:
        self.capture_path.parent.mkdir(parents=True, exist_ok=True)
        self._fp = self.capture_path.open("wb")
        self._fp.write(CAPTURE_MAGIC)
        self._fp.flush()
        self._thread = threading.Thread(target=self._run_loop, name="udp-boundary-proxy", daemon=True)
        self._thread.start()

    def _record_frame(
        self,
        slot_id: int,
        direction: int,
        src_port: int,
        dst_port: int,
        ts_ns: int,
        payload: bytes,
    ) -> None:
        assert self._fp is not None
        hdr = struct.pack(
            FRAME_FMT,
            self._seq,
            slot_id,
            direction,
            src_port,
            dst_port,
            ts_ns,
            len(payload),
        )
        self._fp.write(hdr)
        self._fp.write(payload)
        self._seq += 1

    def _handle_agent_packet(self, slot: AgentSlot, payload: bytes, addr: tuple[str, int]) -> None:
        ts_ns = time.monotonic_ns()
        if addr[0] != "127.0.0.1":
            slot.violations.append(f"Non-loopback agent endpoint {addr} on slot {slot.slot_id}")
            return
        if payload.startswith(b"(ok synch_see)"):
            slot.saw_ok_synch_see = True
        elif payload.startswith(b"(ok clang "):
            slot.saw_ok_clang = True
        elif payload.startswith(b"(ok eye on)"):
            slot.saw_ok_eye = True
        elif payload.startswith(b"(player_type "):
            slot.player_type_count += 1
        elif payload.startswith(b"(clang "):
            slot.clang_ver_count += 1
        elif payload.startswith(b"(think)"):
            slot.think_count += 1

        if slot.agent_addr is None:
            slot.agent_addr = addr
        elif slot.agent_addr != addr:
            slot.violations.append(
                f"Unexpected agent endpoint {addr} (locked to {slot.agent_addr}) on slot {slot.slot_id}"
            )
            return

        if slot.role == "online_coach" and slot.coach_init_team is None:
            m_cmd = _COACH_INIT_CMD_RE.match(payload)
            if m_cmd:
                team = m_cmd.group(1).decode("ascii", errors="replace")
                slot.coach_init_team = team
                if slot.expected_team_name is not None and team != slot.expected_team_name:
                    slot.violations.append(
                        f"Online coach slot {slot.expected_label} sent init for team {team!r}, "
                        f"expected {slot.expected_team_name!r}"
                    )

        target = slot.server_addr if slot.server_addr is not None else (self.server_host, slot.target_server_port)
        self._record_frame(
            slot.slot_id,
            DIR_PLAYER_TO_SERVER,
            addr[1],
            target[1],
            ts_ns,
            payload,
        )
        slot.p2s_packets += 1
        slot.p2s_bytes += len(payload)
        if b"(done)" in payload:
            slot.p2s_done_count += 1
        delay_sec = self._delay_schedule(slot, payload) if self._delay_schedule is not None else 0.0
        if delay_sec > 0.0:
            deliver_ns = max(ts_ns + int(delay_sec * 1e9), slot.last_deliver_ns)
            slot.last_deliver_ns = deliver_ns
            heapq.heappush(self._delayed_heap, (deliver_ns, self._delay_seq, slot, payload, target))
            self._delay_seq += 1
        elif self._delayed_heap and slot.last_deliver_ns > ts_ns:
            # Preserve per-slot FIFO order when an earlier datagram on this slot is still delayed
            deliver_ns = slot.last_deliver_ns
            heapq.heappush(self._delayed_heap, (deliver_ns, self._delay_seq, slot, payload, target))
            self._delay_seq += 1
        else:
            slot.server_sock.sendto(payload, target)

    def _handle_server_packet(self, slot: AgentSlot, payload: bytes, addr: tuple[str, int]) -> None:
        ts_ns = time.monotonic_ns()
        if addr[0] != self.server_host:
            slot.violations.append(f"Unexpected server host {addr} on slot {slot.slot_id}")
            return
        if slot.server_addr is None:
            slot.server_addr = addr
        elif slot.server_addr != addr:
            slot.violations.append(
                f"Unexpected server endpoint {addr} (locked to {slot.server_addr}) on slot {slot.slot_id}"
            )
            return

        if slot.assigned_agent_id is None:
            if slot.role == "player":
                m = _PLAYER_INIT_REPLY_RE.match(payload)
                if m:
                    slot.assigned_side = m.group(1).decode("ascii").upper()
                    slot.assigned_unum = int(m.group(2).decode("ascii"))
                    slot.init_play_mode = m.group(3).decode("ascii")
                    slot.assigned_agent_id = f"{slot.assigned_side}{slot.assigned_unum:02d}"
                    slot.registered_order = self._reg_counter
                    slot.registered_ts_ns = ts_ns
                    self._reg_counter += 1
            else:
                m_c = _COACH_INIT_REPLY_RE.match(payload)
                if m_c:
                    slot.assigned_side = m_c.group(1).decode("ascii").upper()
                    slot.assigned_unum = 0
                    slot.assigned_agent_id = f"{slot.assigned_side}C"
                    slot.registered_order = self._reg_counter
                    slot.registered_ts_ns = ts_ns
                    self._reg_counter += 1

        if payload.startswith(b"(ok synch_see)"):
            slot.saw_ok_synch_see = True
        elif payload.startswith(b"(ok clang "):
            slot.saw_ok_clang = True
        elif payload.startswith(b"(ok eye on)"):
            slot.saw_ok_eye = True
        elif payload.startswith(b"(player_type "):
            slot.player_type_count += 1
        elif payload.startswith(b"(clang "):
            slot.clang_ver_count += 1
        elif payload.startswith(b"(think)"):
            slot.think_count += 1

        if slot.agent_addr is None:
            slot.violations.append(f"Server packet arrived before agent endpoint locked on slot {slot.slot_id}")
            return

        self._record_frame(
            slot.slot_id,
            DIR_SERVER_TO_PLAYER,
            addr[1],
            slot.agent_addr[1],
            ts_ns,
            payload,
        )
        slot.s2p_packets += 1
        slot.s2p_bytes += len(payload)
        slot.agent_sock.sendto(payload, slot.agent_addr)

    def _flush_due_delayed(self, force_all: bool = False) -> None:
        if not self._delayed_heap:
            return
        now_ns = time.monotonic_ns()
        while self._delayed_heap and (force_all or self._delayed_heap[0][0] <= now_ns):
            _, _, slot, payload, target = heapq.heappop(self._delayed_heap)
            slot.server_sock.sendto(payload, target)

    def _drain_ready(self, timeout: float) -> bool:
        self._flush_due_delayed(force_all=False)
        if self._delayed_heap:
            rem = max(0.0, (self._delayed_heap[0][0] - time.monotonic_ns()) / 1e9)
            timeout = min(timeout, rem)
        events = self._selector.select(timeout=timeout)
        self._flush_due_delayed(force_all=False)
        if not events:
            return bool(self._delayed_heap)
        for key, _ in events:
            slot, origin = key.data
            sock: socket.socket = key.fileobj  # type: ignore[assignment]
            while True:
                try:
                    payload, addr = sock.recvfrom(65535)
                except BlockingIOError:
                    break
                if origin == "agent":
                    self._handle_agent_packet(slot, payload, addr)
                else:
                    self._handle_server_packet(slot, payload, addr)
        self._flush_due_delayed(force_all=False)
        return True

    def _run_loop(self) -> None:
        try:
            while not self._stop_event.is_set():
                self._drain_ready(0.02)
            self._flush_due_delayed(force_all=True)
            drain_deadline = time.monotonic() + 0.2
            while time.monotonic() < drain_deadline:
                if not self._drain_ready(0.02):
                    break
        except Exception as exc:  # pragma: no cover - surfaced via fatal_errors
            self.fatal_errors.append(f"{type(exc).__name__}: {exc}")
        finally:
            self._flush_due_delayed(force_all=True)
            if self._fp is not None:
                self._fp.flush()
                self._fp.close()

    def stop(self) -> dict[str, Any]:
        self._stop_event.set()
        if self._thread is not None:
            self._thread.join(timeout=5.0)
        for slot in self._slots:
            try:
                self._selector.unregister(slot.agent_sock)
            except Exception:
                pass
            try:
                self._selector.unregister(slot.server_sock)
            except Exception:
                pass
            slot.agent_sock.close()
            slot.server_sock.close()
        self._selector.close()
        return self.build_summary()

    def build_summary(self) -> dict[str, Any]:
        slots_info = []
        violations: list[str] = list(self.fatal_errors)
        for s in self._slots:
            slots_info.append(
                {
                    "slot_id": s.slot_id,
                    "expected_label": s.expected_label,
                    "role": s.role,
                    "target_server_port": s.target_server_port,
                    "assigned_agent_id": s.assigned_agent_id,
                    "assigned_player_id": s.assigned_agent_id,
                    "init_play_mode": s.init_play_mode,
                    "coach_init_team": s.coach_init_team,
                    "registered_order": s.registered_order,
                    "agent_listen_port": s.agent_listen_port,
                    "agent_addr": list(s.agent_addr) if s.agent_addr else None,
                    "server_addr": list(s.server_addr) if s.server_addr else None,
                    "p2s_packets": s.p2s_packets,
                    "s2p_packets": s.s2p_packets,
                    "p2s_bytes": s.p2s_bytes,
                    "s2p_bytes": s.s2p_bytes,
                    "violations": list(s.violations),
                }
            )
            violations.extend(s.violations)

        reg_order = [
            s["assigned_agent_id"]
            for s in sorted(
                (x for x in slots_info if x["registered_order"] is not None),
                key=lambda x: x["registered_order"],
            )
        ]
        online_coaches_reg = sum(
            1 for s in slots_info if s["role"] == "online_coach" and s["assigned_agent_id"] is not None
        )
        players_reg = sum(
            1 for s in slots_info if s["role"] == "player" and s["assigned_agent_id"] is not None
        )
        return {
            "total_datagrams": self._seq,
            "registered_count": len(reg_order),
            "players_registered_count": players_reg,
            "online_coaches_registered_count": online_coaches_reg,
            "registration_order": reg_order,
            "violations": violations,
            "slots": slots_info,
        }


def write_capture_summary(summary: dict[str, Any], path: Path) -> None:
    path.write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
