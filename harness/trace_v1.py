"""Trace v1 binary stream writer, reader, validator, and offset mapper.

Implements docs/TRACE_V1_SCHEMA.md strictly in network byte order (big-endian)
with exact IEEE-754 binary64 bit patterns and zero host timestamps.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass
from enum import IntEnum
from pathlib import Path
from typing import Any, BinaryIO

MAGIC = b"LISANTR\x00"
SCHEMA_VERSION = 1
HEADER_FMT = "!8sHBBBBH"
HEADER_SIZE = struct.calcsize(HEADER_FMT)  # 16 bytes
LEN_FMT = "!I"
LEN_SIZE = struct.calcsize(LEN_FMT)  # 4 bytes
RECORD_META_FMT = "!QiIBHHQ"
RECORD_META_SIZE = struct.calcsize(RECORD_META_FMT)  # 29 bytes
PRE_INIT_CYCLE = -1
# time(i) + view(BB) + 6*f64 + 8*counts(I) + arm(IIddI) + focus(BBI) + tackle(II) + coll(B) + foul(IB) = 30 fields
SENSE_BODY_FMT = "!iBBddddddIIIIIIIIII" + "ddI" + "BBI" + "II" + "B" + "IB"


class TraceFormatError(ValueError):
    """Raised on malformed, truncated, or schema-violating Trace v1 streams."""


class Side(IntEnum):
    L = 0
    R = 1

    @classmethod
    def from_str(cls, s: str) -> Side:
        u = s.upper()
        if u == "L":
            return cls.L
        if u == "R":
            return cls.R
        raise TraceFormatError(f"Invalid side: {s!r}")

    def to_char(self) -> str:
        return "L" if self is Side.L else "R"


class Direction(IntEnum):
    OBS = 0
    CMD = 1

    def to_ext(self) -> str:
        return "obs" if self is Direction.OBS else "cmd"


class Phase(IntEnum):
    PRE_INIT = 0
    INIT = 1
    PARAM_SETUP = 2
    CONTROL = 3
    AUDIO = 4
    BODY = 5
    VISUAL = 6
    THINK = 7
    DECISION_CMD = 8
    DISCONNECT = 9


class EventKind(IntEnum):
    # Observations (direction == 0)
    OBS_INIT = 0x0101
    OBS_SERVER_PARAM = 0x0102
    OBS_PLAYER_PARAM = 0x0103
    OBS_PLAYER_TYPE = 0x0104
    OBS_SENSE_BODY = 0x0105
    OBS_SEE = 0x0106
    OBS_HEAR_REFEREE = 0x0107
    OBS_THINK = 0x0108
    OBS_OK = 0x0109
    OBS_CHANGE_PLAYER_TYPE = 0x010A
    OBS_SCORE = 0x010B
    OBS_WARNING = 0x010C

    # Commands (direction == 1)
    CMD_INIT = 0x0201
    CMD_SYNCH_SEE = 0x0202
    CMD_CLANG = 0x0203
    CMD_EAR = 0x0204
    CMD_COMPRESSION = 0x0205
    CMD_MOVE = 0x0206
    CMD_DASH = 0x0207
    CMD_TURN = 0x0208
    CMD_KICK = 0x0209
    CMD_TACKLE = 0x020A
    CMD_CATCH = 0x020B
    CMD_TURN_NECK = 0x020C
    CMD_CHANGE_VIEW = 0x020D
    CMD_CHANGE_FOCUS = 0x020E
    CMD_ATTENTIONTO = 0x020F
    CMD_DONE = 0x0210
    CMD_BYE = 0x0211


class ParamTag(IntEnum):
    INT64 = 0
    F64 = 1
    BOOL = 2
    STR = 3


class SeeObjClass(IntEnum):
    BALL = 0
    GOAL = 1
    FLAG = 2
    LINE = 3
    PLAYER = 4


OBS_KINDS = frozenset(k for k in EventKind if 0x0100 <= int(k) <= 0x01FF)
CMD_KINDS = frozenset(k for k in EventKind if 0x0200 <= int(k) <= 0x02FF)


@dataclass(frozen=True)
class TraceHeader:
    schema_version: int
    side: Side
    uniform: int
    direction: Direction
    reserved: int = 0
    header_flags: int = 0

    def pack(self) -> bytes:
        if not (1 <= self.uniform <= 11):
            raise TraceFormatError(f"Uniform out of range [1, 11]: {self.uniform}")
        if self.schema_version != SCHEMA_VERSION:
            raise TraceFormatError(f"Unsupported schema_version: {self.schema_version}")
        if self.reserved != 0 or self.header_flags != 0:
            raise TraceFormatError("Header reserved and header_flags must be 0 in Trace v1")
        return struct.pack(
            HEADER_FMT,
            MAGIC,
            self.schema_version,
            int(self.side),
            self.uniform,
            int(self.direction),
            self.reserved,
            self.header_flags,
        )

    @classmethod
    def unpack(cls, data: bytes) -> TraceHeader:
        if len(data) != HEADER_SIZE:
            raise TraceFormatError(f"Header truncated: got {len(data)} bytes, expected {HEADER_SIZE}")
        magic, ver, side_v, unum, dir_v, res, flags = struct.unpack(HEADER_FMT, data)
        if magic != MAGIC:
            raise TraceFormatError(f"Invalid Trace v1 magic: {magic!r}")
        if ver != SCHEMA_VERSION:
            raise TraceFormatError(f"Unsupported Trace schema version: {ver}")
        if side_v not in (0, 1):
            raise TraceFormatError(f"Invalid side byte in header: {side_v}")
        if not (1 <= unum <= 11):
            raise TraceFormatError(f"Invalid uniform in header: {unum}")
        if dir_v not in (0, 1):
            raise TraceFormatError(f"Invalid direction byte in header: {dir_v}")
        if res != 0 or flags != 0:
            raise TraceFormatError(f"Non-zero reserved/flags in Trace v1 header: res={res}, flags={flags}")
        return cls(
            schema_version=ver,
            side=Side(side_v),
            uniform=unum,
            direction=Direction(dir_v),
            reserved=res,
            header_flags=flags,
        )

    @property
    def player_id(self) -> str:
        return f"{self.side.to_char()}{self.uniform:02d}"


@dataclass(frozen=True)
class TraceRecord:
    stream_index: int
    cycle: int
    stopped_count: int
    phase: Phase
    message_ordinal: int
    event_kind: EventKind
    presence_bitmap: int
    fields_bytes: bytes

    def pack(self) -> bytes:
        meta = struct.pack(
            RECORD_META_FMT,
            self.stream_index,
            self.cycle,
            self.stopped_count,
            int(self.phase),
            self.message_ordinal,
            int(self.event_kind),
            self.presence_bitmap,
        )
        body = meta + self.fields_bytes
        return struct.pack(LEN_FMT, len(body)) + body


# --- Primitive encoders/decoders (big-endian) ---

def pack_str(s: str) -> bytes:
    raw = s.encode("utf-8")
    if len(raw) > 0xFFFF:
        raise TraceFormatError(f"String exceeds uint16 length limit: {len(raw)}")
    return struct.pack("!H", len(raw)) + raw


def unpack_str(buf: memoryview, pos: int) -> tuple[str, int]:
    if pos + 2 > len(buf):
        raise TraceFormatError("Truncated string length prefix")
    (n,) = struct.unpack_from("!H", buf, pos)
    pos += 2
    if pos + n > len(buf):
        raise TraceFormatError("Truncated string bytes")
    s = bytes(buf[pos : pos + n]).decode("utf-8")
    return s, pos + n


def pack_f64(val: float) -> bytes:
    return struct.pack("!d", val)


def unpack_f64(buf: memoryview, pos: int) -> tuple[float, int]:
    if pos + 8 > len(buf):
        raise TraceFormatError("Truncated f64 field")
    (v,) = struct.unpack_from("!d", buf, pos)
    return v, pos + 8


def pack_param_entries(entries: list[tuple[str, ParamTag, Any]]) -> bytes:
    if len(entries) > 0xFFFF:
        raise TraceFormatError(f"Param map exceeds uint16 count: {len(entries)}")
    parts = [struct.pack("!H", len(entries))]
    for key, tag, val in entries:
        parts.append(pack_str(key))
        parts.append(struct.pack("!B", int(tag)))
        if tag is ParamTag.INT64:
            parts.append(struct.pack("!q", int(val)))
        elif tag is ParamTag.F64:
            parts.append(pack_f64(float(val)))
        elif tag is ParamTag.BOOL:
            parts.append(struct.pack("!B", 1 if val else 0))
        elif tag is ParamTag.STR:
            parts.append(pack_str(str(val)))
        else:
            raise TraceFormatError(f"Unknown ParamTag: {tag}")
    return b"".join(parts)


def validate_record_payload(kind: EventKind, presence_bitmap: int, fields_bytes: bytes) -> None:
    """Strictly validate typed payload bytes for an EventKind, rejecting trailing bytes."""
    buf = memoryview(fields_bytes)
    pos = 0
    end = len(buf)

    def take(fmt: str) -> tuple[Any, ...]:
        nonlocal pos
        sz = struct.calcsize(fmt)
        if pos + sz > end:
            raise TraceFormatError(f"Truncated payload for {kind.name} at offset {pos} (need {sz})")
        vals = struct.unpack_from(fmt, buf, pos)
        pos += sz
        return vals

    def take_str() -> str:
        nonlocal pos
        s, pos = unpack_str(buf, pos)
        return s

    if kind is EventKind.OBS_INIT:
        side_v, unum = take("!BB")
        if side_v not in (0, 1) or not (1 <= unum <= 11):
            raise TraceFormatError(f"Invalid OBS_INIT side/unum: {side_v}/{unum}")
        take_str()
    elif kind in (EventKind.OBS_SERVER_PARAM, EventKind.OBS_PLAYER_PARAM, EventKind.OBS_PLAYER_TYPE):
        (count,) = take("!H")
        for _ in range(count):
            take_str()
            (tag_v,) = take("!B")
            if tag_v == int(ParamTag.INT64):
                take("!q")
            elif tag_v == int(ParamTag.F64):
                take("!d")
            elif tag_v == int(ParamTag.BOOL):
                (b,) = take("!B")
                if b not in (0, 1):
                    raise TraceFormatError(f"Invalid bool byte in param map: {b}")
            elif tag_v == int(ParamTag.STR):
                take_str()
            else:
                raise TraceFormatError(f"Invalid ParamTag byte: {tag_v}")
    elif kind is EventKind.OBS_SENSE_BODY:
        take(SENSE_BODY_FMT)
        if presence_bitmap & (1 << 0):
            take("!dd")
        if presence_bitmap & (1 << 1):
            take("!I")
        if presence_bitmap & ~0x3:
            raise TraceFormatError(f"Unknown OBS_SENSE_BODY presence bits: {presence_bitmap:#x}")
    elif kind is EventKind.OBS_SEE:
        take("!i")
        (obj_count,) = take("!H")
        for _ in range(obj_count):
            obj_cls, obj_flags, obj_mask = take("!BBH")
            if obj_cls not in (0, 1, 2, 3, 4):
                raise TraceFormatError(f"Unknown SeeObjClass: {obj_cls}")
            if obj_flags & ~0x0F:
                raise TraceFormatError(f"Unknown SeeObjFlags: {obj_flags:#x}")
            if obj_mask & ~0x7F:
                raise TraceFormatError(f"Unknown SeeObj presence bits: {obj_mask:#x}")
            if obj_mask & (1 << 0):
                take_str()
            if obj_mask & (1 << 1):
                take("!B")
            if obj_mask & (1 << 2):
                take("!d")
            if obj_mask & (1 << 3):
                take("!d")
            if obj_mask & (1 << 4):
                take("!dd")
            if obj_mask & (1 << 5):
                take("!dd")
            if obj_mask & (1 << 6):
                take("!d")
    elif kind is EventKind.OBS_HEAR_REFEREE:
        take("!i")
        take_str()
    elif kind is EventKind.OBS_THINK:
        pass
    elif kind is EventKind.OBS_OK:
        take_str()
        (argc,) = take("!H")
        for _ in range(argc):
            take_str()
    elif kind is EventKind.OBS_CHANGE_PLAYER_TYPE:
        take("!B")
        if presence_bitmap & 1:
            take("!i")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown OBS_CHANGE_PLAYER_TYPE bits: {presence_bitmap:#x}")
    elif kind is EventKind.OBS_SCORE:
        take("!iii")
    elif kind is EventKind.OBS_WARNING:
        take_str()
    elif kind is EventKind.CMD_INIT:
        take_str()
        take("!d")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown CMD_INIT bits: {presence_bitmap:#x}")
    elif kind in (EventKind.CMD_SYNCH_SEE, EventKind.CMD_DONE, EventKind.CMD_BYE):
        pass
    elif kind is EventKind.CMD_CLANG:
        take("!ii")
    elif kind is EventKind.CMD_EAR:
        (mode,) = take("!B")
        if mode != 0:
            raise TraceFormatError(f"Forbidden CMD_EAR mode={mode} (Profile E1 only permits off)")
        if presence_bitmap & 1:
            (team,) = take("!B")
            if team not in (0, 1):
                raise TraceFormatError(f"Invalid CMD_EAR team={team}")
        if presence_bitmap & 2:
            (k_v,) = take("!B")
            if k_v not in (0, 1):
                raise TraceFormatError(f"Invalid CMD_EAR kind={k_v}")
        if presence_bitmap & ~3:
            raise TraceFormatError(f"Unknown CMD_EAR bits: {presence_bitmap:#x}")
    elif kind is EventKind.CMD_COMPRESSION:
        take("!i")
    elif kind in (EventKind.CMD_MOVE, EventKind.CMD_KICK, EventKind.CMD_CHANGE_FOCUS):
        take("!dd")
    elif kind is EventKind.CMD_DASH:
        take("!d")
        if presence_bitmap & 1:
            take("!d")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown CMD_DASH bits: {presence_bitmap:#x}")
    elif kind in (EventKind.CMD_TURN, EventKind.CMD_CATCH, EventKind.CMD_TURN_NECK):
        take("!d")
    elif kind is EventKind.CMD_TACKLE:
        take("!d")
        if presence_bitmap & 1:
            (foul,) = take("!B")
            if foul not in (0, 1):
                raise TraceFormatError(f"Invalid CMD_TACKLE bool: {foul}")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown CMD_TACKLE bits: {presence_bitmap:#x}")
    elif kind is EventKind.CMD_CHANGE_VIEW:
        (w,) = take("!B")
        if w not in (0, 1, 2):
            raise TraceFormatError(f"Invalid CMD_CHANGE_VIEW width: {w}")
        if presence_bitmap & 1:
            (q,) = take("!B")
            if q not in (0, 1):
                raise TraceFormatError(f"Invalid CMD_CHANGE_VIEW quality: {q}")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown CMD_CHANGE_VIEW bits: {presence_bitmap:#x}")
    elif kind is EventKind.CMD_ATTENTIONTO:
        (mode,) = take("!B")
        if mode not in (0, 1, 2):
            raise TraceFormatError(f"Invalid CMD_ATTENTIONTO mode: {mode}")
        if presence_bitmap & 1:
            take("!B")
        if presence_bitmap & ~1:
            raise TraceFormatError(f"Unknown CMD_ATTENTIONTO bits: {presence_bitmap:#x}")
    else:
        raise TraceFormatError(f"Unhandled EventKind: {kind}")

    if pos != end:
        raise TraceFormatError(
            f"Trailing unparsed bytes in {kind.name} record payload: parsed {pos} of {end} bytes"
        )


class TraceWriter:
    """Streaming writer enforcing Trace v1 header, ordering, and schema invariants."""

    def __init__(self, path: Path, side: Side, uniform: int, direction: Direction) -> None:
        self.path = path
        self.header = TraceHeader(
            schema_version=SCHEMA_VERSION,
            side=side,
            uniform=uniform,
            direction=direction,
        )
        self._fp: BinaryIO = path.open("wb")
        self._fp.write(self.header.pack())
        self._next_index = 0

    @property
    def record_count(self) -> int:
        return self._next_index

    def write_record(
        self,
        *,
        cycle: int,
        stopped_count: int,
        phase: Phase,
        message_ordinal: int,
        event_kind: EventKind,
        presence_bitmap: int,
        fields_bytes: bytes,
    ) -> TraceRecord:
        if self.header.direction is Direction.OBS and event_kind not in OBS_KINDS:
            raise TraceFormatError(f"EventKind {event_kind.name} not allowed in OBS stream")
        if self.header.direction is Direction.CMD and event_kind not in CMD_KINDS:
            raise TraceFormatError(f"EventKind {event_kind.name} not allowed in CMD stream")
        validate_record_payload(event_kind, presence_bitmap, fields_bytes)
        rec = TraceRecord(
            stream_index=self._next_index,
            cycle=cycle,
            stopped_count=stopped_count,
            phase=phase,
            message_ordinal=message_ordinal,
            event_kind=event_kind,
            presence_bitmap=presence_bitmap,
            fields_bytes=fields_bytes,
        )
        self._fp.write(rec.pack())
        self._next_index += 1
        return rec

    def close(self) -> None:
        if not self._fp.closed:
            self._fp.close()

    def __enter__(self) -> TraceWriter:
        return self

    def __exit__(self, *exc: Any) -> None:
        self.close()


def read_trace_file(
    path: Path,
    *,
    expected_side: Side | None = None,
    expected_uniform: int | None = None,
    expected_direction: Direction | None = None,
) -> tuple[TraceHeader, list[TraceRecord], list[tuple[int, int]]]:
    """Read and strictly validate a Trace v1 file, returning (header, records, byte_spans)."""
    raw = path.read_bytes()
    if len(raw) == 0:
        raise TraceFormatError(f"Empty Trace v1 file: {path}")
    if len(raw) < HEADER_SIZE:
        raise TraceFormatError(f"Truncated Trace v1 header in {path}: {len(raw)} bytes")

    header = TraceHeader.unpack(raw[:HEADER_SIZE])
    if expected_side is not None and header.side is not expected_side:
        raise TraceFormatError(f"{path.name}: header side {header.side.to_char()} != expected {expected_side.to_char()}")
    if expected_uniform is not None and header.uniform != expected_uniform:
        raise TraceFormatError(f"{path.name}: header uniform {header.uniform} != expected {expected_uniform}")
    if expected_direction is not None and header.direction is not expected_direction:
        raise TraceFormatError(
            f"{path.name}: header direction {header.direction.name} != expected {expected_direction.name}"
        )

    records: list[TraceRecord] = []
    spans: list[tuple[int, int]] = []
    pos = HEADER_SIZE
    total = len(raw)
    expected_idx = 0

    while pos < total:
        rec_start = pos
        if pos + LEN_SIZE > total:
            raise TraceFormatError(f"{path.name}: truncated record length prefix at byte {pos}")
        (body_len,) = struct.unpack_from(LEN_FMT, raw, pos)
        pos += LEN_SIZE
        if body_len < RECORD_META_SIZE:
            raise TraceFormatError(
                f"{path.name}: invalid record length {body_len} (< {RECORD_META_SIZE}) at byte {rec_start}"
            )
        if pos + body_len > total:
            raise TraceFormatError(
                f"{path.name}: truncated record body at byte {rec_start} "
                f"(need {body_len}, have {total - pos})"
            )
        body = raw[pos : pos + body_len]
        pos += body_len

        stream_index, cycle, stopped_count, phase_v, msg_ord, kind_v, presence = struct.unpack_from(
            RECORD_META_FMT, body, 0
        )
        if stream_index != expected_idx:
            raise TraceFormatError(
                f"{path.name}: non-monotonic stream_index {stream_index} (expected {expected_idx}) at byte {rec_start}"
            )
        expected_idx += 1

        try:
            phase = Phase(phase_v)
        except ValueError as exc:
            raise TraceFormatError(f"{path.name}: unknown Phase {phase_v} at record {stream_index}") from exc

        try:
            kind = EventKind(kind_v)
        except ValueError as exc:
            raise TraceFormatError(f"{path.name}: unknown EventKind {kind_v:#x} at record {stream_index}") from exc

        if header.direction is Direction.OBS and kind not in OBS_KINDS:
            raise TraceFormatError(f"{path.name}: {kind.name} invalid in OBS stream at record {stream_index}")
        if header.direction is Direction.CMD and kind not in CMD_KINDS:
            raise TraceFormatError(f"{path.name}: {kind.name} invalid in CMD stream at record {stream_index}")

        fields_bytes = body[RECORD_META_SIZE:]
        validate_record_payload(kind, presence, fields_bytes)

        records.append(
            TraceRecord(
                stream_index=stream_index,
                cycle=cycle,
                stopped_count=stopped_count,
                phase=phase,
                message_ordinal=msg_ord,
                event_kind=kind,
                presence_bitmap=presence,
                fields_bytes=fields_bytes,
            )
        )
        spans.append((rec_start, pos))

    if not records:
        raise TraceFormatError(f"{path.name}: header-only Trace v1 file with zero records")

    return header, records, spans


def locate_offset_in_trace(path: Path, byte_offset: int) -> dict[str, Any]:
    """Map a zero-based byte offset in a Trace v1 file to its enclosing header/record for triage."""
    try:
        header, records, spans = read_trace_file(path)
    except TraceFormatError as exc:
        return {"location": "unparseable_trace", "error": str(exc), "byte_offset": byte_offset}

    if byte_offset < HEADER_SIZE:
        return {
            "location": "header",
            "player": header.player_id,
            "direction": header.direction.to_ext(),
            "cycle": PRE_INIT_CYCLE,
            "stopped_count": 0,
            "phase": "HEADER",
            "phase_code": -1,
            "byte_offset": byte_offset,
        }

    for rec, (start, end) in zip(records, spans):
        if start <= byte_offset < end:
            return {
                "location": "record",
                "player": header.player_id,
                "direction": header.direction.to_ext(),
                "stream_index": rec.stream_index,
                "cycle": rec.cycle,
                "stopped_count": rec.stopped_count,
                "phase": rec.phase.name,
                "phase_code": int(rec.phase),
                "message_ordinal": rec.message_ordinal,
                "event_kind": rec.event_kind.name,
                "record_start": start,
                "record_end": end,
                "byte_offset": byte_offset,
            }

    # EOF difference immediately after last record
    last = records[-1]
    return {
        "location": "eof_after_last_record",
        "player": header.player_id,
        "direction": header.direction.to_ext(),
        "stream_index": last.stream_index + 1,
        "cycle": last.cycle,
        "stopped_count": last.stopped_count,
        "phase": last.phase.name,
        "phase_code": int(last.phase),
        "message_ordinal": last.message_ordinal + 1,
        "event_kind": "EOF",
        "byte_offset": byte_offset,
    }
