"""Per-player transparent UDP boundary capture proxy.

Captures exact raw UDP datagrams at each player's send/receive boundary without
modifying server or client binaries, locking and validating both endpoints and
preserving exact datagram boundaries and per-slot sequence accounting.
"""

from __future__ import annotations

import json
import re
import selectors
import socket
import struct
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, BinaryIO, Iterator

CAPTURE_MAGIC = b"LGUDP01\x00"
FRAME_FMT = "!QBBHHqI"
FRAME_SIZE = struct.calcsize(FRAME_FMT)  # 26 bytes

DIR_PLAYER_TO_SERVER = 0  # .cmd
DIR_SERVER_TO_PLAYER = 1  # .obs

_INIT_REPLY_RE = re.compile(rb"^\s*\(\s*init\s+([lrLR])\s+(\d+)\s+([^\s\)]+)\s*\)")


@dataclass(frozen=True)
class CapturedDatagram:
    seq: int
    slot_id: int
    direction: int
    src_port: int
    dst_port: int
    ts_ns: int
    payload: bytes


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
class PlayerSlot:
    slot_id: int
    expected_label: str
    player_sock: socket.socket
    server_sock: socket.socket
    player_listen_port: int
    server_local_port: int
    player_addr: tuple[str, int] | None = None
    server_addr: tuple[str, int] | None = None
    assigned_side: str | None = None
    assigned_unum: int | None = None
    init_play_mode: str | None = None
    registered_order: int | None = None
    registered_ts_ns: int | None = None
    p2s_packets: int = 0
    s2p_packets: int = 0
    p2s_bytes: int = 0
    s2p_bytes: int = 0
    violations: list[str] = field(default_factory=list)


class UdpBoundaryProxy:
    """Manages N isolated per-player UDP capture proxies on 127.0.0.1."""

    def __init__(
        self,
        *,
        slot_labels: list[str],
        server_host: str = "127.0.0.1",
        server_port: int = 6000,
        capture_path: Path,
    ) -> None:
        self.server_host = server_host
        self.server_port = server_port
        self.capture_path = capture_path
        self._selector = selectors.DefaultSelector()
        self._slots: list[PlayerSlot] = []
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None
        self._seq = 0
        self._reg_counter = 0
        self._fp: BinaryIO | None = None
        self.fatal_errors: list[str] = []

        for idx, label in enumerate(slot_labels):
            psock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            psock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
            psock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4 * 1024 * 1024)
            psock.bind(("127.0.0.1", 0))
            psock.setblocking(False)

            ssock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            ssock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
            ssock.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 4 * 1024 * 1024)
            ssock.bind(("127.0.0.1", 0))
            ssock.setblocking(False)

            slot = PlayerSlot(
                slot_id=idx,
                expected_label=label,
                player_sock=psock,
                server_sock=ssock,
                player_listen_port=psock.getsockname()[1],
                server_local_port=ssock.getsockname()[1],
            )
            self._slots.append(slot)
            self._selector.register(psock, selectors.EVENT_READ, (slot, "player"))
            self._selector.register(ssock, selectors.EVENT_READ, (slot, "server"))

    @property
    def slots(self) -> list[PlayerSlot]:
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

    def _handle_player_packet(self, slot: PlayerSlot, payload: bytes, addr: tuple[str, int]) -> None:
        ts_ns = time.monotonic_ns()
        if addr[0] != "127.0.0.1":
            slot.violations.append(f"Non-loopback player endpoint {addr} on slot {slot.slot_id}")
            return
        if slot.player_addr is None:
            slot.player_addr = addr
        elif slot.player_addr != addr:
            slot.violations.append(
                f"Unexpected player endpoint {addr} (locked to {slot.player_addr}) on slot {slot.slot_id}"
            )
            return

        target = slot.server_addr if slot.server_addr is not None else (self.server_host, self.server_port)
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
        slot.server_sock.sendto(payload, target)

    def _handle_server_packet(self, slot: PlayerSlot, payload: bytes, addr: tuple[str, int]) -> None:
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

        if slot.assigned_side is None:
            m = _INIT_REPLY_RE.match(payload)
            if m:
                slot.assigned_side = m.group(1).decode("ascii").upper()
                slot.assigned_unum = int(m.group(2).decode("ascii"))
                slot.init_play_mode = m.group(3).decode("ascii")
                slot.registered_order = self._reg_counter
                slot.registered_ts_ns = ts_ns
                self._reg_counter += 1

        if slot.player_addr is None:
            slot.violations.append(f"Server packet arrived before player endpoint locked on slot {slot.slot_id}")
            return

        self._record_frame(
            slot.slot_id,
            DIR_SERVER_TO_PLAYER,
            addr[1],
            slot.player_addr[1],
            ts_ns,
            payload,
        )
        slot.s2p_packets += 1
        slot.s2p_bytes += len(payload)
        slot.player_sock.sendto(payload, slot.player_addr)

    def _drain_ready(self, timeout: float) -> bool:
        events = self._selector.select(timeout=timeout)
        if not events:
            return False
        for key, _ in events:
            slot, origin = key.data
            sock: socket.socket = key.fileobj  # type: ignore[assignment]
            while True:
                try:
                    payload, addr = sock.recvfrom(65535)
                except BlockingIOError:
                    break
                if origin == "player":
                    self._handle_player_packet(slot, payload, addr)
                else:
                    self._handle_server_packet(slot, payload, addr)
        return True

    def _run_loop(self) -> None:
        try:
            while not self._stop_event.is_set():
                self._drain_ready(0.02)
            # Final brief drain after stop requested so trailing packets flush
            drain_deadline = time.monotonic() + 0.2
            while time.monotonic() < drain_deadline:
                if not self._drain_ready(0.02):
                    break
        except Exception as exc:  # pragma: no cover - surfaced via fatal_errors
            self.fatal_errors.append(f"{type(exc).__name__}: {exc}")
        finally:
            if self._fp is not None:
                self._fp.flush()
                self._fp.close()

    def stop(self) -> dict[str, Any]:
        self._stop_event.set()
        if self._thread is not None:
            self._thread.join(timeout=5.0)
        for slot in self._slots:
            try:
                self._selector.unregister(slot.player_sock)
            except Exception:
                pass
            try:
                self._selector.unregister(slot.server_sock)
            except Exception:
                pass
            slot.player_sock.close()
            slot.server_sock.close()
        self._selector.close()
        return self.build_summary()

    def build_summary(self) -> dict[str, Any]:
        slots_info = []
        violations: list[str] = list(self.fatal_errors)
        for s in self._slots:
            assigned_id = (
                f"{s.assigned_side}{s.assigned_unum:02d}"
                if s.assigned_side is not None and s.assigned_unum is not None
                else None
            )
            slots_info.append(
                {
                    "slot_id": s.slot_id,
                    "expected_label": s.expected_label,
                    "assigned_player_id": assigned_id,
                    "init_play_mode": s.init_play_mode,
                    "registered_order": s.registered_order,
                    "player_listen_port": s.player_listen_port,
                    "player_addr": list(s.player_addr) if s.player_addr else None,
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
            s["assigned_player_id"]
            for s in sorted(
                (x for x in slots_info if x["registered_order"] is not None),
                key=lambda x: x["registered_order"],
            )
        ]
        return {
            "total_datagrams": self._seq,
            "registered_count": len(reg_order),
            "registration_order": reg_order,
            "violations": violations,
            "slots": slots_info,
        }


def write_capture_summary(summary: dict[str, Any], path: Path) -> None:
    path.write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
