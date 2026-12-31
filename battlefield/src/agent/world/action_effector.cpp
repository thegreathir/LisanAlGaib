#include "action_effector.hpp"

#include "body_sensor.hpp"
#include "player_agent.hpp"
#include "see_state.hpp"
#include "world_model.hpp"

#include <algorithm>
#include <cmath>

namespace lisan_al_gaib::agent::iso {

namespace {

double conserve_dash_power(const WorldModel& world, double power, double rel_dir) {
    const ServerParam& param = world.serverParam();
    power = param.normalizeDashPower(power);
    rel_dir = param.discretizeDashAngle(param.normalizeDashAngle(rel_dir));

    const bool back_dash = (power < 0.0);
    const double required_stamina = back_dash ? power * -2.0 : power;
    const double available_stamina = world.self().stamina() + world.self().playerType().extraStamina();

    if (available_stamina < required_stamina) {
        power = available_stamina;
        if (back_dash) power *= -0.5;
    }

    const double dir_rate = param.dashDirRate(rel_dir);
    double accel_mag = std::fabs(power * dir_rate * world.self().dashRate());
    if (back_dash) rel_dir += 180.0;
    const AngleDeg accel_angle = world.self().body() + rel_dir;

    world.self().playerType().normalizeAccel(world.self().vel(), accel_angle, &accel_mag);

    power = accel_mag / world.self().dashRate() / dir_rate;
    if (back_dash) power *= -1.0;
    return param.normalizeDashPower(power);
}

} // namespace

ActionEffector::ActionEffector(const PlayerAgent& agent) : M_agent(agent) {
    resetAll();
}

void ActionEffector::resetAll() {
    clearAllCommands();
    for (int i = 0; i <= PlayerCommand::ILLEGAL; ++i) {
        M_command_counter[i] = 0;
    }
    M_last_action_time.assign(0, 0);
    reset();
    M_tackle_foul = false;
}

void ActionEffector::reset() {
    M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
    M_last_body_command_type[1] = PlayerCommand::ILLEGAL;
    M_done_turn_neck = false;
    M_say_message.clear();
    M_kick_accel.assign(0.0, 0.0);
    M_kick_accel_error.assign(0.0, 0.0);
    M_turn_actual = 0.0;
    M_turn_error = 0.0;
    M_dash_accel.assign(0.0, 0.0);
    M_dash_rotation = 0.0;
    M_dash_power = 0.0;
    M_left_dash_power = 0.0;
    M_right_dash_power = 0.0;
    M_move_pos.assign(0.0, 0.0);
    M_catch_time.assign(0, 0);
    M_tackle_power = 0.0;
    M_tackle_dir = 0.0;
    M_turn_neck_moment = 0.0;
    M_pointto_pos.assign(0.0, 0.0);
}

void ActionEffector::incCommandCount(PlayerCommand::Type type) {
    if (type < PlayerCommand::INIT || PlayerCommand::ILLEGAL <= type) return;
    M_command_counter[type] += 1;
}

void ActionEffector::checkCommandCount(const BodySensor& sense) {
    if (sense.kickCount() != M_command_counter[PlayerCommand::KICK]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_kick_accel.assign(0.0, 0.0);
        M_kick_accel_error.assign(0.0, 0.0);
        M_command_counter[PlayerCommand::KICK] = sense.kickCount();
    }
    if (sense.turnCount() != M_command_counter[PlayerCommand::TURN]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_turn_actual = 0.0;
        M_turn_error = 0.0;
        M_command_counter[PlayerCommand::TURN] = sense.turnCount();
    }
    if (sense.dashCount() != M_command_counter[PlayerCommand::DASH]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_dash_accel.assign(0.0, 0.0);
        M_dash_rotation = 0.0;
        M_dash_power = 0.0;
        M_left_dash_power = 0.0;
        M_right_dash_power = 0.0;
        M_command_counter[PlayerCommand::DASH] = sense.dashCount();
    }
    if (sense.moveCount() != M_command_counter[PlayerCommand::MOVE]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_move_pos.invalidate();
        M_command_counter[PlayerCommand::MOVE] = sense.moveCount();
    }
    if (sense.catchCount() != M_command_counter[PlayerCommand::CATCH]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_command_counter[PlayerCommand::CATCH] = sense.catchCount();
    }
    if (sense.tackleCount() != M_command_counter[PlayerCommand::TACKLE]) {
        M_last_body_command_type[0] = PlayerCommand::ILLEGAL;
        M_tackle_power = 0.0;
        M_tackle_dir = 0.0;
        M_tackle_foul = false;
        M_command_counter[PlayerCommand::TACKLE] = sense.tackleCount();
    }
    if (sense.turnNeckCount() != M_command_counter[PlayerCommand::TURN_NECK]) {
        M_done_turn_neck = false;
        M_turn_neck_moment = 0.0;
        M_command_counter[PlayerCommand::TURN_NECK] = sense.turnNeckCount();
    }
    if (sense.changeViewCount() != M_command_counter[PlayerCommand::CHANGE_VIEW]) {
        M_command_counter[PlayerCommand::CHANGE_VIEW] = sense.changeViewCount();
    }
    if (sense.changeFocusCount() != M_command_counter[PlayerCommand::CHANGE_FOCUS]) {
        M_command_counter[PlayerCommand::CHANGE_FOCUS] = sense.changeFocusCount();
    }
    if (sense.sayCount() != M_command_counter[PlayerCommand::SAY]) {
        M_command_counter[PlayerCommand::SAY] = sense.sayCount();
    }
    if (sense.pointtoCount() != M_command_counter[PlayerCommand::POINTTO]) {
        M_command_counter[PlayerCommand::POINTTO] = sense.pointtoCount();
    }
    if (sense.attentiontoCount() != M_command_counter[PlayerCommand::ATTENTIONTO]) {
        M_command_counter[PlayerCommand::ATTENTIONTO] = sense.attentiontoCount();
    }
}

void ActionEffector::makeCommands(std::vector<protocol::CmdPayload>& out_cmds) {
    M_last_body_command_type[1] = M_last_body_command_type[0];
    M_last_action_time = M_agent.world().time();

    if (M_command_body.has_value()) {
        M_last_body_command_type[0] = M_command_body->cmd_type;
        if (M_last_body_command_type[0] == PlayerCommand::CATCH) {
            M_catch_time = M_agent.world().time();
        }
        out_cmds.push_back(M_command_body->payload);
        incCommandCount(M_command_body->cmd_type);
        M_command_body.reset();
    } else {
        if (!M_agent.world().self().isFrozen()) {
            out_cmds.push_back(protocol::CmdTurn{0.0});
            incCommandCount(PlayerCommand::TURN);
        }
    }

    if (M_command_turn_neck.has_value()) {
        M_done_turn_neck = true;
        out_cmds.push_back(protocol::CmdTurnNeck{wire_round_g6(M_command_turn_neck->M_moment)});
        incCommandCount(PlayerCommand::TURN_NECK);
        M_command_turn_neck.reset();
    }

    if (M_command_change_view.has_value()) {
        protocol::CmdChangeView cv;
        cv.width = M_command_change_view->M_width.to_protocol();
        if (!M_agent.seeState().synchSeeMode()) {
            cv.quality = M_command_change_view->M_quality.to_protocol();
        }
        out_cmds.push_back(cv);
        incCommandCount(PlayerCommand::CHANGE_VIEW);
        M_command_change_view.reset();
    }

    if (M_command_change_focus.has_value()) {
        out_cmds.push_back(protocol::CmdChangeFocus{
            wire_round_g6(M_command_change_focus->M_moment_dist),
            wire_round_g6(M_command_change_focus->M_moment_dir)
        });
        incCommandCount(PlayerCommand::CHANGE_FOCUS);
        M_command_change_focus.reset();
    }

    if (M_command_pointto.has_value()) {
        protocol::CmdPointto pt;
        if (M_command_pointto->M_on) {
            pt.mode = 1;
            pt.target = protocol::CmdPointto::Target{
                wire_round_g6(M_command_pointto->M_dist),
                wire_round_g6(M_command_pointto->M_dir)
            };
        } else {
            pt.mode = 0;
        }
        out_cmds.push_back(pt);
        incCommandCount(PlayerCommand::POINTTO);
        M_command_pointto.reset();
    }

    if (M_command_attentionto.has_value()) {
        protocol::CmdAttentionto att;
        if (M_command_attentionto->M_side == PendingAttentiontoCmd::OUR) {
            att.mode = protocol::AttentionMode::Our;
            att.unum = static_cast<std::uint8_t>(M_command_attentionto->M_number);
        } else if (M_command_attentionto->M_side == PendingAttentiontoCmd::OPP) {
            att.mode = protocol::AttentionMode::Opp;
            att.unum = static_cast<std::uint8_t>(M_command_attentionto->M_number);
        } else {
            att.mode = protocol::AttentionMode::Off;
        }
        out_cmds.push_back(att);
        incCommandCount(PlayerCommand::ATTENTIONTO);
        M_command_attentionto.reset();
    }

    if (M_agent.world().serverParam().synchMode()) {
        out_cmds.push_back(protocol::CmdDone{});
    }

    makeSayCommand();
    if (M_command_say.has_value()) {
        out_cmds.push_back(protocol::CmdSay{M_command_say->M_message});
        incCommandCount(PlayerCommand::SAY);
    }
}

void ActionEffector::clearAllCommands() {
    M_command_body.reset();
    M_command_turn_neck.reset();
    M_command_change_view.reset();
    M_command_change_focus.reset();
    M_command_pointto.reset();
    M_command_attentionto.reset();
    M_command_say.reset();
    M_say_message_cont.clear();
}

void ActionEffector::setKick(const double& power, const AngleDeg& rel_dir) {
    const ServerParam& SP = M_agent.world().serverParam();
    double command_power = power;
    if (command_power > SP.maxPower() + 0.01) command_power = SP.maxPower();
    if (command_power < 0.0) command_power = 0.0;
    command_power = std::rint(command_power * 1000.0) * 0.001;

    M_command_body = PendingBodyCmd{
        PlayerCommand::KICK,
        protocol::CmdKick{wire_round_g6(command_power), wire_round_g6(rel_dir.degree())}
    };

    M_kick_accel.setPolar(
        command_power * M_agent.world().self().kickRate(),
        M_agent.world().self().body() + rel_dir
    );
    const double maxrnd = M_agent.world().self().playerType().kickRand() * command_power / SP.maxPower();
    M_kick_accel_error.assign(maxrnd, maxrnd);
}

void ActionEffector::setDash(const double& power) {
    setDash(power, 0.0);
}

void ActionEffector::setDash(const double& power, const AngleDeg& rel_dir) {
    const ServerParam& param = M_agent.world().serverParam();
    double command_power = power;
    if (command_power < param.minDashPower() - 0.01 || param.maxDashPower() + 0.01 < command_power) {
        command_power = param.normalizeDashPower(command_power);
    }

    double command_dir = rel_dir.degree();
    if (command_dir < param.minDashAngle() - 0.01 || param.maxDashAngle() + 0.01 < command_dir) {
        command_dir = param.normalizeDashAngle(command_dir);
    }
    command_dir = param.discretizeDashAngle(command_dir);

    command_power = conserve_dash_power(M_agent.world(), command_power, command_dir);
    command_power = std::rint(command_power * 1000.0) * 0.001;

    protocol::CmdDash dcmd;
    dcmd.power = wire_round_g6(command_power);
    if (command_dir != 0.0) {
        dcmd.dir = wire_round_g6(command_dir);
    }
    M_command_body = PendingBodyCmd{PlayerCommand::DASH, dcmd};

    const double dir_rate = param.dashDirRate(command_dir);
    double accel_mag = std::fabs(command_power * dir_rate * M_agent.world().self().dashRate());
    accel_mag = std::min(accel_mag, param.playerAccelMax());

    AngleDeg accel_angle = M_agent.world().self().body() + command_dir;
    if (command_power < 0.0) accel_angle += 180.0;

    M_dash_power = command_power;
    M_left_dash_power = command_power;
    M_right_dash_power = command_power;
    M_dash_rotation = 0.0;
    M_dash_accel.setPolar(accel_mag, accel_angle);
}

void ActionEffector::setDash(double left_power, AngleDeg left_dir, double right_power, AngleDeg right_dir) {
    // Two-leg dash is unused by HELIOS Base; fallback cleanly to average single-leg dash if invoked.
    (void)right_dir;
    setDash((left_power + right_power) * 0.5, left_dir);
}

void ActionEffector::setTurn(const AngleDeg& moment) {
    const ServerParam& SP = M_agent.world().serverParam();
    const double my_speed = M_agent.world().self().vel().r();
    double command_moment = moment.degree();
    command_moment *= (1.0 + (my_speed * M_agent.world().self().playerType().inertiaMoment()));

    if (command_moment > SP.maxMoment()) command_moment = SP.maxMoment();
    if (command_moment < SP.minMoment()) command_moment = SP.minMoment();
    command_moment = std::rint(command_moment * 1000.0) * 0.001;

    M_command_body = PendingBodyCmd{
        PlayerCommand::TURN,
        protocol::CmdTurn{wire_round_g6(command_moment)}
    };

    M_turn_actual = command_moment / (1.0 + my_speed * M_agent.world().self().playerType().inertiaMoment());
    M_turn_error = std::fabs(SP.playerRand() * M_turn_actual);
}

void ActionEffector::setMove(const double& x, const double& y) {
    const ServerParam& SP = M_agent.world().serverParam();
    double command_x = x;
    double command_y = y;

    if (std::fabs(command_y) > SP.pitchHalfWidth() || std::fabs(command_x) > SP.pitchHalfLength()) {
        command_x = min_max(-SP.pitchHalfLength(), command_x, SP.pitchHalfLength());
        command_y = min_max(-SP.pitchHalfWidth(), command_y, SP.pitchHalfWidth());
    }
    if (SP.kickoffOffside() && command_x > 0.0) {
        command_x = -0.1;
    }
    if (M_agent.world().gameMode().type() == GameMode::GoalieCatch_
        && M_agent.world().gameMode().side() == M_agent.world().ourSide()) {
        if (command_x < -SP.pitchHalfLength() + 1.0) command_x = -SP.pitchHalfLength() + 1.0;
        if (command_x > -SP.ourPenaltyAreaLineX() - 1.0) command_x = -SP.ourPenaltyAreaLineX() - 1.0;
        if (command_y > SP.penaltyAreaHalfWidth() - 1.0) command_y = SP.penaltyAreaHalfWidth() - 1.0;
        if (command_y < -SP.penaltyAreaHalfWidth() + 1.0) command_y = -SP.penaltyAreaHalfWidth() + 1.0;
    }

    M_command_body = PendingBodyCmd{
        PlayerCommand::MOVE,
        protocol::CmdMove{wire_round_g6(command_x), wire_round_g6(command_y)}
    };
    M_move_pos.assign(command_x, command_y);
}

void ActionEffector::setCatch() {
    const ServerParam& SP = M_agent.world().serverParam();
    const double diagonal_angle = AngleDeg::atan2_deg(SP.catchAreaWidth() * 0.5, SP.catchAreaLength());
    const AngleDeg ball_rel_angle = M_agent.world().ball().angleFromSelf() - M_agent.world().self().body();
    AngleDeg catch_angle = (ball_rel_angle.degree() > 0.0
        ? ball_rel_angle - diagonal_angle
        : ball_rel_angle + diagonal_angle);
    if (catch_angle.degree() < SP.minCatchAngle()) catch_angle = SP.minCatchAngle();
    if (catch_angle.degree() > SP.maxCatchAngle()) catch_angle = SP.maxCatchAngle();

    M_command_body = PendingBodyCmd{
        PlayerCommand::CATCH,
        protocol::CmdCatch{wire_round_g6(catch_angle.degree())}
    };
}

void ActionEffector::setTackle(const double& power_or_dir, bool foul) {
    const ServerParam& SP = M_agent.world().serverParam();
    double actual_power_or_dir = power_or_dir;
    if (M_agent.config().version() >= 12.0) {
        actual_power_or_dir = AngleDeg::normalize_angle(power_or_dir);
    } else {
        if (actual_power_or_dir > SP.maxTacklePower() + 0.01) actual_power_or_dir = SP.maxTacklePower();
        if (actual_power_or_dir < -SP.maxBackTacklePower() - 0.01) actual_power_or_dir = SP.minPower();
    }
    actual_power_or_dir = std::rint(actual_power_or_dir * 1000.0) * 0.001;

    protocol::CmdTackle tcmd;
    tcmd.power_or_dir = wire_round_g6(actual_power_or_dir);
    if (foul) tcmd.foul = true;
    M_command_body = PendingBodyCmd{PlayerCommand::TACKLE, tcmd};

    M_tackle_power = actual_power_or_dir;
    if (M_agent.config().version() >= 12.0) {
        M_tackle_power = SP.maxTacklePower();
        M_tackle_dir = actual_power_or_dir;
    } else {
        M_tackle_dir = (actual_power_or_dir > 0.0
            ? M_agent.world().self().body().degree()
            : (M_agent.world().self().body() + 180.0).degree());
    }
    M_tackle_foul = foul;
}

void ActionEffector::setTurnNeck(const AngleDeg& moment) {
    const ServerParam& SP = M_agent.world().serverParam();
    double command_moment = moment.degree();
    if (command_moment > SP.maxNeckMoment() + 0.01) command_moment = SP.maxNeckMoment();
    if (command_moment < SP.minNeckMoment() - 0.01) command_moment = SP.minNeckMoment();
    command_moment = std::rint(command_moment);

    AngleDeg next_neck_angle = M_agent.world().self().neck();
    next_neck_angle += command_moment;
    if (next_neck_angle.degree() > SP.maxNeckAngle()) {
        command_moment = std::rint(SP.maxNeckAngle() - M_agent.world().self().neck().degree());
    }
    if (next_neck_angle.degree() < SP.minNeckAngle()) {
        command_moment = std::rint(SP.minNeckAngle() - M_agent.world().self().neck().degree());
    }

    M_command_turn_neck = PendingTurnNeckCmd{command_moment};
    M_turn_neck_moment = command_moment;
}

void ActionEffector::setChangeView(const ViewWidth& width) {
    M_command_change_view = PendingChangeViewCmd{width, ViewQuality::HIGH};
}

void ActionEffector::setChangeFocus(double moment_dist, const AngleDeg& moment_dir) {
    const double command_moment_dist = std::rint(moment_dist * 1000.0) * 0.001;
    const double command_moment_dir = std::rint(moment_dir.degree() * 1000.0) * 0.001;
    M_command_change_focus = PendingChangeFocusCmd{command_moment_dist, command_moment_dir};
}

void ActionEffector::addSayMessage(SayMessage* message) {
    if (!message) return;
    M_say_message_cont.emplace_back(message);
}

bool ActionEffector::removeSayMessage(char header) {
    bool removed = false;
    for (auto it = M_say_message_cont.begin(); it != M_say_message_cont.end();) {
        if ((*it)->header() == header) {
            it = M_say_message_cont.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    return removed;
}

void ActionEffector::clearSayMessage() {
    M_say_message_cont.clear();
}

void ActionEffector::setPointto(const double& x, const double& y) {
    const Vector2D target_pos(x, y);
    Vector2D target_rel = target_pos - M_agent.world().self().pos();
    target_rel.rotate(-M_agent.world().self().face());
    M_command_pointto = PendingPointtoCmd{true, target_rel.r(), target_rel.th().degree()};
    M_pointto_pos = target_pos;
}

void ActionEffector::setPointtoOff() {
    M_command_pointto = PendingPointtoCmd{false, 0.0, 0.0};
    M_pointto_pos.invalidate();
}

void ActionEffector::setAttentionto(SideID side, int unum) {
    M_command_attentionto = PendingAttentiontoCmd{
        (M_agent.world().ourSide() == side ? PendingAttentiontoCmd::OUR : PendingAttentiontoCmd::OPP),
        unum
    };
}

void ActionEffector::setAttentiontoOff() {
    M_command_attentionto = PendingAttentiontoCmd{PendingAttentiontoCmd::NONE, 0};
}

int ActionEffector::getSayMessageLength() const {
    int len = 0;
    for (const auto& i : M_say_message_cont) {
        len += i->length();
    }
    return len;
}

void ActionEffector::makeSayCommand() {
    M_command_say.reset();
    M_say_message.clear();

    const ServerParam& sp = M_agent.world().serverParam();
    const AudioCodec& codec = M_agent.world().audioCodec();
    for (const auto& i : M_say_message_cont) {
        i->appendTo(M_say_message, sp, codec);
    }
    if (!M_say_message.empty()) {
        M_command_say = PendingSayCmd{M_say_message};
    }
}

AngleDeg ActionEffector::queuedNextSelfBody() const {
    AngleDeg next_angle = M_agent.world().self().body();
    if (M_command_body && M_command_body->type() == PlayerCommand::TURN) {
        double moment = 0.0;
        getTurnInfo(&moment, nullptr);
        next_angle += moment;
    }
    if (M_command_body && M_command_body->type() == PlayerCommand::DASH) {
        double dash_rotation = 0.0;
        getDashInfo(nullptr, &dash_rotation, nullptr);
        next_angle += dash_rotation;
    }
    return next_angle;
}

Vector2D ActionEffector::queuedNextSelfPos() const {
    Vector2D vel = M_agent.world().self().vel();
    if (M_command_body && M_command_body->type() == PlayerCommand::DASH) {
        Vector2D accel(0.0, 0.0);
        getDashInfo(&accel, nullptr, nullptr);
        vel += accel;
        const double tmp = vel.r();
        if (tmp > M_agent.world().self().playerType().playerSpeedMax()) {
            vel *= M_agent.world().self().playerType().playerSpeedMax() / tmp;
        }
    }
    return M_agent.world().self().pos() + vel;
}

bool ActionEffector::queuedNextBallKickable() const {
    if (M_agent.world().ball().rposCount() >= 3) return false;
    return queuedNextSelfPos().dist(queuedNextBallPos())
         < M_agent.world().self().playerType().kickableArea() - 0.06;
}

Vector2D ActionEffector::queuedNextBallPos() const {
    if (!M_agent.world().ball().posValid()) return Vector2D::INVALIDATED;
    Vector2D vel(0.0, 0.0);
    Vector2D accel(0.0, 0.0);
    if (M_agent.world().ball().velValid()) vel = M_agent.world().ball().vel();
    if (M_command_body && M_command_body->type() == PlayerCommand::KICK) {
        getKickInfo(&accel, nullptr);
    }
    vel += accel;
    return M_agent.world().ball().pos() + vel;
}

Vector2D ActionEffector::queuedNextBallVel() const {
    Vector2D vel(0.0, 0.0);
    Vector2D accel(0.0, 0.0);
    if (M_agent.world().ball().velValid()) vel = M_agent.world().ball().vel();
    if (M_command_body && M_command_body->type() == PlayerCommand::KICK) {
        getKickInfo(&accel, nullptr);
    }
    vel += accel;
    vel *= M_agent.world().serverParam().ballDecay();
    return vel;
}

AngleDeg ActionEffector::queuedNextAngleFromBody(const Vector2D& target) const {
    return (target - queuedNextSelfPos()).th() - queuedNextSelfBody();
}

ViewWidth ActionEffector::queuedNextViewWidth() const {
    if (M_command_change_view) return M_command_change_view->width();
    return M_agent.world().self().viewWidth();
}

bool ActionEffector::queuedNextCanSeeWithTurnNeck(const Vector2D& point, const double& angle_buf) const {
    if (queuedNextSeeCycles() > 1) return false;
    const Vector2D next_self_pos = queuedNextSelfPos();
    const AngleDeg target_neck_angle = (point - next_self_pos).th() - queuedNextSelfBody();
    const ServerParam& SP = M_agent.world().serverParam();
    const double view_half_width = queuedNextViewWidth().width(SP, M_agent.seeState().synchSeeMode()) - std::max(0.0, angle_buf);
    const double neck_min = SP.minNeckAngle() - view_half_width;
    const double neck_max = SP.maxNeckAngle() + view_half_width;
    return (neck_min <= target_neck_angle.degree() && target_neck_angle.degree() <= neck_max);
}

int ActionEffector::queuedNextSeeCycles() const {
    const int cycle = M_agent.seeState().cyclesTillNextSee();
    if (cycle > 0) return cycle;

    ViewWidth view_width = M_agent.world().self().viewWidth();
    if (M_command_change_view) view_width = M_command_change_view->width();

    if (M_agent.seeState().synchSeeMode()) {
        switch (view_width.type()) {
            case ViewWidth::WIDE: return 3;
            case ViewWidth::NORMAL: return 2;
            case ViewWidth::NARROW: return 1;
            default: return 3;
        }
    }

    const SeeState::Timing last_timing = M_agent.seeState().lastTiming();
    if (last_timing == SeeState::TIME_0_00) {
        if (view_width.type() == ViewWidth::NORMAL) return 1;
        return 3;
    }
    if (last_timing == SeeState::TIME_50_0) {
        if (view_width.type() == ViewWidth::NORMAL) return 2;
        if (view_width.type() == ViewWidth::NARROW) return 1;
        return 3;
    }
    if (last_timing == SeeState::TIME_22_5) {
        if (view_width.type() == ViewWidth::NARROW) return 1;
        return 3;
    }
    switch (view_width.type()) {
        case ViewWidth::WIDE: return 3;
        case ViewWidth::NORMAL: return 2;
        case ViewWidth::NARROW: return 1;
        default: return 3;
    }
}

} // namespace lisan_al_gaib::agent::iso
