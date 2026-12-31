"""Uncompressed ULG6 game log (match.rcg) validator and byte-offset locator."""

from __future__ import annotations

import re
from pathlib import Path
from typing import Any

ULG6_HEADER = b"ULG6\n"
GZIP_MAGIC = b"\x1f\x8b"

_PLAYMODE_RE = re.compile(rb"^\(playmode\s+(\d+)\s+([^\s\)]+)\)$")
_SHOW_RE = re.compile(rb"^\(show\s+(\d+)\s+")
_TEAM_RE = re.compile(rb"^\(team\s+(\d+)\s+([^\s]+)\s+([^\s]+)\s+(\d+)\s+(\d+)")
_PLAYER_TYPE_RE = re.compile(rb"^\(player_type\s+\(id\s+(\d+)\)")
_KV_RE = re.compile(rb"\(([A-Za-z0-9_]+)\s+(\"[^\"]*\"|[^\s\)]+)\)")


class RcgValidationError(ValueError):
    """Raised when match.rcg is missing, compressed, malformed, or incomplete."""


def _parse_kv_record(line: bytes) -> dict[str, Any]:
    out: dict[str, Any] = {}
    for m in _KV_RE.finditer(line):
        key = m.group(1).decode("ascii")
        raw_val = m.group(2).decode("ascii")
        if raw_val.startswith('"') and raw_val.endswith('"'):
            out[key] = raw_val[1:-1]
        elif raw_val.lower() in ("true", "false"):
            out[key] = raw_val.lower() == "true"
        else:
            try:
                if "." not in raw_val and "e" not in raw_val.lower():
                    out[key] = int(raw_val, 10)
                else:
                    out[key] = float(raw_val)
            except ValueError:
                out[key] = raw_val
    return out


