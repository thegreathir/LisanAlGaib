"""Independent RoboCup 2D Protocol v18 s-expression parser & Trace v1 decoder.

Translates captured per-agent raw UDP datagrams (raw_udp.bin) for all 24
competition agents (22 players L01..L11, R01..R11 + 2 online coaches LC, RC)
into lossless, deterministic Trace v1 binary streams while enforcing Profile E1
competition-legal protocol rules and fail-closed cross-role/privilege rejection.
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
    AgentRole,
    Direction,
    EventKind,
    HearSenderKind,
    ParamTag,
    Phase,
    SeeGlobalObjClass,
    SeeObjClass,
    Side,
    TraceWriter,
    pack_f64,
    pack_param_entries,
    pack_str,
    parse_agent_id,
)
from harness.udp_capture import (
    DIR_PLAYER_TO_SERVER,
    DIR_SERVER_TO_PLAYER,
    read_raw_udp_capture,
)


class ProtocolDecodeError(ValueError):
    """Raised on unknown protocol messages, malformed syntax, or trailing garbage."""


class IllegalProtocolError(ProtocolDecodeError):
    """Raised when non-competition, privileged, or cross-role traffic is observed."""


# Backward-compatible alias for tests/importers
ForbiddenTrafficError = IllegalProtocolError


class QuotedStr(str):
    """Marker subclass distinguishing double-quoted protocol strings from bare atoms."""


SExpr = list[Any] | str | QuotedStr

# Commands forbidden for ALL roles (offline trainer / non-competition)
ALWAYS_FORBIDDEN_CMD_HEADS = frozenset({"start", "recover", "change_mode"})

# Commands legal ONLY for ONLINE_COACH (forbidden on PLAYER streams)
COACH_ONLY_CMD_HEADS = frozenset(
    {
        "eye",
        "team_names",
        "look",
        "check_ball",
        "change_player_type",
        "team_graphic",
        "freeform",
    }
)

# Commands legal ONLY for PLAYER (forbidden on ONLINE_COACH streams)
PLAYER_ONLY_CMD_HEADS = frozenset(
    {
        "synch_see",
        "clang",
        "move",
        "dash",
        "turn",
        "kick",
        "tackle",
        "catch",
        "turn_neck",
        "change_view",
        "change_focus",
        "attentionto",
        "pointto",
    }
)

# Observations forbidden for ALL roles
ALWAYS_FORBIDDEN_OBS_HEADS = frozenset({"fullstate", "error"})

# Observations legal ONLY for ONLINE_COACH (forbidden on PLAYER streams)
COACH_ONLY_OBS_HEADS = frozenset({"see_global", "clang"})

# Observations legal ONLY for PLAYER (forbidden on ONLINE_COACH streams)
PLAYER_ONLY_OBS_HEADS = frozenset({"sense_body", "see"})

VIEW_QUALITY_MAP = {"high": 0, "low": 1}
VIEW_WIDTH_MAP = {"narrow": 0, "normal": 1, "wide": 2}
FOCUS_SIDE_MAP = {"none": 0, "l": 1, "r": 2}
CARD_MAP = {"none": 0, "yellow": 1, "red": 2}
ATTENTION_MODE_MAP = {"off": 0, "our": 1, "opp": 2}
EAR_MODE_MAP = {"off": 0, "on": 1}
EAR_TEAM_MAP = {"our": 0, "opp": 1}
EAR_KIND_MAP = {"complete": 0, "partial": 1}
ON_OFF_MAP = {"off": 0, "on": 1}

PLAYER_ALLOWED_OK_SUBCMDS = frozenset({"synch_see", "clang", "ear", "compression"})
COACH_ALLOWED_OK_SUBCMDS = frozenset(
    {
        "eye",
        "ear",
        "look",
        "check_ball",
        "team_names",
        "change_player_type",
        "say",
        "compression",
        "team_graphic",
    }
)


def serialize_sexpr(node: Any) -> str:
    """Lossless canonical serialization of a parsed s-expression node."""
    if isinstance(node, list):
        return "(" + " ".join(serialize_sexpr(x) for x in node) + ")"
    if isinstance(node, QuotedStr):
        escaped = str(node).replace("\\", "\\\\").replace('"', '\\"')
        return f'"{escaped}"'
    return str(node)


def parse_sexprs(raw_datagram: bytes) -> list[list[Any]]:
    """Parse one raw UDP datagram containing one or more parenthesized s-expressions."""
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


def _try_parse_float(tok: Any) -> float | None:
    if not isinstance(tok, str) or isinstance(tok, QuotedStr):
        return None
    try:
        return float(tok)
    except ValueError:
        return None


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


def _decode_see_global_object(obj_expr: list[Any]) -> bytes:
    """Decode one object inside an online-coach (see_global <time> ...) observation."""
    if not isinstance(obj_expr, list) or len(obj_expr) < 3 or not isinstance(obj_expr[0], list) or not obj_expr[0]:
        raise ProtocolDecodeError(f"Malformed see_global object: {obj_expr!r}")
    name_list = obj_expr[0]
    head = name_list[0]
    if not isinstance(head, str) or isinstance(head, QuotedStr):
        raise ProtocolDecodeError(f"Malformed see_global object head: {name_list!r}")

    obj_flags = 0
    obj_mask = 0
    name_str: str | None = None
    unum: int | None = None

    if head == "g":
        obj_cls = SeeGlobalObjClass.GOAL
        if len(name_list) != 2:
            raise ProtocolDecodeError(f"Malformed see_global goal name: {name_list!r}")
        name_str = str(name_list[1])
        obj_mask |= 1 << 0
    elif head == "b":
        obj_cls = SeeGlobalObjClass.BALL
        if len(name_list) != 1:
            raise ProtocolDecodeError(f"Malformed see_global ball name: {name_list!r}")
    elif head == "p":
        obj_cls = SeeGlobalObjClass.PLAYER
        rest = name_list[1:]
        if len(rest) not in (2, 3):
            raise ProtocolDecodeError(f"Malformed see_global player name: {name_list!r}")
        name_str = str(rest[0])
        obj_mask |= 1 << 0
        unum = _parse_int(rest[1], "see_global.player.unum")
        obj_mask |= 1 << 1
        if len(rest) == 3:
            if rest[2] != "goalie":
                raise ProtocolDecodeError(f"Unknown see_global player role token: {rest[2]!r}")
            obj_flags |= 1 << 0
    else:
        raise ProtocolDecodeError(f"Unknown see_global object class: {name_list!r}")

    nums: list[float] = []
    for tok in obj_expr[1:]:
        if tok == "t":
            obj_flags |= 1 << 1
        elif tok == "k":
            obj_flags |= 1 << 2
        elif tok == "f":
            obj_flags |= 1 << 3
        elif tok == "y":
            obj_flags |= 1 << 4
        elif tok == "r":
            obj_flags |= 1 << 5
        elif isinstance(tok, str) and not isinstance(tok, QuotedStr):
            nums.append(_parse_float(tok, "see_global.numeric"))
        else:
            raise ProtocolDecodeError(f"Unexpected token {tok!r} in see_global object: {obj_expr!r}")

    n_nums = len(nums)
    x = y = vx = vy = body = neck = point_dir = None
    if n_nums == 2:
        x, y = nums
        obj_mask |= 1 << 2
    elif n_nums == 4:
        x, y, vx, vy = nums
        obj_mask |= (1 << 2) | (1 << 3)
    elif n_nums == 6:
        x, y, vx, vy, body, neck = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4)
    elif n_nums == 7:
        x, y, vx, vy, body, neck, point_dir = nums
        obj_mask |= (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5)
    else:
        raise ProtocolDecodeError(f"Unsupported numeric field count {n_nums} in see_global object: {obj_expr!r}")

    out = [struct.pack("!BBH", int(obj_cls), obj_flags, obj_mask)]
    if name_str is not None:
        out.append(pack_str(name_str))
    if unum is not None:
        out.append(struct.pack("!B", unum))
    if x is not None and y is not None:
        out.append(struct.pack("!dd", x, y))
    if vx is not None and vy is not None:
        out.append(struct.pack("!dd", vx, vy))
    if body is not None and neck is not None:
        out.append(struct.pack("!dd", body, neck))
    if point_dir is not None:
        out.append(pack_f64(point_dir))
    return b"".join(out)


def _decode_hear_obs(role: AgentRole, expr: list[Any]) -> tuple[int, int, bytes]:
    """Decode legal Protocol v18 (hear <time> ...) for either PLAYER or ONLINE_COACH."""
    if len(expr) < 3:
        raise ProtocolDecodeError(f"Malformed hear: {expr!r}")
    time_val = _parse_int(expr[1], "hear.time")
    sender_tok = expr[2]

    # Referee audio (both roles)
    if sender_tok == "referee":
        if len(expr) < 4:
            raise ProtocolDecodeError(f"Malformed referee hear: {expr!r}")
        msg = " ".join(serialize_sexpr(x) for x in expr[3:])
        presence = 1 << 3
        fields = struct.pack("!iB", time_val, int(HearSenderKind.REFEREE)) + pack_str(msg)
        return time_val, presence, fields

    # Offline trainer audio is ALWAYS forbidden in competition Profile E1
    if sender_tok == "coach":
        raise IllegalProtocolError(f"Forbidden offline trainer hear (sender='coach') at cycle {time_val}: {expr!r}")

    if role is AgentRole.ONLINE_COACH:
        # Online coach hears player audio: (hear <time> <name_or_list> "<msg>")
        if len(expr) < 4:
            raise ProtocolDecodeError(f"Malformed online coach hear: {expr!r}")
        sender_name = serialize_sexpr(sender_tok)
        msg_nodes = expr[3:]
        if len(msg_nodes) == 1 and isinstance(msg_nodes[0], QuotedStr):
            msg = str(msg_nodes[0])
            is_structured = False
        else:
            msg = " ".join(serialize_sexpr(x) for x in msg_nodes)
            is_structured = any(isinstance(x, list) for x in msg_nodes)
        presence = (1 << 2) | (1 << 3) | ((1 << 4) if is_structured else 0)
        fields = (
            struct.pack("!iB", time_val, int(HearSenderKind.COACH_PLAYER_AUDIO))
            + pack_str(sender_name)
            + pack_str(msg)
        )
        return time_val, presence, fields

    # PLAYER role legal hear forms
    if sender_tok == "self":
        if len(expr) != 4:
            raise ProtocolDecodeError(f"Malformed self hear: {expr!r}")
        msg = str(expr[3]) if isinstance(expr[3], QuotedStr) else serialize_sexpr(expr[3])
        presence = 1 << 3
        fields = struct.pack("!iB", time_val, int(HearSenderKind.SELF)) + pack_str(msg)
        return time_val, presence, fields

    if sender_tok in ("online_coach_left", "online_coach_right"):
        if len(expr) < 4:
            raise ProtocolDecodeError(f"Malformed online coach hear to player: {expr!r}")
        sk = HearSenderKind.ONLINE_COACH_LEFT if sender_tok == "online_coach_left" else HearSenderKind.ONLINE_COACH_RIGHT
        msg_nodes = expr[3:]
        if len(msg_nodes) == 1 and isinstance(msg_nodes[0], QuotedStr):
            msg = str(msg_nodes[0])
            is_structured = False
        else:
            msg = " ".join(serialize_sexpr(x) for x in msg_nodes)
            is_structured = any(isinstance(x, list) for x in msg_nodes)
        presence = (1 << 3) | ((1 << 4) if is_structured else 0)
        fields = struct.pack("!iB", time_val, int(sk)) + pack_str(msg)
        return time_val, presence, fields

    if sender_tok == "our":
        # Short teammate audio: (hear <time> our <unum>)
        if len(expr) != 4:
            raise ProtocolDecodeError(f"Malformed short our hear: {expr!r}")
        unum = _parse_int(expr[3], "hear.our.unum")
        presence = 1 << 1
        fields = struct.pack("!iBB", time_val, int(HearSenderKind.OUR_SHORT), unum)
        return time_val, presence, fields

    if sender_tok == "opp":
        # Short opponent audio: (hear <time> opp)
        if len(expr) != 3:
            raise ProtocolDecodeError(f"Malformed short opp hear: {expr!r}")
        fields = struct.pack("!iB", time_val, int(HearSenderKind.OPP_SHORT))
        return time_val, 0, fields

    dir_val = _try_parse_float(sender_tok)
    if dir_val is not None:
        if len(expr) == 6 and expr[3] == "our":
            # Full teammate audio: (hear <time> <dir> our <unum> "<msg>")
            unum = _parse_int(expr[4], "hear.our_full.unum")
            msg = str(expr[5]) if isinstance(expr[5], QuotedStr) else serialize_sexpr(expr[5])
            presence = (1 << 0) | (1 << 1) | (1 << 3)
            fields = (
                struct.pack("!iBdB", time_val, int(HearSenderKind.OUR_FULL), dir_val, unum)
                + pack_str(msg)
            )
            return time_val, presence, fields
        if len(expr) == 5 and expr[3] == "opp":
            # Full opponent audio: (hear <time> <dir> opp "<msg>")
            msg = str(expr[4]) if isinstance(expr[4], QuotedStr) else serialize_sexpr(expr[4])
            presence = (1 << 0) | (1 << 3)
            fields = (
                struct.pack("!iBd", time_val, int(HearSenderKind.OPP_FULL), dir_val)
                + pack_str(msg)
            )
            return time_val, presence, fields
        if len(expr) == 4:
            # Generic player audio: (hear <time> <dir> "<msg>")
            msg = str(expr[3]) if isinstance(expr[3], QuotedStr) else serialize_sexpr(expr[3])
            presence = (1 << 0) | (1 << 3)
            fields = (
                struct.pack("!iBd", time_val, int(HearSenderKind.PLAYER_DIR), dir_val)
                + pack_str(msg)
            )
            return time_val, presence, fields

    raise ProtocolDecodeError(f"Unsupported or malformed hear expression: {expr!r}")


@dataclass
class AgentStreamState:
    agent_id: str
    side: Side
    uniform: int
    role: AgentRole
    obs_writer: TraceWriter
    cmd_writer: TraceWriter
    initialized: bool = False
    cycle: int = PRE_INIT_CYCLE
    stopped_count: int = 0
    last_primary_cycle: int | None = None
    phase_ordinals: dict[tuple[int, int, int, int], int] = field(default_factory=dict)
    server_param_received: bool = False
    player_param_received: bool = False
    player_types_received: set[int] = field(default_factory=set)
    done_count: int = 0
    sense_body_count: int = 0
    see_global_count: int = 0
    think_count: int = 0
    say_count: int = 0
    pointto_count: int = 0
    hear_count: int = 0
    coach_substitutions_count: int = 0
    protocol_version: float | None = None

    @property
    def player_id(self) -> str:
        return self.agent_id

    def next_ordinal(self, direction: Direction, phase: Phase) -> int:
        key = (int(direction), self.cycle, self.stopped_count, int(phase))
        ord_val = self.phase_ordinals.get(key, 0)
        self.phase_ordinals[key] = ord_val + 1
        return ord_val


# Backward-compatible alias
PlayerStreamState = AgentStreamState


def decode_obs_expr(
    state: AgentStreamState,
    expr: list[Any],
    *,
    violations: list[dict[str, Any]] | None = None,
) -> None:
    if not expr or not isinstance(expr[0], str) or isinstance(expr[0], QuotedStr):
        raise ProtocolDecodeError(f"Malformed obs s-expr for {state.agent_id}: {expr!r}")
    head = expr[0]

    if head in ALWAYS_FORBIDDEN_OBS_HEADS:
        msg = f"Forbidden observation {head!r} delivered to {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "obs", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    if state.role is AgentRole.PLAYER and head in COACH_ONLY_OBS_HEADS:
        msg = f"Forbidden coach-only observation {head!r} delivered to player {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "obs", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    if state.role is AgentRole.ONLINE_COACH and head in PLAYER_ONLY_OBS_HEADS:
        msg = f"Forbidden player-only observation {head!r} delivered to online coach {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "obs", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    if head == "init":
        if state.role is AgentRole.ONLINE_COACH:
            if len(expr) != 3 or expr[2] != "ok":
                raise ProtocolDecodeError(f"Malformed coach obs init for {state.agent_id}: {expr!r}")
            side = Side.from_str(str(expr[1]))
            if side is not state.side:
                raise ProtocolDecodeError(
                    f"OBS_COACH_INIT side mismatch for {state.agent_id}: got {side.to_char()}"
                )
            state.initialized = True
            state.cycle = 0
            state.stopped_count = 0
            phase = Phase.INIT
            state.obs_writer.write_record(
                cycle=state.cycle,
                stopped_count=state.stopped_count,
                phase=phase,
                message_ordinal=state.next_ordinal(Direction.OBS, phase),
                event_kind=EventKind.OBS_COACH_INIT,
                presence_bitmap=0,
                fields_bytes=struct.pack("!B", int(side)),
            )
            return

        if len(expr) != 4:
            raise ProtocolDecodeError(f"Malformed obs init: {expr!r}")
        side = Side.from_str(str(expr[1]))
        unum = _parse_int(expr[2], "obs.init.unum")
        play_mode = str(expr[3])
        if side is not state.side or unum != state.uniform:
            raise ProtocolDecodeError(
                f"OBS_INIT mismatch for {state.agent_id}: got {side.to_char()}{unum:02d}"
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
        if state.last_primary_cycle is None or time_val > state.last_primary_cycle:
            state.cycle = time_val
            state.stopped_count = 0
        elif time_val == state.last_primary_cycle:
            state.stopped_count += 1
        else:
            raise ProtocolDecodeError(
                f"Non-monotonic sense_body time for {state.agent_id}: {time_val} < {state.last_primary_cycle}"
            )
        state.last_primary_cycle = time_val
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
    elif head == "see_global":
        if len(expr) < 2:
            raise ProtocolDecodeError(f"Malformed see_global: {expr!r}")
        time_val = _parse_int(expr[1], "see_global.time")
        if state.last_primary_cycle is None or time_val > state.last_primary_cycle:
            state.cycle = time_val
            state.stopped_count = 0
        elif time_val == state.last_primary_cycle:
            state.stopped_count += 1
        else:
            raise ProtocolDecodeError(
                f"Non-monotonic see_global time for {state.agent_id}: {time_val} < {state.last_primary_cycle}"
            )
        state.last_primary_cycle = time_val
        state.see_global_count += 1
        objs = [_decode_see_global_object(o) for o in expr[2:]]
        fields = struct.pack("!iH", time_val, len(objs)) + b"".join(objs)
        phase = Phase.VISUAL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_SEE_GLOBAL,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "hear":
        time_val, presence, fields = _decode_hear_obs(state.role, expr)
        if time_val > state.cycle:
            state.cycle = time_val
            state.stopped_count = 0
        state.hear_count += 1
        phase = Phase.AUDIO
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_HEAR,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "clang":
        # Online coach receives (clang (ver <name> <min> <max>))
        if len(expr) != 2 or not isinstance(expr[1], list) or len(expr[1]) != 4 or expr[1][0] != "ver":
            raise ProtocolDecodeError(f"Malformed obs clang: {expr!r}")
        name = serialize_sexpr(expr[1][1])
        min_v = _parse_int(expr[1][2], "obs.clang.min")
        max_v = _parse_int(expr[1][3], "obs.clang.max")
        fields = pack_str(name) + struct.pack("!ii", min_v, max_v)
        phase = Phase.PARAM_SETUP if state.cycle <= 0 and state.see_global_count == 0 else Phase.CONTROL
        state.obs_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.OBS, phase),
            event_kind=EventKind.OBS_CLANG_VER,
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
        allowed_ok = PLAYER_ALLOWED_OK_SUBCMDS if state.role is AgentRole.PLAYER else COACH_ALLOWED_OK_SUBCMDS
        if subcmd not in allowed_ok:
            msg = f"Forbidden or unsupported ok subcommand {subcmd!r} for {state.role.name} {state.agent_id}: {expr!r}"
            if violations is not None:
                violations.append({"agent": state.agent_id, "direction": "obs", "cycle": state.cycle, "kind": f"ok:{subcmd}", "detail": msg})
            raise IllegalProtocolError(msg)
        args = [serialize_sexpr(a) for a in expr[2:]]
        fields = pack_str(subcmd) + struct.pack("!H", len(args)) + b"".join(pack_str(a) for a in args)
        no_primary = state.sense_body_count == 0 if state.role is AgentRole.PLAYER else state.see_global_count == 0
        phase = Phase.PARAM_SETUP if state.cycle <= 0 and no_primary else Phase.CONTROL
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
        message = " ".join(serialize_sexpr(x) for x in expr[1:])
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
        raise ProtocolDecodeError(f"Unknown observation message {head!r} for {state.agent_id}: {expr!r}")


def decode_cmd_expr(
    state: AgentStreamState,
    expr: list[Any],
    *,
    violations: list[dict[str, Any]] | None = None,
) -> None:
    if not expr or not isinstance(expr[0], str) or isinstance(expr[0], QuotedStr):
        raise ProtocolDecodeError(f"Malformed cmd s-expr for {state.agent_id}: {expr!r}")
    head = expr[0]

    if head in ALWAYS_FORBIDDEN_CMD_HEADS:
        msg = f"Forbidden non-competition command {head!r} submitted by {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "cmd", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    if state.role is AgentRole.PLAYER and head in COACH_ONLY_CMD_HEADS:
        msg = f"Forbidden coach-only command {head!r} submitted by player {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "cmd", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    if state.role is AgentRole.ONLINE_COACH and head in PLAYER_ONLY_CMD_HEADS:
        msg = f"Forbidden player-only command {head!r} submitted by online coach {state.agent_id} at cycle {state.cycle}: {expr!r}"
        if violations is not None:
            violations.append({"agent": state.agent_id, "direction": "cmd", "cycle": state.cycle, "kind": head, "detail": msg})
        raise IllegalProtocolError(msg)

    no_primary = state.sense_body_count == 0 if state.role is AgentRole.PLAYER else state.see_global_count == 0

    if head == "init":
        # Player: (init <team> (version <ver>) [(goalie)])
        # Coach:  (init <team> [<coach_name>] (version <ver>))
        if len(expr) < 3:
            raise ProtocolDecodeError(f"Malformed cmd init: {expr!r}")
        team_name = str(expr[1])
        presence = 0
        coach_name: str | None = None
        if isinstance(expr[2], list) and len(expr[2]) == 2 and expr[2][0] == "version":
            version = _parse_float(expr[2][1], "cmd.init.version")
            tail = expr[3:]
        elif (
            state.role is AgentRole.ONLINE_COACH
            and len(expr) >= 4
            and isinstance(expr[2], str)
            and isinstance(expr[3], list)
            and len(expr[3]) == 2
            and expr[3][0] == "version"
        ):
            coach_name = str(expr[2])
            presence |= 1 << 1
            version = _parse_float(expr[3][1], "cmd.init.version")
            tail = expr[4:]
        else:
            raise ProtocolDecodeError(f"Malformed cmd init version: {expr!r}")

        if len(tail) == 1:
            if state.role is AgentRole.PLAYER and (tail[0] == ["goalie"] or tail[0] == "goalie"):
                presence |= 1 << 0
            else:
                raise ProtocolDecodeError(f"Unexpected cmd init flag for {state.role.name}: {tail[0]!r}")
        elif len(tail) > 1:
            raise ProtocolDecodeError(f"Excess args in cmd init: {expr!r}")

        state.protocol_version = version
        fields = pack_str(team_name) + pack_f64(version)
        if coach_name is not None:
            fields += pack_str(coach_name)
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
        phase = Phase.PARAM_SETUP if no_primary else Phase.CONTROL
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
        phase = Phase.PARAM_SETUP if no_primary else Phase.CONTROL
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
        # Coach sends (ear on) / (ear off); Player sends (ear (on|off [our|opp] [complete|partial]))
        if state.role is AgentRole.ONLINE_COACH and len(expr) == 2 and isinstance(expr[1], str) and not isinstance(expr[1], QuotedStr):
            if expr[1] not in EAR_MODE_MAP:
                raise ProtocolDecodeError(f"Unknown coach ear mode: {expr[1]!r}")
            fields = struct.pack("!B", EAR_MODE_MAP[expr[1]])
            presence = 0
        elif len(expr) == 2 and isinstance(expr[1], list) and (1 <= len(expr[1]) <= 3):
            sub = expr[1]
            if sub[0] not in EAR_MODE_MAP:
                raise ProtocolDecodeError(f"Unknown ear mode: {sub[0]!r}")
            mode = EAR_MODE_MAP[sub[0]]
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
            fields = b"".join(out)
        else:
            raise ProtocolDecodeError(f"Malformed ear for {state.role.name}: {expr!r}")

        phase = Phase.PARAM_SETUP if no_primary else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_EAR,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "eye":
        if len(expr) != 2 or not isinstance(expr[1], str) or expr[1] not in ON_OFF_MAP:
            raise ProtocolDecodeError(f"Malformed eye: {expr!r}")
        fields = struct.pack("!B", ON_OFF_MAP[expr[1]])
        phase = Phase.PARAM_SETUP if no_primary else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_EYE,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "team_names":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to team_names: {expr!r}")
        phase = Phase.PARAM_SETUP if no_primary else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_TEAM_NAMES,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "look":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to look: {expr!r}")
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_LOOK,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "check_ball":
        if len(expr) != 1:
            raise ProtocolDecodeError(f"Unexpected args to check_ball: {expr!r}")
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CHECK_BALL,
            presence_bitmap=0,
            fields_bytes=b"",
        )
    elif head == "change_player_type":
        if len(expr) != 3:
            raise ProtocolDecodeError(f"Malformed coach change_player_type: {expr!r}")
        unum = _parse_int(expr[1], "change_player_type.unum")
        if expr[2] == "goalie":
            fields = struct.pack("!BB", unum, 1)
            presence = 0
        else:
            ptype = _parse_int(expr[2], "change_player_type.type")
            fields = struct.pack("!BBi", unum, 0, ptype)
            presence = 1
        state.coach_substitutions_count += 1
        phase = Phase.PARAM_SETUP if no_primary else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_CHANGE_PLAYER_TYPE,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "team_graphic":
        if len(expr) != 2 or not isinstance(expr[1], list) or len(expr[1]) < 3:
            raise ProtocolDecodeError(f"Malformed team_graphic: {expr!r}")
        sub = expr[1]
        x = _parse_int(sub[0], "team_graphic.x")
        y = _parse_int(sub[1], "team_graphic.y")
        rows = [str(r) for r in sub[2:]]
        fields = struct.pack("!iiH", x, y, len(rows)) + b"".join(pack_str(r) for r in rows)
        phase = Phase.PARAM_SETUP if no_primary else Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_TEAM_GRAPHIC,
            presence_bitmap=0,
            fields_bytes=fields,
        )
    elif head == "say":
        if state.role is AgentRole.ONLINE_COACH:
            if len(expr) < 2:
                raise ProtocolDecodeError(f"Malformed coach say: {expr!r}")
            canonical = " ".join(serialize_sexpr(x) for x in expr[1:])
            state.say_count += 1
            phase = Phase.DECISION_CMD
            state.cmd_writer.write_record(
                cycle=state.cycle,
                stopped_count=state.stopped_count,
                phase=phase,
                message_ordinal=state.next_ordinal(Direction.CMD, phase),
                event_kind=EventKind.CMD_COACH_SAY,
                presence_bitmap=0,
                fields_bytes=pack_str(canonical),
            )
        else:
            if len(expr) < 2:
                raise ProtocolDecodeError(f"Malformed player say: {expr!r}")
            if len(expr) == 2 and isinstance(expr[1], QuotedStr):
                msg = str(expr[1])
            else:
                msg = " ".join(serialize_sexpr(x) for x in expr[1:])
            state.say_count += 1
            phase = Phase.DECISION_CMD
            state.cmd_writer.write_record(
                cycle=state.cycle,
                stopped_count=state.stopped_count,
                phase=phase,
                message_ordinal=state.next_ordinal(Direction.CMD, phase),
                event_kind=EventKind.CMD_SAY,
                presence_bitmap=0,
                fields_bytes=pack_str(msg),
            )
    elif head == "pointto":
        if len(expr) == 2 and expr[1] == "off":
            fields = struct.pack("!B", 0)
            presence = 0
        elif len(expr) == 3:
            dist = _parse_float(expr[1], "pointto.dist")
            direction = _parse_float(expr[2], "pointto.dir")
            fields = struct.pack("!Bdd", 1, dist, direction)
            presence = 1
        else:
            raise ProtocolDecodeError(f"Malformed pointto: {expr!r}")
        state.pointto_count += 1
        phase = Phase.DECISION_CMD
        state.cmd_writer.write_record(
            cycle=state.cycle,
            stopped_count=state.stopped_count,
            phase=phase,
            message_ordinal=state.next_ordinal(Direction.CMD, phase),
            event_kind=EventKind.CMD_POINTTO,
            presence_bitmap=presence,
            fields_bytes=fields,
        )
    elif head == "compression":
        if len(expr) != 2:
            raise ProtocolDecodeError(f"Malformed compression: {expr!r}")
        fields = struct.pack("!i", _parse_int(expr[1], "compression.level"))
        phase = Phase.PARAM_SETUP if no_primary else Phase.CONTROL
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
        raise ProtocolDecodeError(f"Unknown command {head!r} submitted by {state.agent_id}: {expr!r}")


def decode_capture_to_trace_v1(
    *,
    capture_path: Path,
    capture_summary: dict[str, Any],
    output_dir: Path,
) -> dict[str, Any]:
    """Decode raw_udp.bin into the 48 mandatory Trace v1 files (22 players + 2 coaches) in output_dir."""
    slot_to_agent: dict[int, str] = {}
    seen_agents: set[str] = set()
    for slot_info in capture_summary["slots"]:
        aid = slot_info.get("assigned_agent_id") or slot_info.get("assigned_player_id")
        if aid is None:
            raise ProtocolDecodeError(
                f"Slot {slot_info['slot_id']} ({slot_info['expected_label']}) never completed (init ...) handshake"
            )
        if aid in seen_agents:
            raise ProtocolDecodeError(f"Duplicate assigned agent ID: {aid}")
        seen_agents.add(aid)
        slot_to_agent[int(slot_info["slot_id"])] = aid

    if set(seen_agents) != set(EXPECTED_ROSTER):
        missing = sorted(set(EXPECTED_ROSTER) - seen_agents)
        extra = sorted(seen_agents - set(EXPECTED_ROSTER))
        raise ProtocolDecodeError(f"Incomplete 24-agent competition roster: missing={missing}, extra={extra}")

    output_dir.mkdir(parents=True, exist_ok=True)
    states: dict[int, AgentStreamState] = {}
    violations: list[dict[str, Any]] = []

    try:
        for slot_id, aid in slot_to_agent.items():
            side, unum, role = parse_agent_id(aid)
            obs_writer = TraceWriter(output_dir / f"{aid}.obs", side, unum, Direction.OBS, role)
            cmd_writer = TraceWriter(output_dir / f"{aid}.cmd", side, unum, Direction.CMD, role)
            states[slot_id] = AgentStreamState(
                agent_id=aid,
                side=side,
                uniform=unum,
                role=role,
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
                    decode_obs_expr(state, expr, violations=violations)
            elif dgram.direction == DIR_PLAYER_TO_SERVER:
                for expr in exprs:
                    decode_cmd_expr(state, expr, violations=violations)
            else:
                raise ProtocolDecodeError(f"Unknown capture direction: {dgram.direction}")
    finally:
        for st in states.values():
            st.obs_writer.close()
            st.cmd_writer.close()

    per_agent_stats: dict[str, Any] = {}
    total_player_say = 0
    total_player_pointto = 0
    total_coach_say = 0
    total_coach_subs = 0
    total_hear = 0

    for st in sorted(states.values(), key=lambda s: s.agent_id):
        if not st.initialized or not st.server_param_received or not st.player_param_received:
            raise ProtocolDecodeError(
                f"Agent {st.agent_id} incomplete setup: init={st.initialized}, "
                f"server_param={st.server_param_received}, player_param={st.player_param_received}"
            )
        if len(st.player_types_received) < 18:
            raise ProtocolDecodeError(
                f"Agent {st.agent_id} received only {len(st.player_types_received)}/18 player_type definitions"
            )
        if st.role is AgentRole.PLAYER:
            total_player_say += st.say_count
            total_player_pointto += st.pointto_count
        else:
            total_coach_say += st.say_count
            total_coach_subs += st.coach_substitutions_count
        total_hear += st.hear_count

        per_agent_stats[st.agent_id] = {
            "role": st.role.name,
            "protocol_version": st.protocol_version,
            "obs_records": st.obs_writer.record_count,
            "cmd_records": st.cmd_writer.record_count,
            "sense_body_count": st.sense_body_count,
            "see_global_count": st.see_global_count,
            "think_count": st.think_count,
            "done_count": st.done_count,
            "say_count": st.say_count,
            "pointto_count": st.pointto_count,
            "hear_count": st.hear_count,
            "coach_substitutions_count": st.coach_substitutions_count,
            "player_types_count": len(st.player_types_received),
            "final_cycle": st.cycle,
            "final_stopped_count": st.stopped_count,
        }

    return {
        "agents_decoded": len(per_agent_stats),
        "players_decoded": sum(1 for st in states.values() if st.role is AgentRole.PLAYER),
        "online_coaches_decoded": sum(1 for st in states.values() if st.role is AgentRole.ONLINE_COACH),
        "illegal_protocol_violations_count": len(violations),
        "illegal_protocol_violations_sample": violations[:25],
        "communication_summary": {
            "player_say_count": total_player_say,
            "player_pointto_count": total_player_pointto,
            "coach_say_count": total_coach_say,
            "coach_substitutions_count": total_coach_subs,
            "total_hear_count": total_hear,
        },
        "per_agent": per_agent_stats,
    }
