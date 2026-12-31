"""Unit tests for Trace v1 binary schema writer, reader, role validator, and offset mapper."""

from __future__ import annotations

import struct
import tempfile
import unittest
from pathlib import Path

from harness.trace_v1 import (
    HEADER_SIZE,
    PRE_INIT_CYCLE,
    AgentRole,
    Direction,
    EventKind,
    Phase,
    Side,
    TraceFormatError,
    TraceWriter,
    locate_offset_in_trace,
    pack_f64,
    pack_str,
    read_trace_file,
)


class TestTraceV1(unittest.TestCase):
    def test_player_roundtrip_and_ieee754_exact_bits(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "L01.cmd"
            with TraceWriter(p, Side.L, 1, Direction.CMD, AgentRole.PLAYER) as w:
                w.write_record(
                    cycle=PRE_INIT_CYCLE,
                    stopped_count=0,
                    phase=Phase.PRE_INIT,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_INIT,
                    presence_bitmap=1,
                    fields_bytes=pack_str("HELIOS_L") + pack_f64(18.0),
                )
                w.write_record(
                    cycle=1,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_TURN,
                    presence_bitmap=0,
                    fields_bytes=pack_f64(-0.0),
                )
                w.write_record(
                    cycle=1,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=1,
                    event_kind=EventKind.CMD_SAY,
                    presence_bitmap=0,
                    fields_bytes=pack_str("ball_here"),
                )
                w.write_record(
                    cycle=1,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=2,
                    event_kind=EventKind.CMD_POINTTO,
                    presence_bitmap=1,
                    fields_bytes=struct.pack("!Bdd", 1, 10.5, -30.0),
                )
                w.write_record(
                    cycle=1,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=3,
                    event_kind=EventKind.CMD_DONE,
                    presence_bitmap=0,
                    fields_bytes=b"",
                )

            hdr, recs, spans = read_trace_file(
                p,
                expected_side=Side.L,
                expected_uniform=1,
                expected_direction=Direction.CMD,
                expected_role=AgentRole.PLAYER,
            )
            self.assertEqual(hdr.agent_id, "L01")
            self.assertEqual(hdr.agent_role, AgentRole.PLAYER)
            self.assertEqual(len(recs), 5)
            self.assertEqual(recs[0].cycle, PRE_INIT_CYCLE)
            self.assertEqual(recs[1].fields_bytes, struct.pack("!d", -0.0))
            self.assertNotEqual(recs[1].fields_bytes, struct.pack("!d", 0.0))

            mid_offset = spans[1][0] + 10
            loc = locate_offset_in_trace(p, mid_offset)
            self.assertEqual(loc["agent"], "L01")
            self.assertEqual(loc["role"], "PLAYER")
            self.assertEqual(loc["cycle"], 1)
            self.assertEqual(loc["phase"], "DECISION_CMD")
            self.assertEqual(loc["event_kind"], "CMD_TURN")
            self.assertEqual(loc["stream_index"], 1)

    def test_online_coach_header_and_role_enforcement(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "LC.cmd"
            with TraceWriter(p, Side.L, 0, Direction.CMD, AgentRole.ONLINE_COACH) as w:
                w.write_record(
                    cycle=PRE_INIT_CYCLE,
                    stopped_count=0,
                    phase=Phase.PRE_INIT,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_INIT,
                    presence_bitmap=0,
                    fields_bytes=pack_str("HELIOS_L") + pack_f64(18.0),
                )
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.PARAM_SETUP,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_EYE,
                    presence_bitmap=0,
                    fields_bytes=struct.pack("!B", 1),
                )
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.PARAM_SETUP,
                    message_ordinal=1,
                    event_kind=EventKind.CMD_CHANGE_PLAYER_TYPE,
                    presence_bitmap=1,
                    fields_bytes=struct.pack("!BBi", 2, 0, 7),
                )
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_DONE,
                    presence_bitmap=0,
                    fields_bytes=b"",
                )
                # Player-only command rejected on coach stream
                with self.assertRaises(TraceFormatError):
                    w.write_record(
                        cycle=0,
                        stopped_count=0,
                        phase=Phase.DECISION_CMD,
                        message_ordinal=1,
                        event_kind=EventKind.CMD_DASH,
                        presence_bitmap=0,
                        fields_bytes=pack_f64(100.0),
                    )

            hdr, recs, _ = read_trace_file(
                p,
                expected_side=Side.L,
                expected_uniform=0,
                expected_direction=Direction.CMD,
                expected_role=AgentRole.ONLINE_COACH,
            )
            self.assertEqual(hdr.agent_id, "LC")
            self.assertEqual(hdr.agent_role, AgentRole.ONLINE_COACH)
            self.assertEqual(len(recs), 4)

            # Coach-only observation rejected on player stream
            p_obs = Path(tmp) / "L02.obs"
            with TraceWriter(p_obs, Side.L, 2, Direction.OBS, AgentRole.PLAYER) as w_obs:
                with self.assertRaises(TraceFormatError):
                    w_obs.write_record(
                        cycle=1,
                        stopped_count=0,
                        phase=Phase.VISUAL,
                        message_ordinal=0,
                        event_kind=EventKind.OBS_SEE_GLOBAL,
                        presence_bitmap=0,
                        fields_bytes=struct.pack("!iH", 1, 0),
                    )

    def test_rejects_empty_and_header_only_files(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            empty = Path(tmp) / "L01.obs"
            empty.write_bytes(b"")
            with self.assertRaises(TraceFormatError):
                read_trace_file(empty)

            hdr_only = Path(tmp) / "L02.obs"
            with TraceWriter(hdr_only, Side.L, 2, Direction.OBS, AgentRole.PLAYER):
                pass
            self.assertEqual(hdr_only.stat().st_size, HEADER_SIZE)
            with self.assertRaises(TraceFormatError):
                read_trace_file(hdr_only)

    def test_rejects_truncated_and_trailing_garbage(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "R05.cmd"
            with TraceWriter(p, Side.R, 5, Direction.CMD, AgentRole.PLAYER) as w:
                w.write_record(
                    cycle=0,
                    stopped_count=0,
                    phase=Phase.DECISION_CMD,
                    message_ordinal=0,
                    event_kind=EventKind.CMD_DONE,
                    presence_bitmap=0,
                    fields_bytes=b"",
                )
            raw = p.read_bytes()

            trunc = Path(tmp) / "R05_trunc.cmd"
            trunc.write_bytes(raw[:-1])
            with self.assertRaises(TraceFormatError):
                read_trace_file(trunc)

            extra = Path(tmp) / "R05_extra.cmd"
            extra.write_bytes(raw + b"\x00")
            with self.assertRaises(TraceFormatError):
                read_trace_file(extra)

    def test_rejects_direction_mismatch(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "L03.obs"
            with TraceWriter(p, Side.L, 3, Direction.OBS, AgentRole.PLAYER) as w:
                with self.assertRaises(TraceFormatError):
                    w.write_record(
                        cycle=0,
                        stopped_count=0,
                        phase=Phase.DECISION_CMD,
                        message_ordinal=0,
                        event_kind=EventKind.CMD_DONE,
                        presence_bitmap=0,
                        fields_bytes=b"",
                    )


if __name__ == "__main__":
    unittest.main()