def validate_ulg6_file(
    path: Path,
    *,
    expected_team_l: str | None = None,
    expected_team_r: str | None = None,
    require_time_over: bool = True,
) -> dict[str, Any]:
    """Strictly validate an uncompressed ULG6 match.rcg file and extract effective params."""
    if not path.is_file():
        raise RcgValidationError(f"Missing match.rcg: {path}")
    raw = path.read_bytes()
    if len(raw) == 0:
        raise RcgValidationError(f"Empty match.rcg: {path}")
    if raw.startswith(GZIP_MAGIC):
        raise RcgValidationError(f"{path.name} is gzip-compressed; Profile E1 requires uncompressed ULG6")
    if not raw.startswith(ULG6_HEADER):
        raise RcgValidationError(f"{path.name} does not start with 'ULG6\\n' magic: {raw[:16]!r}")
    if not raw.endswith(b"\n"):
        raise RcgValidationError(f"{path.name} is not cleanly newline-terminated (possible truncation)")

    lines = raw.splitlines()
    has_server_param = False
    has_player_param = False
    server_params: dict[str, Any] = {}
    player_params: dict[str, Any] = {}
    player_type_ids: set[int] = set()
    show_count = 0
    max_cycle = -1
    saw_time_over = False
    last_playmode: str | None = None
    final_team_l: str | None = None
    final_team_r: str | None = None
    final_score_l: int | None = None
    final_score_r: int | None = None

    for lineno, line in enumerate(lines[1:], start=2):
        if not line:
            continue
        if not (line.startswith(b"(") and line.endswith(b")")):
            raise RcgValidationError(f"{path.name}:{lineno}: malformed/truncated ULG6 line")
        if line.startswith(b"(server_param "):
            has_server_param = True
            server_params = _parse_kv_record(line)
        elif line.startswith(b"(player_param "):
            has_player_param = True
            player_params = _parse_kv_record(line)
        elif line.startswith(b"(player_type "):
            m = _PLAYER_TYPE_RE.match(line)
            if m:
                player_type_ids.add(int(m.group(1)))
        elif line.startswith(b"(show "):
            m = _SHOW_RE.match(line)
            if not m:
                raise RcgValidationError(f"{path.name}:{lineno}: malformed show record")
            cyc = int(m.group(1))
            if cyc > max_cycle:
                max_cycle = cyc
            show_count += 1
        elif line.startswith(b"(playmode "):
            m = _PLAYMODE_RE.match(line)
            if not m:
                raise RcgValidationError(f"{path.name}:{lineno}: malformed playmode record")
            cyc = int(m.group(1))
            pm = m.group(2).decode("ascii")
            last_playmode = pm
            if cyc > max_cycle:
                max_cycle = cyc
            if pm == "time_over":
                saw_time_over = True
        elif line.startswith(b"(team "):
            m = _TEAM_RE.match(line)
            if m:
                tl = m.group(2).decode("ascii")
                tr = m.group(3).decode("ascii")
                if tl != "null":
                    final_team_l = tl
                if tr != "null":
                    final_team_r = tr
                final_score_l = int(m.group(4))
                final_score_r = int(m.group(5))

    if not has_server_param or not has_player_param:
        raise RcgValidationError(
            f"{path.name}: missing setup records (server_param={has_server_param}, player_param={has_player_param})"
        )
    if len(player_type_ids) < 18:
        raise RcgValidationError(f"{path.name}: expected >= 18 player_type records, found {len(player_type_ids)}")
    if show_count == 0:
        raise RcgValidationError(f"{path.name}: contains zero (show ...) cycle records")
    if require_time_over and not saw_time_over:
        raise RcgValidationError(
            f"{path.name}: match did not reach normal 'time_over' completion (last playmode={last_playmode!r}, max_cycle={max_cycle})"
        )
    if expected_team_l is not None and final_team_l != expected_team_l:
        raise RcgValidationError(f"{path.name}: left team {final_team_l!r} != expected {expected_team_l!r}")
    if expected_team_r is not None and final_team_r != expected_team_r:
        raise RcgValidationError(f"{path.name}: right team {final_team_r!r} != expected {expected_team_r!r}")

    return {
        "size_bytes": len(raw),
        "line_count": len(lines),
        "show_count": show_count,
        "max_cycle": max_cycle,
        "saw_time_over": saw_time_over,
        "last_playmode": last_playmode,
        "team_l": final_team_l,
        "team_r": final_team_r,
        "score_l": final_score_l,
        "score_r": final_score_r,
        "player_types_count": len(player_type_ids),
        "server_params": server_params,
        "player_params": player_params,
    }


def locate_offset_in_rcg(path: Path, byte_offset: int) -> dict[str, Any]:
    """Map a zero-based byte offset in match.rcg to its line number, record kind, and cycle."""
    raw = path.read_bytes()
    if byte_offset >= len(raw):
        return {
            "location": "eof",
            "byte_offset": byte_offset,
            "line": raw.count(b"\n") + 1,
            "cycle": -1,
            "stopped_count": 0,
            "phase": "RCG_EOF",
            "phase_code": 99,
        }
    line_start = raw.rfind(b"\n", 0, byte_offset) + 1
    line_end = raw.find(b"\n", byte_offset)
    if line_end == -1:
        line_end = len(raw)
    line_num = raw.count(b"\n", 0, line_start) + 1
    line = raw[line_start:line_end]

    record_kind = "header" if line_num == 1 else "unknown"
    cycle = -1
    if line.startswith(b"("):
        parts = line[1:].split(None, 2)
        if parts:
            record_kind = parts[0].decode("ascii", errors="replace")
        if len(parts) >= 2 and parts[1].isdigit():
            cycle = int(parts[1])
        elif record_kind in ("server_param", "player_param", "player_type"):
            cycle = 0

    return {
        "location": "rcg_line",
        "byte_offset": byte_offset,
        "line": line_num,
        "column": byte_offset - line_start,
        "record_kind": record_kind,
        "cycle": cycle,
        "stopped_count": 0,
        "phase": f"RCG_{record_kind.upper()}",
        "phase_code": 90,
    }
