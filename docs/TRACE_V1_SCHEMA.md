# Trace v1 Binary Schema Specification

Normative binary stream format for the 44 mandatory player streams (`L01..L11.{obs,cmd}` and `R01..R11.{obs,cmd}`) required by **Profile E1** ([`SPEC.md`](SPEC.md) §6, [`TRACE_AND_HARNESS.md`](TRACE_AND_HARNESS.md) §3).

- **Byte order:** Network byte order (big-endian) for all multi-byte integers and IEEE-754 floats.
- **Floating-point encoding:** Exact 64-bit IEEE-754 binary64 (`!d`). Negative zero (`-0.0`) is preserved if explicitly encoded, and parsed text floats are encoded directly via `float(token)` -> `struct.pack("!d", val)` without rounding or formatting ambiguity.
- **Host timestamps:** **Strictly prohibited** inside Trace v1 streams. Wall-clock timestamps live only in separate diagnostics archives.
- **Fail-closed decoding:** Any unknown protocol message, unknown parameter key, unknown object flag, malformed token, trailing unparsed bytes, or forbidden silent-mode traffic (`say`, `pointto`, `fullstate`, `see_global`, non-`referee` `hear`, coach/trainer commands, server `error`) MUST fail decoding immediately.

---

## 1. Stream Header (16 bytes fixed)

Every `.obs` and `.cmd` file begins with an exact 16-byte header (`!8sHBBBBH`):

| Offset | Size | Type | Field | Allowed Values |
|---:|---:|---|---|---|
| 0 | 8 | `bytes` | `magic` | `b"LISANTR\x00"` |
| 8 | 2 | `uint16` | `schema_version` | `1` |
| 10 | 1 | `uint8` | `side` | `0` = Left (`L`), `1` = Right (`R`) |
| 11 | 1 | `uint8` | `uniform` | `1..11` |
| 12 | 1 | `uint8` | `direction` | `0` = Observation (`.obs`, S->P), `1` = Command (`.cmd`, P->S) |
| 13 | 1 | `uint8` | `reserved` | `0` |
| 14 | 2 | `uint16` | `header_flags` | `0` |

Files MUST contain at least one record after the header (empty or header-only files fail validation).

---

## 2. Record Framing

Each record consists of a 4-byte length prefix followed by the fixed 29-byte metadata envelope (`!QiIBHHQ`: 8 + 4 + 4 + 1 + 2 + 2 + 8 = 29 bytes) and typed payload:

| Field | Size | Type | Description |
|---|---:|---|---|
| `payload_length` | 4 | `uint32` | Byte length of the record body immediately following this prefix (`>= 29`). |
| `stream_index` | 8 | `uint64` | Zero-based monotonically increasing record index (`0, 1, 2, ...`). |
| `cycle` | 4 | `int32` | Signed simulation cycle. Pre-initialization sentinel: **`-1`** (`PRE_INIT_CYCLE`). |
| `stopped_count` | 4 | `uint32` | Stopped-cycle counter within `cycle` (`0` on normal cycle advance; increments on repeated `sense_body` with identical `cycle`). |
| `phase` | 1 | `uint8` | Event phase enum (see §3). |
| `message_ordinal` | 2 | `uint16` | Zero-based ordinal within `(cycle, stopped_count, phase)`. |
| `event_kind` | 2 | `uint16` | Event kind enum (see §4). |
| `presence_bitmap` | 8 | `uint64` | Bitmask indicating presence of optional top-level typed fields (`0` if none). |
| `fields` | var | typed | Ordered typed fields defined for `event_kind` (see §5). |

---

## 3. Event Phase Enum (`uint8`)

| Code | Name | Meaning |
|---:|---|---|
| `0` | `PRE_INIT` | Pre-registration client handshake (`(init ...)` command before server reply) |
| `1` | `INIT` | Server `(init <side> <unum> <play_mode>)` response |
| `2` | `PARAM_SETUP` | `server_param`, `player_param`, `player_type`, startup control commands & `ok` acks |
| `3` | `CONTROL` | Mid-match control acks (`ok`, `change_player_type`, `score`) |
| `4` | `AUDIO` | Legal `referee` auditory event (`hear`) |
| `5` | `BODY` | Proprioceptive sensor (`sense_body`) |
| `6` | `VISUAL` | Visual sensor (`see`) |
| `7` | `THINK` | Synchronous-mode decision trigger (`think`) |
| `8` | `DECISION_CMD` | Player gameplay / view / `done` commands submitted in a decision round |
| `9` | `DISCONNECT` | Shutdown / `(bye)` command |

---

## 4. Event Kind Enum (`uint16`)

### 4.1 Observations (`.obs`, `direction == 0`, range `0x0100..0x01FF`)

