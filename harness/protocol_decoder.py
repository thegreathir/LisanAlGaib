"""Independent RoboCup 2D Protocol v18 s-expression parser & Trace v1 decoder.

Translates captured per-player raw UDP datagrams (raw_udp.bin) into lossless,
deterministic Trace v1 binary streams (L01..L11.{obs,cmd}, R01..R11.{obs,cmd})
while enforcing Profile E1 silence and fail-closed protocol rules.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from harness.manifest import EXPECTED_ROSTER
from harness.trace_v1 import (
    PRE_INIT_CYCLE,
    SENSE_BODY_FMT,
    Direction,
    EventKind,
    ParamTag,
    Phase,
    SeeObjClass,
    Side,
    TraceWriter,
    pack_f64,
    pack_param_entries,
    pack_str,
)
from harness.udp_capture import (
    DIR_PLAYER_TO_SERVER,
    DIR_SERVER_TO_PLAYER,
    read_raw_udp_capture,
)


class ProtocolDecodeError(ValueError):
    """Raised on unknown protocol messages, malformed syntax, or trailing garbage."""


class ForbiddenTrafficError(ProtocolDecodeError):
    """Raised when forbidden silent-mode traffic is observed (say, pointto, fullstate, etc.)."""


class QuotedStr(str):
    """Marker subclass distinguishing double-quoted protocol strings from bare atoms."""


SExpr = list[Any] | str | QuotedStr

FORBIDDEN_CMD_HEADS = frozenset(
    {
        "say",
        "pointto",
        "freeform",
        "team_graphic",
        "eye",
        "look",
        "check_ball",
        "start",
        "recover",
        "change_mode",
        "change_player_type",
        "team_names",
    }
)

FORBIDDEN_OBS_HEADS = frozenset(
    {
        "fullstate",
        "see_global",
        "error",
    }
)

VIEW_QUALITY_MAP = {"high": 0, "low": 1}
VIEW_WIDTH_MAP = {"narrow": 0, "normal": 1, "wide": 2}
FOCUS_SIDE_MAP = {"none": 0, "l": 1, "r": 2}
CARD_MAP = {"none": 0, "yellow": 1, "red": 2}
ATTENTION_MODE_MAP = {"off": 0, "our": 1, "opp": 2}
EAR_MODE_MAP = {"off": 0, "on": 1}
EAR_TEAM_MAP = {"our": 0, "opp": 1}
EAR_KIND_MAP = {"complete": 0, "partial": 1}
ALLOWED_OK_SUBCMDS = frozenset({"synch_see", "clang", "ear", "compression", "change_player_type"})


def parse_sexprs(raw_datagram: bytes) -> list[list[Any]]:
    """Parse one raw UDP datagram containing one or more parenthesized s-expressions."""
    # Strip standard trailing NUL terminator(s) and ASCII whitespace
    trimmed = raw_datagram.rstrip(b"\x00 \t\r\n")
    if not trimmed:
        raise ProtocolDecodeError("Empty UDP datagram")
    if b"\x00" in trimmed:
        raise ProtocolDecodeError(f"Embedded NUL byte inside UDP datagram: {raw_datagram!r}")

    try:
        text = trimmed.decode("ascii")
    except UnicodeDecodeError as exc:
        raise ProtocolDecodeError(f"Non-ASCII bytes in protocol datagram: {exc}") from exc

    n = len(text)
    pos = 0
    results: list[list[Any]] = []

    def skip_ws() -> None:
        nonlocal pos
        while pos < n and text[pos] in " \t\r\n":
            pos += 1

    def parse_atom() -> str | QuotedStr:
        nonlocal pos
        if text[pos] == '"':
            pos += 1
            chars: list[str] = []
            while pos < n:
                ch = text[pos]
                if ch == "\\" and pos + 1 < n:
                    chars.append(text[pos + 1])
                    pos += 2
                elif ch == '"':
                    pos += 1
                    return QuotedStr("".join(chars))
                else:
                    chars.append(ch)
                    pos += 1
            raise ProtocolDecodeError(f"Unterminated quoted string in datagram: {text!r}")
        start = pos
        while pos < n and text[pos] not in ' \t\r\n()"':
            pos += 1
        return text[start:pos]

    def parse_list() -> list[Any]:
        nonlocal pos
        if pos >= n or text[pos] != "(":
            raise ProtocolDecodeError(f"Expected '(' at offset {pos} in {text!r}")
        pos += 1
        items: list[Any] = []
        while True:
            skip_ws()
            if pos >= n:
                raise ProtocolDecodeError(f"Unclosed '(' in datagram: {text!r}")
            if text[pos] == ")":
                pos += 1
                return items
            if text[pos] == "(":
                items.append(parse_list())
            else:
                items.append(parse_atom())

    while True:
        skip_ws()
        if pos >= n:
            break
        if text[pos] != "(":
            raise ProtocolDecodeError(f"Unexpected trailing token at offset {pos} in {text!r}")
        results.append(parse_list())

    if not results:
        raise ProtocolDecodeError(f"No s-expressions parsed from datagram: {text!r}")
    return results


def _parse_int(tok: Any, ctx: str) -> int:
    if not isinstance(tok, str) or isinstance(tok, QuotedStr):
        raise ProtocolDecodeError(f"Expected integer atom for {ctx}, got {tok!r}")
    try:
        return int(tok, 10)
    except ValueError as exc:
        raise ProtocolDecodeError(f"Invalid integer {tok!r} for {ctx}") from exc


def _parse_float(tok: Any, ctx: str) -> float:
    if not isinstance(tok, str) or isinstance(tok, QuotedStr):
        raise ProtocolDecodeError(f"Expected numeric atom for {ctx}, got {tok!r}")
    try:
        return float(tok)
    except ValueError as exc:
        raise ProtocolDecodeError(f"Invalid float {tok!r} for {ctx}") from exc


def _parse_bool_tok(tok: Any, ctx: str) -> bool:
    if not isinstance(tok, str) or isinstance(tok, QuotedStr):
        raise ProtocolDecodeError(f"Expected bool atom for {ctx}, got {tok!r}")
    low = tok.lower()
    if low in ("true", "on", "1"):
        return True
    if low in ("false", "off", "0"):
        return False
    raise ProtocolDecodeError(f"Invalid bool {tok!r} for {ctx}")


def _parse_param_map(items: list[Any], ctx: str) -> bytes:
    entries: list[tuple[str, ParamTag, Any]] = []
    for elem in items:
        if not isinstance(elem, list) or len(elem) != 2:
            raise ProtocolDecodeError(f"Malformed param entry in {ctx}: {elem!r}")
        key, val = elem
        if not isinstance(key, str) or isinstance(key, QuotedStr):
            raise ProtocolDecodeError(f"Malformed param key in {ctx}: {key!r}")
        if isinstance(val, QuotedStr):
            entries.append((key, ParamTag.STR, str(val)))
        elif isinstance(val, str):
            low = val.lower()
            if low in ("true", "false"):
                entries.append((key, ParamTag.BOOL, low == "true"))
            else:
                try:
                    if "." not in val and "e" not in low:
                        entries.append((key, ParamTag.INT64, int(val, 10)))
                    else:
                        entries.append((key, ParamTag.F64, float(val)))
                except ValueError:
                    entries.append((key, ParamTag.STR, val))
        else:
            raise ProtocolDecodeError(f"Unexpected nested param value for {ctx}.{key}: {val!r}")
    return pack_param_entries(entries)


def _decode_sense_body(expr: list[Any]) -> tuple[int, int, bytes]:
    if len(expr) < 2:
        raise ProtocolDecodeError(f"Truncated sense_body: {expr!r}")
    time_val = _parse_int(expr[1], "sense_body.time")

    view_qual = view_width = None
    stamina = effort = capacity = None
    speed_mag = speed_dir = head_angle = None
    counts: dict[str, int] = {}
    arm = None
    focus = None
    tackle = None
    collision_mask = None
    foul = None
    focus_point = None
    change_focus_count = None

    for item in expr[2:]:
        if not isinstance(item, list) or not item or not isinstance(item[0], str):
            raise ProtocolDecodeError(f"Malformed sense_body field: {item!r}")
        tag = item[0]
        if tag == "view_mode" and len(item) == 3:
            if item[1] not in VIEW_QUALITY_MAP or item[2] not in VIEW_WIDTH_MAP:
                raise ProtocolDecodeError(f"Unknown view_mode values: {item!r}")
            view_qual = VIEW_QUALITY_MAP[item[1]]
            view_width = VIEW_WIDTH_MAP[item[2]]
        elif tag == "stamina" and len(item) == 4:
            stamina = _parse_float(item[1], "stamina")
            effort = _parse_float(item[2], "effort")
            capacity = _parse_float(item[3], "stamina_capacity")
        elif tag == "speed" and len(item) == 3:
            speed_mag = _parse_float(item[1], "speed.mag")
            speed_dir = _parse_float(item[2], "speed.dir")
        elif tag == "head_angle" and len(item) == 2:
            head_angle = _parse_float(item[1], "head_angle")
        elif tag in ("kick", "dash", "turn", "say", "turn_neck", "catch", "move", "change_view") and len(item) == 2:
            counts[tag] = _parse_int(item[1], f"sense_body.{tag}")
        elif tag == "arm" and len(item) == 5:
            sub = {s[0]: s[1:] for s in item[1:] if isinstance(s, list) and s}
            if set(sub.keys()) != {"movable", "expires", "target", "count"} or len(sub["target"]) != 2:
                raise ProtocolDecodeError(f"Malformed sense_body.arm: {item!r}")
            arm = (
                _parse_int(sub["movable"][0], "arm.movable"),
                _parse_int(sub["expires"][0], "arm.expires"),
                _parse_float(sub["target"][0], "arm.target.dist"),
                _parse_float(sub["target"][1], "arm.target.dir"),
                _parse_int(sub["count"][0], "arm.count"),
            )
        elif tag == "focus" and len(item) == 3:
            sub = {s[0]: s[1:] for s in item[1:] if isinstance(s, list) and s}
            if set(sub.keys()) != {"target", "count"} or not sub["target"]:
                raise ProtocolDecodeError(f"Malformed sense_body.focus: {item!r}")
            tgt = sub["target"]
            side_tok = tgt[0]
            if side_tok not in FOCUS_SIDE_MAP:
                raise ProtocolDecodeError(f"Unknown focus target side: {tgt!r}")
            side_code = FOCUS_SIDE_MAP[side_tok]
            unum = _parse_int(tgt[1], "focus.target.unum") if len(tgt) == 2 else 0
            focus = (side_code, unum, _parse_int(sub["count"][0], "focus.count"))
        elif tag == "tackle" and len(item) == 3:
            sub = {s[0]: s[1:] for s in item[1:] if isinstance(s, list) and s}
            if set(sub.keys()) != {"expires", "count"}:
                raise ProtocolDecodeError(f"Malformed sense_body.tackle: {item!r}")
            tackle = (
                _parse_int(sub["expires"][0], "tackle.expires"),
                _parse_int(sub["count"][0], "tackle.count"),
            )
        elif tag == "collision" and len(item) >= 2:
            mask = 0
            if len(item) == 2 and item[1] == "none":
                mask = 0
            else:
                for c in item[1:]:
                    if isinstance(c, list) and len(c) == 1 and c[0] in ("ball", "player", "post"):
                        if c[0] == "ball":
                            mask |= 1
                        elif c[0] == "player":
                            mask |= 2
                        elif c[0] == "post":
                            mask |= 4
                    else:
                        raise ProtocolDecodeError(f"Unknown sense_body.collision entry: {c!r}")
            collision_mask = mask
        elif tag == "foul" and len(item) == 3:
            sub = {s[0]: s[1:] for s in item[1:] if isinstance(s, list) and s}
            if set(sub.keys()) != {"charged", "card"} or sub["card"][0] not in CARD_MAP:
                raise ProtocolDecodeError(f"Malformed sense_body.foul: {item!r}")
            foul = (_parse_int(sub["charged"][0], "foul.charged"), CARD_MAP[sub["card"][0]])
        elif tag == "focus_point" and len(item) == 3:
            focus_point = (
                _parse_float(item[1], "focus_point.dist"),
                _parse_float(item[2], "focus_point.dir"),
            )
        elif tag == "change_focus" and len(item) == 2:
            change_focus_count = _parse_int(item[1], "sense_body.change_focus")
        else:
            raise ProtocolDecodeError(f"Unknown or malformed sense_body sub-expression: {item!r}")

    required_counts = ("kick", "dash", "turn", "say", "turn_neck", "catch", "move", "change_view")
    if (
        view_qual is None
        or stamina is None
        or speed_mag is None
        or head_angle is None
        or arm is None
        or focus is None
        or tackle is None
        or collision_mask is None
        or foul is None
        or any(k not in counts for k in required_counts)
    ):
        raise ProtocolDecodeError(f"Incomplete sense_body missing required fields: {expr!r}")

    presence = 0
    payload = struct.pack(
        SENSE_BODY_FMT,
        time_val,
        view_qual,
        view_width,
        stamina,
        effort,
        capacity,
        speed_mag,
        speed_dir,
        head_angle,
        counts["kick"],
        counts["dash"],
        counts["turn"],
        counts["say"],
        counts["turn_neck"],
        counts["catch"],
        counts["move"],
        counts["change_view"],
        arm[0],
        arm[1],
        arm[2],
        arm[3],
        arm[4],
        focus[0],
        focus[1],
        focus[2],
        tackle[0],
        tackle[1],
        collision_mask,
        foul[0],
        foul[1],
    )
    if focus_point is not None:
        presence |= 1 << 0
        payload += struct.pack("!dd", focus_point[0], focus_point[1])
    if change_focus_count is not None:
        presence |= 1 << 1
        payload += struct.pack("!I", change_focus_count)

    return time_val, presence, payload


def _decode_see_object(obj_expr: list[Any]) -> bytes:
    if not isinstance(obj_expr, list) or len(obj_expr) < 2 or not isinstance(obj_expr[0], list) or not obj_expr[0]:
        raise ProtocolDecodeError(f"Malformed see object: {obj_expr!r}")
    name_list = obj_expr[0]
    head = name_list[0]
    if not isinstance(head, str) or isinstance(head, QuotedStr):
        raise ProtocolDecodeError(f"Malformed see object head: {name_list!r}")

    obj_flags = 0
    obj_mask = 0
    name_str: str | None = None
    unum: int | None = None

    if head in ("b", "B"):
        obj_cls = SeeObjClass.BALL
        if head == "B":
            obj_flags |= 1
        if len(name_list) != 1:
            raise ProtocolDecodeError(f"Unexpected extra tokens in ball name: {name_list!r}")
    elif head in ("g", "G"):
        obj_cls = SeeObjClass.GOAL
        if head == "G":
            obj_flags |= 1
        if len(name_list) > 1:
            name_str = " ".join(str(x) for x in name_list[1:])
            obj_mask |= 1 << 0
    elif head in ("f", "F"):
        obj_cls = SeeObjClass.FLAG
        if head == "F":
            obj_flags |= 1
        if len(name_list) > 1:
            name_str = " ".join(str(x) for x in name_list[1:])
            obj_mask |= 1 << 0
    elif head == "l":
        obj_cls = SeeObjClass.LINE
        if len(name_list) != 2:
            raise ProtocolDecodeError(f"Malformed line name: {name_list!r}")
        name_str = str(name_list[1])
        obj_mask |= 1 << 0
    elif head in ("p", "P"):
        obj_cls = SeeObjClass.PLAYER
        if head == "P":
            obj_flags |= 1
        rest = name_list[1:]
        if rest:
            name_str = str(rest[0])
            obj_mask |= 1 << 0
            if len(rest) >= 2:
                unum = _parse_int(rest[1], "see.player.unum")
                obj_mask |= 1 << 1
            if len(rest) >= 3:
                if rest[2] != "goalie":
                    raise ProtocolDecodeError(f"Unknown see.player trailing token: {rest[2]!r}")
                obj_flags |= 1 << 1
            if len(rest) > 3:
                raise ProtocolDecodeError(f"Excess tokens in see.player name: {name_list!r}")
    else:
        raise ProtocolDecodeError(f"Unknown see object class: {name_list!r}")

    # Parse numeric values and optional trailing 't'/'k' flags
    nums: list[float] = []
    idx = 1
    while idx < len(obj_expr):
        tok = obj_expr[idx]
        if tok == "t":
            obj_flags |= 1 << 2
            idx += 1
            continue
        if tok == "k":
            obj_flags |= 1 << 3
            idx += 1
            continue
        if isinstance(tok, str) and not isinstance(tok, QuotedStr):
            nums.append(_parse_float(tok, "see.numeric"))
            idx += 1
            continue
        raise ProtocolDecodeError(f"Unexpected token {tok!r} in see object: {obj_expr!r}")

    n_nums = len(nums)
    dist = direction = dist_chg = dir_chg = body_dir = head_dir = point_dir = None
    if n_nums == 1:
        direction = nums[0]
        obj_mask |= 1 << 3
    elif n_nums == 2:
        dist, direction = nums
        obj_mask |= (1 << 2) | (1 << 3)
    elif n_nums == 3:
        dist, direction, point_dir = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 6)
    elif n_nums == 4:
        dist, direction, dist_chg, dir_chg = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4)
    elif n_nums == 5:
        dist, direction, dist_chg, dir_chg, point_dir = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4) | (1 << 6)
    elif n_nums == 6:
        dist, direction, dist_chg, dir_chg, body_dir, head_dir = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5)
    elif n_nums == 7:
        dist, direction, dist_chg, dir_chg, body_dir, head_dir, point_dir = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 6)
    else:
        raise ProtocolDecodeError(f"Unsupported numeric field count {n_nums} in see object: {obj_expr!r}")

    out = [struct.pack("!BBH", int(obj_cls), obj_flags, obj_mask)]
    if name_str is not None:
        out.append(pack_str(name_str))
    if unum is not None:
        out.append(struct.pack("!B", unum))
    if dist is not None:
        out.append(pack_f64(dist))
    if direction is not None:
        out.append(pack_f64(direction))
    if dist_chg is not None and dir_chg is not None:
        out.append(struct.pack("!dd", dist_chg, dir_chg))
    if body_dir is not None and head_dir is not None:
        out.append(struct.pack("!dd", body_dir, head_dir))
    if point_dir is not None:
        out.append(pack_f64(point_dir))
    return b"".join(out)


def _flatten_tokens(items: list[Any]) -> list[str]:
    out: list[str] = []
    for it in items:
        if isinstance(it, list):
            out.extend(_flatten_tokens(it))
        else:
            out.append(str(it))
    return out


@dataclass
class PlayerStreamState:
    player_id: str
    side: Side
    uniform: int
    obs_writer: TraceWriter
    cmd_writer: TraceWriter
    initialized: bool = False
    cycle: int = PRE_INIT_CYCLE
    stopped_count: int = 0
    last_sense_cycle: int | None = None
    phase_ordinals: dict[tuple[int, int, int, int], int] = field(default_factory=dict)
    server_param_received: bool = False
    player_param_received: bool = False
    player_types_received: set[int] = field(default_factory=set)
    done_count: int = 0
    sense_body_count: int = 0
    think_count: int = 0
    protocol_version: float | None = None

    def next_ordinal(self, direction: Direction, phase: Phase) -> int:
        key = (int(direction), self.cycle, self.stopped_count, int(phase))
        ord_val = self.phase_ordinals.get(key, 0)
        self.phase_ordinals[key] = ord_val + 1
        return ord_val


def decode_obs_expr(
    state: PlayerStreamState,
    expr: list[Any],
    *,
    strict_silence: bool = True,
    violations: list[dict[str, Any]] | None = None,
) -> None:
    if not expr or not isinstance(expr[0], str) or isinstance(expr[0], QuotedStr):
        raise ProtocolDecodeError(f"Malformed obs s-expr for {state.player_id}: {expr!r}")
    head = expr[0]

    if head in FORBIDDEN_OBS_HEADS:
        msg = f"Forbidden observation {head!r} delivered to {state.player_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"player": state.player_id, "direction": "obs", "cycle": state.cycle, "kind": head, "detail": msg})
        if strict_silence:
            raise ForbiddenTrafficError(msg)
        return

    if head == "init":
        if len(expr) != 4:
            raise ProtocolDecodeError(f"Malformed obs init: {expr!r}")
        side = Side.from_str(str(expr[1]))
        unum = _parse_int(expr[2], "obs.init.unum")
        play_mode = str(expr[3])
        if side is not state.side or unum != state.uniform:
            raise ProtocolDecodeError(
                f"OBS_INIT mismatch for {state.player_id}: got {side.to_char()}{unum:02d}"
            )
        state.initialized = True
        state.cycle = 0
        state.stopped_count = 0
        phase = Phase.INIT
        fields = struct.pack("!BB", int(side), unum) + pack_str(play_mode)
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_INIT,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "server_param":
        state.server_param_received = True
        phase = Phase.PARAM_SETUP
        fields = _parse_param_map(expr[1:], "server_param")
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_SERVER_PARAM,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "player_param":
        state.player_param_received = True
        phase = Phase.PARAM_SETUP
        fields = _parse_param_map(expr[1:], "player_param")
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_PLAYER_PARAM,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "player_type":
        phase = Phase.PARAM_SETUP
        for item in expr[1:]:
            if isinstance(item, list) and len(item) == 2 and item[0] == "id":
                state.player_types_received.add(_parse_int(item[1], "player_type.id"))
        fields = _parse_param_map(expr[1:], "player_type")
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_PLAYER_TYPE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "sense_body":
        time_val, presence, fields = _decode_sense_body(expr)
        if state.last_sense_cycle is None or time_val > state.last_sense_cycle:
            state.cycle = time_val
            state.stopped_count = 0
        elif time_val == state.last_sense_cycle:
            state.stopped_count += 1
        else:
            raise ProtocolDecodeError(
                f"Non-monotonic sense_body time for {state.player_id}: {time_val} < {state.last_sense_cycle}"
            )
        state.last_sense_cycle = time_val
        state.sense_body_count += 1
        phase = Phase.BODY
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_SENSE_BODY,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "see":
        if len(expr) < 2:
            raise ProtocolDecodeError(f"Malformed see: {expr!r}")
        time_val = _parse_int(expr[1], "see.time")
        if time_val > state.cycle:
            state.cycle = time_val
            state.stopped_count = 0
        objs = [_decode_see_object(o) for o in expr[2:]]
        fields = struct.pack("!iH", time_val, len(objs)) + b"".join(objs)
        phase = Phase.VISUAL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_SEE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "hear":
        if len(expr) < 4:
            raise ProtocolDecodeError(f"Malformed hear: {expr!r}")
        time_val = _parse_int(expr[1], "hear.time")
        sender = str(expr[2])
        if sender != "referee":
            msg = (
                f"Forbidden non-referee hear (sender={sender!r}) delivered to {state.player_id} "
                f"at cycle {time_val}: {expr!r}"
            )
            if violations is not None:
                violations.append({"player": state.player_id, "direction": "obs", "cycle": time_val, "kind": "hear", "detail": msg})
            if strict_silence:
                raise ForbiddenTrafficError(msg)
            return
        if time_val > state.cycle:
            state.cycle = time_val
            state.stopped_count = 0
        message = " ".join(_flatten_tokens(expr[3:]))
        fields = struct.pack("!i", time_val) + pack_str(message)
        phase = Phase.AUDIO
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_HEAR_REFEREE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "think":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected arguments to think: {expr!r}")
        state.think_count += 1
        phase = Phase.THINK
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_THINK,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "ok":
        if len(expr) < 2 or not isinstance(expr[1], str):
            raise ProtocolDecodeError(f"Malformed ok: {expr!r}")
        subcmd = expr[1]
        if subcmd not in ALLOWED_OK_SUBCMDS:
            msg = f"Forbidden or unsupported ok subcommand {subcmd!r} for {state.player_id}: {expr!r}"
            if violations is not None:
                violations.append({"player": state.player_id, "direction": "obs", "cycle": state.cycle, "kind": f"ok:{subcmd}", "detail": msg})
            if strict_silence:
                raise ForbiddenTrafficError(msg)
            return
        args = _flatten_tokens(expr[2:])
        fields = pack_str(subcmd) + struct.pack("!H", len(args)) + b"".join(pack_str(a) for a in args)
        phase = Phase.PARAM_SETUP if state.cycle <= 0 and state.sense_body_count == 0 else Phase.CONTROL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_OK,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "change_player_type":
        if len(expr) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed change_player_type: {expr!r}")
        unum = _parse_int(expr[1], "change_player_type.unum")
        presence = 0
        fields = struct.pack("!B", unum)
        if len(expr) == 3:
            presence |= 1
            fields += struct.pack("!i", _parse_int(expr[2], "change_player_type.type"))
        phase = Phase.CONTROL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_CHANGE_PLAYER_TYPE,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "score":
        if len(expr) != 4:
            raise ProtocolDecodeError(f"Malformed score: {expr!r}")
        fields = struct.pack(
            "!iii",
            _parse_int(expr[1], "score.time"),
            _parse_int(expr[2], "score.our"),
            _parse_int(expr[3], "score.opp"),
        )
        phase = Phase.CONTROL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_SCORE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "warning":
        message = " ".join(_flatten_tokens(expr[1:]))
        fields = pack_str(message)
        phase = Phase.CONTROL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_WARNING,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    else:
        raise ProtocolDecodeError(f"Unknown observation message {head!r} for {state.player_id}: {expr!r}")


def decode_cmd_expr(
    state: PlayerStreamState,
    expr: list[Any],
    *,
    strict_silence: bool = True,
    violations: list[dict[str, Any]] | None = None,
) -> None:
    if not expr or not isinstance(expr[0], str) or isinstance(expr[0], QuotedStr):
        raise ProtocolDecodeError(f"Malformed cmd s-expr for {state.player_id}: {expr!r}")
    head = expr[0]

    if head in FORBIDDEN_CMD_HEADS:
        msg = f"Forbidden command {head!r} submitted by {state.player_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"player": state.player_id, "direction": "cmd", "cycle": state.cycle, "kind": head, "detail": msg})
        if strict_silence:
            raise ForbiddenTrafficError(msg)
        return

    if head == "init":
        if len(expr) < 3:
            raise ProtocolDecodeError(f"Malformed cmd init: {expr!r}")
        team_name = str(expr[1])
        ver_expr = expr[2]
        if not isinstance(ver_expr, list) or len(ver_expr) != 2 or ver_expr[0] != "version":
            raise ProtocolDecodeError(f"Malformed cmd init version: {expr!r}")
        version = _parse_float(ver_expr[1], "cmd.init.version")
        state.protocol_version = version
        presence = 0
        if len(expr) == 4:
            if expr[3] == ["goalie"] or expr[3] == "goalie":
                presence |= 1
            else:
                raise ProtocolDecodeError(f"Unexpected cmd init flag: {expr[3]!r}")
        elif len(expr) > 4:
            raise ProtocolDecodeError(f"Excess args in cmd init: {expr!r}")
        fields = pack_str(team_name) + pack_f64(version)
        phase = Phase.PRE_INIT
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_INIT,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "synch_see":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to synch_see: {expr!r}")
        phase = Phase.PARAM_SETUP if state.sense_body_count == 0 else Phase.CONTROL
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_SYNCH_SEE,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "clang":
        if len(expr) != 2 or not isinstance(expr[1], list) or len(expr[1]) != 3 or expr[1][0] != "ver":
            raise ProtocolDecodeError(f"Malformed clang: {expr!r}")
        fields = struct.pack("!ii", _parse_int(expr[1][1], "clang.min"), _parse_int(expr[1][2], "clang.max"))
        phase = Phase.PARAM_SETUP if state.sense_body_count == 0 else Phase.CONTROL
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CLANG,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "ear":
        if len(expr) != 2 or not isinstance(expr[1], list) or not (1 <= len(expr[1]) <= 3):
            raise ProtocolDecodeError(f"Malformed ear: {expr!r}")
        sub = expr[1]
        if sub[0] not in EAR_MODE_MAP:
            raise ProtocolDecodeError(f"Unknown ear mode: {sub[0]!r}")
        mode = EAR_MODE_MAP[sub[0]]
        if mode != 0:
            msg = f"Forbidden ear (on ...) submitted by {state.player_id} at cycle {state.cycle}: {expr!r}"
            if violations is not None:
                violations.append({"player": state.player_id, "direction": "cmd", "cycle": state.cycle, "kind": "ear_on", "detail": msg})
            if strict_silence:
                raise ForbiddenTrafficError(msg)
            return
        presence = 0
        out = [struct.pack("!B", mode)]
        if len(sub) >= 2:
            if sub[1] not in EAR_TEAM_MAP:
                raise ProtocolDecodeError(f"Unknown ear team: {sub[1]!r}")
            presence |= 1
            out.append(struct.pack("!B", EAR_TEAM_MAP[sub[1]]))
        if len(sub) == 3:
            if sub[2] not in EAR_KIND_MAP:
                raise ProtocolDecodeError(f"Unknown ear kind: {sub[2]!r}")
            presence |= 2
            out.append(struct.pack("!B", EAR_KIND_MAP[sub[2]]))
        phase = Phase.PARAM_SETUP if state.sense_body_count == 0 else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_EAR,
            presence_bitmap=presence,
            fields_bytes=b"".join(out),
        )
    elif head == "compression":
        if len(expr) != 2:
            raise ProtocolDecodeError(f"Malformed compression: {expr!r}")
        fields = struct.pack("!i", _parse_int(expr[1], "compression.level"))
        phase = Phase.PARAM_SETUP if state.sense_body_count == 0 else Phase.CONTROL
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_COMPRESSION,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "move":
        if len(expr) != 3:
            raise ProtocolDecodeError(f"Malformed move: {expr!r}")
        fields = struct.pack("!dd", _parse_float(expr[1], "move.x"), _parse_float(expr[2], "move.y"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_MOVE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "dash":
        if len(expr) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed dash: {expr!r}")
        presence = 0
        fields = pack_f64(_parse_float(expr[1], "dash.power"))
        if len(expr) == 3:
            presence |= 1
            fields += pack_f64(_parse_float(expr[2], "dash.dir"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_DASH,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "turn":
        if len(expr) != 2:
            raise ProtocolDecodeError(f"Malformed turn: {expr!r}")
        fields = pack_f64(_parse_float(expr[1], "turn.moment"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_TURN,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "kick":
        if len(expr) != 3:
            raise ProtocolDecodeError(f"Malformed kick: {expr!r}")
        fields = struct.pack("!dd", _parse_float(expr[1], "kick.power"), _parse_float(expr[2], "kick.dir"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_KICK,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "tackle":
        if len(expr) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed tackle: {expr!r}")
        presence = 0
        fields = pack_f64(_parse_float(expr[1], "tackle.power_or_dir"))
        if len(expr) == 3:
            presence |= 1
            fields += struct.pack("!B", 1 if _parse_bool_tok(expr[2], "tackle.foul") else 0)
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_TACKLE,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "catch":
        if len(expr) != 2:
            raise ProtocolDecodeError(f"Malformed catch: {expr!r}")
        fields = pack_f64(_parse_float(expr[1], "catch.dir"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CATCH,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "turn_neck":
        if len(expr) != 2:
            raise ProtocolDecodeError(f"Malformed turn_neck: {expr!r}")
        fields = pack_f64(_parse_float(expr[1], "turn_neck.moment"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_TURN_NECK,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "change_view":
        if len(expr) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed change_view: {expr!r}")
        if expr[1] not in VIEW_WIDTH_MAP:
            raise ProtocolDecodeError(f"Unknown change_view width: {expr[1]!r}")
        presence = 0
        fields = struct.pack("!B", VIEW_WIDTH_MAP[expr[1]])
        if len(expr) == 3:
            if expr[2] not in VIEW_QUALITY_MAP:
                raise ProtocolDecodeError(f"Unknown change_view quality: {expr[2]!r}")
            presence |= 1
            fields += struct.pack("!B", VIEW_QUALITY_MAP[expr[2]])
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CHANGE_VIEW,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "change_focus":
        if len(expr) != 3:
            raise ProtocolDecodeError(f"Malformed change_focus: {expr!r}")
        fields = struct.pack(
            "!dd",
            _parse_float(expr[1], "change_focus.moment_dist"),
            _parse_float(expr[2], "change_focus.moment_dir"),
        )
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CHANGE_FOCUS,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "attentionto":
        if len(expr) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed attentionto: {expr!r}")
        if expr[1] not in ATTENTION_MODE_MAP:
            raise ProtocolDecodeError(f"Unknown attentionto mode: {expr[1]!r}")
        mode = ATTENTION_MODE_MAP[expr[1]]
        presence = 0
        fields = struct.pack("!B", mode)
        if len(expr) == 3:
            presence |= 1
            fields += struct.pack("!B", _parse_int(expr[2], "attentionto.unum"))
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_ATTENTIONTO,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "done":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to done: {expr!r}")
        state.done_count += 1
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_DONE,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "bye":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to bye: {expr!r}")
        phase = Phase.DISCONNECT
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_BYE,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    else:
        raise ProtocolDecodeError(f"Unknown command {head!r} submitted by {state.player_id}: {expr!r}")


def decode_capture_to_trace_v1(
    *,
    capture_path: Path,
    capture_summary: dict[str, Any],
    output_dir: Path,
    strict_silence: bool = True,
) -> dict[str, Any]:
    """Decode raw_udp.bin into the 44 mandatory Trace v1 files in output_dir."""
    slot_to_player: dict[int, str] = {}
    seen_players: set[str] = set()
    for slot_info in capture_summary["slots"]:
        pid = slot_info["assigned_player_id"]
        if pid is None:
            raise ProtocolDecodeError(
                f"Slot {slot_info['slot_id']} ({slot_info['expected_label']}) never completed (init ...) handshake"
            )
        if pid in seen_players:
            raise ProtocolDecodeError(f"Duplicate assigned player ID: {pid}")
        seen_players.add(pid)
        slot_to_player[int(slot_info["slot_id"])] = pid

    if set(seen_players) != set(EXPECTED_ROSTER):
        missing = sorted(set(EXPECTED_ROSTER) - seen_players)
        extra = sorted(seen_players - set(EXPECTED_ROSTER))
        raise ProtocolDecodeError(f"Incomplete 11v11 roster: missing={missing}, extra={extra}")

    output_dir.mkdir(parents=True, exist_ok=True)
    states: dict[int, PlayerStreamState] = {}
    violations: list[dict[str, Any]] = []

    try:
        for slot_id, pid in slot_to_player.items():
            side = Side.from_str(pid[0])
            unum = int(pid[1:])
            obs_writer = TraceWriter(output_dir / f"{pid}.obs", side, unum, Direction.OBS)
            cmd_writer = TraceWriter(output_dir / f"{pid}.cmd", side, unum, Direction.CMD)
            states[slot_id] = PlayerStreamState(
                player_id=pid,
                side=side,
                uniform=unum,
                obs_writer=obs_writer,
                cmd_writer=cmd_writer,
            )

        for dgram in read_raw_udp_capture(capture_path):
            state = states.get(dgram.slot_id)
            if state is None:
                raise ProtocolDecodeError(f"Datagram for unknown slot_id={dgram.slot_id}")
            exprs = parse_sexprs(dgram.payload)
            if dgram.direction == DIR_SERVER_TO_PLAYER:
                for expr in exprs:
                    decode_obs_expr(state, expr, strict_silence=strict_silence, violations=violations)
            elif dgram.direction == DIR_PLAYER_TO_SERVER:
                for expr in exprs:
                    decode_cmd_expr(state, expr, strict_silence=strict_silence, violations=violations)
            else:
                raise ProtocolDecodeError(f"Unknown capture direction: {dgram.direction}")
    finally:
        for st in states.values():
            st.obs_writer.close()
            st.cmd_writer.close()

    per_player_stats: dict[str, Any] = {}
    for st in sorted(states.values(), key=lambda s: s.player_id):
        if not st.initialized or not st.server_param_received or not st.player_param_received:
            raise ProtocolDecodeError(
                f"Player {st.player_id} incomplete setup: init={st.initialized}, "
                f"server_param={st.server_param_received}, player_param={st.player_param_received}"
            )
        if len(st.player_types_received) < 18:
            raise ProtocolDecodeError(
                f"Player {st.player_id} received only {len(st.player_types_received)}/18 player_type definitions"
            )
        per_player_stats[st.player_id] = {
            "protocol_version": st.protocol_version,
            "obs_records": st.obs_writer.record_count,
            "cmd_records": st.cmd_writer.record_count,
            "sense_body_count": st.sense_body_count,
            "think_count": st.think_count,
            "done_count": st.done_count,
            "player_types_count": len(st.player_types_received),
            "final_cycle": st.cycle,
            "final_stopped_count": st.stopped_count,
        }

    return {
        "players_decoded": len(per_player_stats),
        "silence_violations_count": len(violations),
        "silence_violations_sample": violations[:25],
        "per_player": per_player_stats,
    }
