"""Unit tests for independent Protocol v18 s-expression parser & fail-closed decoder."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from harness.protocol_decoder import (
    ForbiddenTrafficError,
    PlayerStreamState,
    ProtocolDecodeError,
    decode_cmd_expr,
    decode_obs_expr,
    parse_sexprs,
)
from harness.trace_v1 import (
    PRE_INIT_CYCLE,
    Direction,
    EventKind,
    Side,
    TraceWriter,
    read_trace_file,
)

SAMPLE_SENSE_BODY = (
    b"(sense_body 12 (view_mode high normal) (stamina 7950.5 1 130600) "
    b"(speed 0.42 -15.5) (head_angle -22) (kick 1) (dash 10) (turn 3) (say 0) "
    b"(turn_neck 2) (catch 0) (move 1) (change_view 1) (change_focus 0) "
    b"(arm (movable 0) (expires 0) (target 0 0) (count 0)) "
    b"(focus (target none) (count 0)) (tackle (expires 0) (count 0)) "
    b"(collision (ball) (player)) (foul (charged 0) (card none)) (focus_point 5.5 10.0))\x00"
)

SAMPLE_SEE = (
    b'(see 12 ((b) 14.3 -5 0.12 -0.04) ((g r) 52.5 0) ((f c t) 34.1 -45) '
    b'((l r) 52.5 90) ((p "HELIOS_R" 1 goalie) 48.2 2 0 0 180 0 k) ((B) -120))\x00'
)


class TestProtocolDecoder(unittest.TestCase):
    def _make_state(self, tmp: Path, pid: str = "L01") -> PlayerStreamState:
        side = Side.from_str(pid[0])
        unum = int(pid[1:])
        obs_w = TraceWriter(tmp / f"{pid}.obs", side, unum, Direction.OBS)
        cmd_w = TraceWriter(tmp / f"{pid}.cmd", side, unum, Direction.CMD)
        return PlayerStreamState(player_id=pid, side=side, uniform=unum, obs_writer=obs_w, cmd_writer=cmd_w)

    def test_legal_v18_roundtrip_and_multi_cmd_datagram(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            st = self._make_state(tmp, "L01")
            try:
                for expr in parse_sexprs(b"(init HELIOS_L (version 18) (goalie))\x00"):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(init l 1 before_kick_off)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b'(server_param (goal_width 14.02) (auto_mode 1) (log_date_format "%Y-"))\x00'):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(player_param (player_types 18) (random_seed -1))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(player_type (id 0) (player_speed_max 1.05))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(synch_see)(clang (ver 7 8))(ear (off opp))\x00"):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(ok synch_see)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(SAMPLE_SENSE_BODY):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(SAMPLE_SEE):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(hear 12 referee kick_off_l)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(think)\x00"):
                    decode_obs_expr(st, expr)
                # Multi-command single UDP datagram
                for expr in parse_sexprs(b"(dash 100 0)(turn_neck -10)(change_view narrow high)(change_focus 5 -2)(done)\x00"):
                    decode_cmd_expr(st, expr)
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()

            _, obs_recs, _ = read_trace_file(tmp / "L01.obs", expected_side=Side.L, expected_uniform=1, expected_direction=Direction.OBS)
            _, cmd_recs, _ = read_trace_file(tmp / "L01.cmd", expected_side=Side.L, expected_uniform=1, expected_direction=Direction.CMD)

            self.assertEqual(cmd_recs[0].cycle, PRE_INIT_CYCLE)
            self.assertEqual(cmd_recs[0].event_kind, EventKind.CMD_INIT)
            self.assertEqual(cmd_recs[0].presence_bitmap, 1)  # goalie bit
            self.assertEqual([r.event_kind for r in cmd_recs[-5:]], [
                EventKind.CMD_DASH,
                EventKind.CMD_TURN_NECK,
                EventKind.CMD_CHANGE_VIEW,
                EventKind.CMD_CHANGE_FOCUS,
                EventKind.CMD_DONE,
            ])
            self.assertEqual([r.message_ordinal for r in cmd_recs[-5:]], [0, 1, 2, 3, 4])

            sb_rec = next(r for r in obs_recs if r.event_kind is EventKind.OBS_SENSE_BODY)
            self.assertEqual(sb_rec.cycle, 12)
            self.assertEqual(sb_rec.presence_bitmap, 0x3)  # v18 focus_point + change_focus present

    def test_stopped_cycle_counter_increments(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            st = self._make_state(tmp, "R02")
            try:
                decode_obs_expr(st, parse_sexprs(b"(init r 2 before_kick_off)")[0])
                sb0 = SAMPLE_SENSE_BODY.replace(b"(sense_body 12 ", b"(sense_body 0 ")
                decode_obs_expr(st, parse_sexprs(sb0)[0])
                decode_obs_expr(st, parse_sexprs(sb0)[0])
                decode_obs_expr(st, parse_sexprs(sb0)[0])
                decode_obs_expr(st, parse_sexprs(SAMPLE_SENSE_BODY)[0])
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()

            _, obs_recs, _ = read_trace_file(tmp / "R02.obs")
            sbs = [r for r in obs_recs if r.event_kind is EventKind.OBS_SENSE_BODY]
            self.assertEqual([(r.cycle, r.stopped_count) for r in sbs], [(0, 0), (0, 1), (0, 2), (12, 0)])

    def test_fail_closed_on_forbidden_traffic(self) -> None:
        forbidden_cmds = [
            b'(say "hello")',
            b"(pointto 10 45)",
            b"(pointto off)",
            b"(ear (on our complete))",
            b'(freeform "attack")',
            b"(change_player_type 2 5)",
            b"(eye on)",
        ]
        forbidden_obs = [
            b"(fullstate 1 (pmode play_on))",
            b"(see_global 1 ((b) 0 0 0 0))",
            b'(hear 5 45 "pass")',
            b'(hear 5 self "pass")',
            b'(hear 5 online_coach_left "advice")',
            b"(error illegal_command_form)",
            b"(ok eye on)",
        ]
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            st = self._make_state(tmp, "L04")
            try:
                for raw in forbidden_cmds:
                    with self.subTest(cmd=raw):
                        with self.assertRaises(ForbiddenTrafficError):
                            decode_cmd_expr(st, parse_sexprs(raw)[0])
                for raw in forbidden_obs:
                    with self.subTest(obs=raw):
                        with self.assertRaises(ForbiddenTrafficError):
                            decode_obs_expr(st, parse_sexprs(raw)[0])
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()

    def test_fail_closed_on_unknown_messages_and_malformed_sexprs(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            st = self._make_state(tmp, "L05")
            try:
                with self.assertRaises(ProtocolDecodeError):
                    decode_cmd_expr(st, parse_sexprs(b"(mystery_cmd 1 2)")[0])
                with self.assertRaises(ProtocolDecodeError):
                    decode_obs_expr(st, parse_sexprs(b"(mystery_obs 1 2)")[0])
                with self.assertRaises(ProtocolDecodeError):
                    parse_sexprs(b"(dash 100")
                with self.assertRaises(ProtocolDecodeError):
                    parse_sexprs(b"(dash 100) trailing")
                with self.assertRaises(ProtocolDecodeError):
                    parse_sexprs(b"(dash 100)\x00(turn 0)")
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()


if __name__ == "__main__":
    unittest.main()
