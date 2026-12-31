"""Unit tests for independent Protocol v18 s-expression parser & role-scoped fail-closed decoder."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from harness.protocol_decoder import (
    AgentStreamState,
    IllegalProtocolError,
    ProtocolDecodeError,
    decode_cmd_expr,
    decode_obs_expr,
    parse_sexprs,
)
from harness.trace_v1 import (
    PRE_INIT_CYCLE,
    AgentRole,
    Direction,
    EventKind,
    Side,
    TraceWriter,
    parse_agent_id,
    read_trace_file,
)

SAMPLE_SENSE_BODY = (
    b"(sense_body 12 (view_mode high normal) (stamina 7950.5 1 130600) "
    b"(speed 0.42 -15.5) (head_angle -22) (kick 1) (dash 10) (turn 3) (say 2) "
    b"(turn_neck 2) (catch 0) (move 1) (change_view 1) (change_focus 0) "
    b"(arm (movable 0) (expires 0) (target 12.5 -30.0) (count 1)) "
    b"(focus (target none) (count 0)) (tackle (expires 0) (count 0)) "
    b"(collision (ball) (player)) (foul (charged 0) (card none)) (focus_point 5.5 10.0))\x00"
)

SAMPLE_SEE = (
    b'(see 12 ((b) 14.3 -5 0.12 -0.04) ((g r) 52.5 0) ((f c t) 34.1 -45) '
    b'((l r) 52.5 90) ((p "HELIOS_R" 1 goalie) 48.2 2 0 0 180 0 45 k) ((B) -120))\x00'
)

SAMPLE_SEE_GLOBAL = (
    b'(see_global 12 ((g l) -52.5 0) ((g r) 52.5 0) ((b) 1.25 -3.5 0.4 0.1) '
    b'((p "HELIOS_L" 1 goalie) -50 0 0 0 0 0) '
    b'((p "HELIOS_R" 9) 10.5 -2.2 0.3 -0.1 175 -10 30 k y))\x00'
)


class TestProtocolDecoder(unittest.TestCase):
    def _make_state(self, tmp: Path, aid: str = "L01") -> AgentStreamState:
        side, unum, role = parse_agent_id(aid)
        obs_w = TraceWriter(tmp / f"{aid}.obs", side, unum, Direction.OBS, role)
        cmd_w = TraceWriter(tmp / f"{aid}.cmd", side, unum, Direction.CMD, role)
        return AgentStreamState(
            agent_id=aid, side=side, uniform=unum, role=role, obs_writer=obs_w, cmd_writer=cmd_w
        )

    def test_legal_player_v18_roundtrip_including_comms_and_pointto(self) -> None:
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
                # Legal ear (on our complete) and (off opp)
                for expr in parse_sexprs(b"(synch_see)(clang (ver 7 8))(ear (on our complete))(ear (off opp))\x00"):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(ok synch_see)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(SAMPLE_SENSE_BODY):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(SAMPLE_SEE):
                    decode_obs_expr(st, expr)
                # All legal competition hear forms delivered to a player
                for raw_hear in (
                    b"(hear 12 referee kick_off_l)\x00",
                    b'(hear 12 self "abc123")\x00',
                    b'(hear 12 -45 our 7 "pass_me")\x00',
                    b'(hear 12 30 opp "cover")\x00',
                    b"(hear 12 our 7)\x00",
                    b"(hear 12 opp)\x00",
                    b'(hear 12 online_coach_left (freeform "press_high"))\x00',
                    b'(hear 12 online_coach_right "defend")\x00',
                ):
                    for expr in parse_sexprs(raw_hear):
                        decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(think)\x00"):
                    decode_obs_expr(st, expr)
                # Multi-command datagram including legal say & pointto
                for expr in parse_sexprs(
                    b'(dash 100 0)(turn_neck -10)(say "b1234")(pointto 15.5 -20)(pointto off)(done)\x00'
                ):
                    decode_cmd_expr(st, expr)
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()

            _, obs_recs, _ = read_trace_file(
                tmp / "L01.obs",
                expected_side=Side.L,
                expected_uniform=1,
                expected_direction=Direction.OBS,
                expected_role=AgentRole.PLAYER,
            )
            _, cmd_recs, _ = read_trace_file(
                tmp / "L01.cmd",
                expected_side=Side.L,
                expected_uniform=1,
                expected_direction=Direction.CMD,
                expected_role=AgentRole.PLAYER,
            )

            self.assertEqual(cmd_recs[0].cycle, PRE_INIT_CYCLE)
            self.assertEqual(cmd_recs[0].event_kind, EventKind.CMD_INIT)
            self.assertEqual(cmd_recs[0].presence_bitmap, 1)  # goalie bit
            self.assertEqual(
                [r.event_kind for r in cmd_recs[-6:]],
                [
                    EventKind.CMD_DASH,
                    EventKind.CMD_TURN_NECK,
                    EventKind.CMD_SAY,
                    EventKind.CMD_POINTTO,
                    EventKind.CMD_POINTTO,
                    EventKind.CMD_DONE,
                ],
            )
            self.assertEqual(sum(1 for r in obs_recs if r.event_kind is EventKind.OBS_HEAR), 8)
            sb_rec = next(r for r in obs_recs if r.event_kind is EventKind.OBS_SENSE_BODY)
            self.assertEqual(sb_rec.cycle, 12)
            self.assertEqual(sb_rec.presence_bitmap, 0x3)

    def test_legal_online_coach_v18_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            st = self._make_state(tmp, "LC")
            try:
                for expr in parse_sexprs(b"(init HELIOS_L (version 18))\x00"):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(init l ok)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(server_param (goal_width 14.02))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(player_param (player_types 18))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(player_type (id 0) (player_speed_max 1.05))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(eye on)(ear on)(team_names)\x00"):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(ok eye on)(ok ear on)(ok team_names (team l HELIOS_L) (team r HELIOS_R))\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b'(clang (ver (p "HELIOS_L" 2) 7 8))\x00'):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(SAMPLE_SEE_GLOBAL):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b'(hear 12 (p "HELIOS_L" 5) "ball_ok")\x00'):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(hear 12 referee play_on)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(b"(think)\x00"):
                    decode_obs_expr(st, expr)
                for expr in parse_sexprs(
                    b'(change_player_type 2 5)(say (freeform "switch_wing"))(team_graphic (0 0 "8 8 1 1" "a"))(done)\x00'
                ):
                    decode_cmd_expr(st, expr)
                for expr in parse_sexprs(b"(ok change_player_type 2 5)(ok say)\x00"):
                    decode_obs_expr(st, expr)
            finally:
                st.obs_writer.close()
                st.cmd_writer.close()

            hdr_o, obs_recs, _ = read_trace_file(
                tmp / "LC.obs",
                expected_side=Side.L,
                expected_uniform=0,
                expected_direction=Direction.OBS,
                expected_role=AgentRole.ONLINE_COACH,
            )
            hdr_c, cmd_recs, _ = read_trace_file(
                tmp / "LC.cmd",
                expected_side=Side.L,
                expected_uniform=0,
                expected_direction=Direction.CMD,
                expected_role=AgentRole.ONLINE_COACH,
            )
            self.assertEqual(hdr_o.agent_id, "LC")
            self.assertEqual(hdr_c.agent_id, "LC")
            self.assertIn(EventKind.OBS_COACH_INIT, [r.event_kind for r in obs_recs])
            self.assertIn(EventKind.OBS_SEE_GLOBAL, [r.event_kind for r in obs_recs])
            self.assertIn(EventKind.OBS_CLANG_VER, [r.event_kind for r in obs_recs])
            self.assertIn(EventKind.CMD_CHANGE_PLAYER_TYPE, [r.event_kind for r in cmd_recs])
            self.assertIn(EventKind.CMD_COACH_SAY, [r.event_kind for r in cmd_recs])
            self.assertIn(EventKind.CMD_TEAM_GRAPHIC, [r.event_kind for r in cmd_recs])
            self.assertEqual(st.coach_substitutions_count, 1)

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

    def test_fail_closed_on_illegal_and_cross_role_traffic(self) -> None:
        forbidden_player_cmds = [
            b'(freeform "attack")',
            b"(change_player_type 2 5)",
            b"(eye on)",
            b"(team_names)",
            b"(start)",
            b"(recover)",
            b"(change_mode play_on)",
        ]
        forbidden_player_obs = [
            b"(fullstate 1 (pmode play_on))",
            b"(see_global 1 ((b) 0 0 0 0))",
            b'(hear 5 coach "trainer_msg")',
            b"(error illegal_command_form)",
            b"(ok eye on)",
        ]
        forbidden_coach_cmds = [
            b"(dash 100)",
            b"(kick 50 0)",
            b"(pointto 10 20)",
            b"(start)",
            b"(recover)",
            b"(change_mode play_on)",
        ]
        forbidden_coach_obs = [
            b"(fullstate 1 (pmode play_on))",
            b"(sense_body 1 (view_mode high normal))",
            b"(see 1 ((b) 10 0))",
            b'(hear 5 coach "trainer_msg")',
            b"(error said_too_many_freeform_messages)",
        ]
        with tempfile.TemporaryDirectory() as tmp_s:
            tmp = Path(tmp_s)
            p_st = self._make_state(tmp, "L04")
            c_st = self._make_state(tmp, "RC")
            try:
                for raw in forbidden_player_cmds:
                    with self.subTest(player_cmd=raw):
                        with self.assertRaises(IllegalProtocolError):
                            decode_cmd_expr(p_st, parse_sexprs(raw)[0])
                for raw in forbidden_player_obs:
                    with self.subTest(player_obs=raw):
                        with self.assertRaises(IllegalProtocolError):
                            decode_obs_expr(p_st, parse_sexprs(raw)[0])
                for raw in forbidden_coach_cmds:
                    with self.subTest(coach_cmd=raw):
                        with self.assertRaises(IllegalProtocolError):
                            decode_cmd_expr(c_st, parse_sexprs(raw)[0])
                for raw in forbidden_coach_obs:
                    with self.subTest(coach_obs=raw):
                        with self.assertRaises(IllegalProtocolError):
                            decode_obs_expr(c_st, parse_sexprs(raw)[0])
            finally:
                p_st.obs_writer.close()
                p_st.cmd_writer.close()
                c_st.obs_writer.close()
                c_st.cmd_writer.close()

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