| Code | Name | Protocol v18 Source |
|---:|---|---|
| `0x0101` | `OBS_INIT` | `(init <side> <unum> <play_mode>)` |
| `0x0102` | `OBS_SERVER_PARAM` | `(server_param (<key> <val>) ...)` |
| `0x0103` | `OBS_PLAYER_PARAM` | `(player_param (<key> <val>) ...)` |
| `0x0104` | `OBS_PLAYER_TYPE` | `(player_type (id <int>) (<key> <val>) ...)` |
| `0x0105` | `OBS_SENSE_BODY` | `(sense_body <time> ...)` |
| `0x0106` | `OBS_SEE` | `(see <time> ...)` |
| `0x0107` | `OBS_HEAR_REFEREE` | `(hear <time> referee <msg>)` |
| `0x0108` | `OBS_THINK` | `(think)` |
| `0x0109` | `OBS_OK` | `(ok <subcommand> ...)` |
| `0x010A` | `OBS_CHANGE_PLAYER_TYPE` | `(change_player_type <unum> [<type>])` |
| `0x010B` | `OBS_SCORE` | `(score <time> <our_score> <opp_score>)` |
| `0x010C` | `OBS_WARNING` | `(warning <msg>)` |

### 4.2 Commands (`.cmd`, `direction == 1`, range `0x0200..0x02FF`)

| Code | Name | Protocol v18 Source |
|---:|---|---|
| `0x0201` | `CMD_INIT` | `(init <team_name> (version <ver>) [goalie])` |
| `0x0202` | `CMD_SYNCH_SEE` | `(synch_see)` |
| `0x0203` | `CMD_CLANG` | `(clang (ver <min> <max>))` |
| `0x0204` | `CMD_EAR` | `(ear (<on|off> [<our|opp>] [<complete|partial>]))` (only `off` permitted in E1) |
| `0x0205` | `CMD_COMPRESSION` | `(compression <level>)` |
| `0x0206` | `CMD_MOVE` | `(move <x> <y>)` |
| `0x0207` | `CMD_DASH` | `(dash <power> [<dir>])` |
| `0x0208` | `CMD_TURN` | `(turn <moment>)` |
| `0x0209` | `CMD_KICK` | `(kick <power> <dir>)` |
| `0x020A` | `CMD_TACKLE` | `(tackle <power_or_dir> [<foul_bool>])` |
| `0x020B` | `CMD_CATCH` | `(catch <dir>)` |
| `0x020C` | `CMD_TURN_NECK` | `(turn_neck <moment>)` |
| `0x020D` | `CMD_CHANGE_VIEW` | `(change_view <width> [<quality>])` |
| `0x020E` | `CMD_CHANGE_FOCUS` | `(change_focus <moment_dist> <moment_dir>)` |
| `0x020F` | `CMD_ATTENTIONTO` | `(attentionto <our|opp|off> [<unum>])` |
| `0x0210` | `CMD_DONE` | `(done)` |
| `0x0211` | `CMD_BYE` | `(bye)` |

### 4.3 Forbidden Events (Fail-Closed)

The following MUST NEVER appear in a valid Profile E1 Trace v1 stream and cause immediate fail-closed rejection during decoding and validation:
- `say` (`.cmd`), `pointto` (`.cmd`)
- `fullstate`, `see_global` (`.obs`)
- `hear` from any sender other than `referee` (`self`, numeric angle, `our`, `opp`, `online_coach_left`, `online_coach_right`, `coach`)
- `ear (on ...)` (enabling player communication audio)
- Coach/trainer/debug/unauthorized commands (`freeform`, `team_graphic`, `eye`, `look`, `check_ball`, `start`, `recover`, `change_mode`, `change_player_type` from player)
- Server `(error ...)` responses

---

## 5. Primitive & Event Field Layouts

### Primitives
- `str`: `uint16` byte length `N` followed by `N` UTF-8 bytes.
- `f64`: IEEE-754 big-endian binary64 (`!d`).
- `bool`: `uint8` (`0` = false, `1` = true).
- `param_val` (for `OBS_SERVER_PARAM`, `OBS_PLAYER_PARAM`, `OBS_PLAYER_TYPE`):
  - `uint16` entry count, then for each parameter in exact wire arrival order: `str` key + `uint8` value tag (`0=int64`, `1=f64`, `2=bool`, `3=str`) + typed value (`!q`, `!d`, `!B`, or `str`).
  - Preserving exact arrival order and typed values ensures lossless roundtrip fidelity and strict cross-runtime comparison between **D** and **T**.

### Event Field Schemas
- **`OBS_INIT`**: `uint8` side (`0=L, 1=R`), `uint8` unum (`1..11`), `str` play_mode.
- **`OBS_SERVER_PARAM` / `OBS_PLAYER_PARAM` / `OBS_PLAYER_TYPE`**: `param_map` (`uint16` count + `(str key, uint8 tag, typed val)` entries).
- **`OBS_SENSE_BODY`**:
  - `int32` time
  - `uint8` view_quality (`0=high, 1=low`), `uint8` view_width (`0=narrow, 1=normal, 2=wide`)
  - `f64` stamina, `f64` effort, `f64` stamina_capacity
  - `f64` speed_mag, `f64` speed_dir, `f64` head_angle
  - `uint32` counts: `kick`, `dash`, `turn`, `say`, `turn_neck`, `catch`, `move`, `change_view`
  - `uint32` arm_movable, `uint32` arm_expires, `f64` arm_target_dist, `f64` arm_target_dir, `uint32` arm_count
  - `uint8` focus_target_side (`0=none, 1=l, 2=r`), `uint8` focus_target_unum (`0` if none), `uint32` focus_count
  - `uint32` tackle_expires, `uint32` tackle_count
  - `uint8` collision_mask (`bit0=ball`, `bit1=player`, `bit2=post`)
  - `uint32` foul_charged, `uint8` foul_card (`0=none, 1=yellow, 2=red`)
  - Optional (`presence_bitmap & (1 << 0)`): `f64` focus_point_dist, `f64` focus_point_dir (protocol v18)
  - Optional (`presence_bitmap & (1 << 1)`): `uint32` change_focus_count (protocol v18)
- **`OBS_SEE`**:
  - `int32` time
  - `uint16` object_count, followed by `object_count` objects in exact wire order:
    - `uint8` obj_class (`0=ball`, `1=goal`, `2=flag`, `3=line`, `4=player`)
    - `uint8` obj_flags (`bit0=uppercase/behind`, `bit1=goalie`, `bit2=tackling 't'`, `bit3=kicking 'k'`)
    - `uint16` obj_presence_bitmap:
      - `bit0`: `name_str` (flag/goal/line descriptor or player team name)
      - `bit1`: `unum` (`uint8`)
      - `bit2`: `dist` (`f64`)
      - `bit3`: `dir` (`f64`)
      - `bit4`: `dist_chg` (`f64`) & `dir_chg` (`f64`)
      - `bit5`: `body_dir` (`f64`) & `head_dir` (`f64`)
      - `bit6`: `point_dir` (`f64`)
    - Ordered optional fields matching the set bits in `obj_presence_bitmap`.
- **`OBS_HEAR_REFEREE`**: `int32` time, `str` message.
- **`OBS_THINK`**: empty payload (0 bytes).
- **`OBS_OK`**: `str` subcommand, `uint16` arg_count, `arg_count` × `str` args.
- **`OBS_CHANGE_PLAYER_TYPE`**: `uint8` unum; optional (`presence_bitmap & 1`): `int32` player_type.
- **`OBS_SCORE`**: `int32` time, `int32` our_score, `int32` opp_score.
- **`OBS_WARNING`**: `str` message.
- **`CMD_INIT`**: `str` team_name, `f64` version; `presence_bitmap & 1` indicates `goalie` flag present.
- **`CMD_SYNCH_SEE`**: empty payload.
- **`CMD_CLANG`**: `int32` min_ver, `int32` max_ver.
- **`CMD_EAR`**: `uint8` mode (`0=off, 1=on`); optional (`bit0`): `uint8` team (`0=our, 1=opp`); optional (`bit1`): `uint8` kind (`0=complete, 1=partial`).
- **`CMD_COMPRESSION`**: `int32` level.
- **`CMD_MOVE`**: `f64` x, `f64` y.
- **`CMD_DASH`**: `f64` power; optional (`bit0`): `f64` dir.
- **`CMD_TURN`**: `f64` moment.
- **`CMD_KICK`**: `f64` power, `f64` dir.
- **`CMD_TACKLE`**: `f64` power_or_dir; optional (`bit0`): `bool` foul.
- **`CMD_CATCH`**: `f64` dir.
- **`CMD_TURN_NECK`**: `f64` moment.
- **`CMD_CHANGE_VIEW`**: `uint8` width (`0=narrow, 1=normal, 2=wide`); optional (`bit0`): `uint8` quality (`0=high, 1=low`).
- **`CMD_CHANGE_FOCUS`**: `f64` moment_dist, `f64` moment_dir.
- **`CMD_ATTENTIONTO`**: `uint8` mode (`0=off, 1=our, 2=opp`); optional (`bit0`): `uint8` unum.
- **`CMD_DONE`**: empty payload.
- **`CMD_BYE`**: empty payload.
