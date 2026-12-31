#include "player_agent.hpp"

#include <cstdio>

namespace lisan_al_gaib::agent::iso {

PlayerAgent::PlayerAgent(PlayerRuntimeCtx& ctx)
    : M_ctx(ctx),
      M_worldmodel(ctx),
      M_effector(*this),
      M_see_state(&ctx.server_param) {}

void PlayerAgent::resetBase(const PlayerActorConfig& cfg) {
    M_ctx.reset_params(cfg.audio_shift);
    M_config = PlayerConfig{};
    M_config.apply(cfg);
    M_ctx.config = M_config;

    M_worldmodel.resetAll();
    M_effector.resetAll();
    M_body.reset();
    M_visual.reset();
    M_audio.reset();
    M_see_state.reset(&M_ctx.server_param);

    M_server_alive = true;
    M_think_received = false;
    M_server_cycle_stopped = true;
    M_last_decision_time.assign(-1, 0);
    M_current_time.assign(0, 0);
    M_game_mode = GameMode{};
    M_clang_min = 0;
    M_clang_max = 0;

    M_arm_action.reset();
    M_neck_action.reset();
    M_view_action.reset();
    M_focus_action.reset();
    M_intention.reset();
}

protocol::CmdInit PlayerAgent::initialCommand() const {
    protocol::CmdInit cmd;
    cmd.team_name = M_config.teamName();
    cmd.version = M_config.version();
    cmd.goalie = M_config.goalie();
    return cmd;
}

void PlayerAgent::addSayMessageParser(SayMessageParser* parser) {
    if (parser) M_audio.addSayMessageParser(SayMessageParser::Ptr(parser));
}

void PlayerAgent::addFreeformMessageParser(FreeformMessageParser* parser) {
    if (parser) M_audio.addFreeformMessageParser(FreeformMessageParser::Ptr(parser));
}

void PlayerAgent::updateCurrentTime(long new_time, bool by_sense_body) {
    if (M_server_cycle_stopped) {
        if (new_time != M_current_time.cycle()) {
            M_current_time.assign(new_time, 0);
        } else if (by_sense_body) {
            M_current_time.assign(M_current_time.cycle(), M_current_time.stopped() + 1);
        }
    } else {
        M_current_time.assign(new_time, 0);
    }
}

void PlayerAgent::updateServerStatus() {
    if (M_server_cycle_stopped) M_server_cycle_stopped = false;
    if (M_game_mode.isServerCycleStoppedMode()) M_server_cycle_stopped = true;
}

void PlayerAgent::sendSettingCommands(std::vector<protocol::CmdPayload>& out_cmds) {
    if (M_config.version() < 18.0 && M_config.synchSee()) {
        out_cmds.push_back(protocol::CmdSynchSee{});
    }
    if (!M_config.hearOpponentAudio()) {
        out_cmds.push_back(protocol::CmdEar{0, 1, std::nullopt});
    }
    if (!M_config.useCommunication()) {
        out_cmds.push_back(protocol::CmdEar{0, 0, std::nullopt});
    }
    if (M_config.clangMin() != M_clang_min || M_config.clangMax() != M_clang_max) {
        out_cmds.push_back(protocol::CmdClang{M_config.clangMin(), M_config.clangMax()});
    }
    if (0 < M_config.compression() && M_config.compression() <= 9) {
        out_cmds.push_back(protocol::CmdCompression{M_config.compression()});
    }
}

void PlayerAgent::handleInit(const protocol::ObsInit& init, std::vector<protocol::CmdPayload>& out_cmds) {
    const SideID side = (init.side == protocol::Side::Left) ? LEFT : RIGHT;
    const int unum = static_cast<int>(init.uniform);

    if (!M_game_mode.update(init.play_mode, M_current_time)) {
        M_game_mode.update("play_on", M_current_time);
    }
    updateServerStatus();

    if (M_config.playerNumber() == 0) {
        M_config.setPlayerNumber(unum);
    }
    if (!M_worldmodel.init(M_config.teamName(), side, unum, M_config.goalie(), M_config.version())) {
        M_server_alive = false;
        return;
    }

    sendSettingCommands(out_cmds);
    M_see_state.setProtocolVersion(M_config.version());
    handleInitMessage();
}

void PlayerAgent::handleSenseBody(const protocol::ObsSenseBody& sb) {
    updateCurrentTime(sb.time, true);
    M_body.from_obs(sb, M_current_time);
    M_see_state.updateBySenseBody(M_current_time, M_body.viewWidth(), M_body.viewQuality());
    M_effector.checkCommandCount(M_body);
    M_worldmodel.updateAfterSenseBody(M_body, M_effector, M_current_time);
}

void PlayerAgent::handleSee(const protocol::ObsSee& see) {
    updateCurrentTime(see.time, false);
    M_visual.from_obs(see, M_config.teamName(), M_current_time);
    M_see_state.updateBySee(M_current_time, M_worldmodel.self().viewWidth(), M_worldmodel.self().viewQuality());
    if (M_visual.time() == M_current_time && M_worldmodel.seeTime() != M_current_time) {
        M_worldmodel.updateAfterSee(M_visual, M_body, M_effector, M_current_time);
    }
}

void PlayerAgent::handleHear(const protocol::ObsHear& hear, std::vector<protocol::CmdPayload>& out_cmds) {
    updateCurrentTime(hear.time, false);

    switch (hear.sender_kind) {
        case protocol::HearSenderKind::Self:
        case protocol::HearSenderKind::OurShort:
        case protocol::HearSenderKind::OppShort:
        case protocol::HearSenderKind::PlayerDir:
            break;
        case protocol::HearSenderKind::OurFull:
        case protocol::HearSenderKind::OppFull:
            if (M_config.useCommunication()) {
                M_audio.from_player_obs(hear, M_current_time);
            }
            break;
        case protocol::HearSenderKind::Referee: {
            if (!hear.message) break;
            const std::string& mode = *hear.message;
            if (!M_game_mode.update(mode, M_current_time)) {
                if (mode.starts_with("yellow_card")) {
                    char side_ch = '?';
                    int unum = Unum_Unknown;
                    if (std::sscanf(mode.c_str(), "yellow_card_%c_%d", &side_ch, &unum) == 2) {
                        M_worldmodel.setCard((side_ch == 'l' ? LEFT : side_ch == 'r' ? RIGHT : NEUTRAL), unum, YELLOW);
                    }
                } else if (mode.starts_with("red_card")) {
                    char side_ch = '?';
                    int unum = Unum_Unknown;
                    if (std::sscanf(mode.c_str(), "red_card_%c_%d", &side_ch, &unum) == 2) {
                        M_worldmodel.setCard((side_ch == 'l' ? LEFT : side_ch == 'r' ? RIGHT : NEUTRAL), unum, RED);
                    }
                } else {
                    M_game_mode.update("play_on", M_current_time);
                }
                return;
            }
            updateServerStatus();
            if (M_game_mode.isGameEndMode()) {
                out_cmds.push_back(protocol::CmdBye{});
                M_server_alive = false;
                return;
            }
            M_worldmodel.updateGameMode(M_game_mode, M_current_time);
            if (M_game_mode.type() != GameMode::PlayOn && M_game_mode.type() != GameMode::PenaltyTaken_) {
                M_intention.reset();
            }
            break;
        }
        case protocol::HearSenderKind::OnlineCoachLeft:
            if (M_worldmodel.ourSide() == LEFT) {
                M_audio.from_coach_obs(hear, M_current_time);
                handleOnlineCoachAudio();
            }
            break;
        case protocol::HearSenderKind::OnlineCoachRight:
            if (M_worldmodel.ourSide() == RIGHT) {
                M_audio.from_coach_obs(hear, M_current_time);
                handleOnlineCoachAudio();
            }
            break;
        case protocol::HearSenderKind::CoachPlayerAudio:
            break;
    }
}

void PlayerAgent::handleChangePlayerType(const protocol::ObsChangePlayerType& cpt) {
    if (cpt.player_type.has_value()) {
        M_worldmodel.setOurPlayerType(static_cast<int>(cpt.unum), *cpt.player_type);
    } else {
        M_worldmodel.setTheirPlayerType(static_cast<int>(cpt.unum), Hetero_Unknown);
    }
}

void PlayerAgent::handleOk(const protocol::ObsOk& ok) {
    if (ok.subcommand == "synch_see") {
        M_see_state.setSynchSeeMode();
        M_see_state.setViewMode(M_worldmodel.self().viewWidth(), M_worldmodel.self().viewQuality());
    } else if (ok.subcommand == "clang" && !ok.args.empty()) {
        int vmin = 0, vmax = 0;
        if (std::sscanf(ok.args[0].c_str(), "(ver %d %d)", &vmin, &vmax) == 2) {
            M_clang_min = vmin;
            M_clang_max = vmax;
        }
    }
}

void PlayerAgent::onObservation(
    const protocol::ObsEvent& obs,
    std::vector<protocol::CmdPayload>& out_immediate_cmds
) {
    std::visit(
        [&](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, protocol::ObsInit>) {
                handleInit(payload, out_immediate_cmds);
            } else if constexpr (std::is_same_v<T, protocol::ObsServerParam>) {
                M_ctx.server_param.apply(payload);
                M_ctx.player_type_set.resetDefaultType();
                M_worldmodel.setServerParam();
                handleServerParam();
            } else if constexpr (std::is_same_v<T, protocol::ObsPlayerParam>) {
                M_ctx.player_param.apply(payload);
                handlePlayerParam();
            } else if constexpr (std::is_same_v<T, protocol::ObsPlayerType>) {
                PlayerType pt(&M_ctx.server_param);
                pt.apply(payload, M_ctx.server_param);
                M_ctx.player_type_set.insert(pt, M_ctx.player_param.playerTypes());
                handlePlayerType();
            } else if constexpr (std::is_same_v<T, protocol::ObsSenseBody>) {
                handleSenseBody(payload);
            } else if constexpr (std::is_same_v<T, protocol::ObsSee>) {
                handleSee(payload);
            } else if constexpr (std::is_same_v<T, protocol::ObsHear>) {
                handleHear(payload, out_immediate_cmds);
            } else if constexpr (std::is_same_v<T, protocol::ObsThink>) {
                M_think_received = true;
            } else if constexpr (std::is_same_v<T, protocol::ObsChangePlayerType>) {
                handleChangePlayerType(payload);
            } else if constexpr (std::is_same_v<T, protocol::ObsOk>) {
                handleOk(payload);
            }
        },
        obs.payload
    );
}

void PlayerAgent::decide(std::vector<protocol::CmdPayload>& out_cmds) {
    if (!M_think_received) return;
    M_think_received = false;

    const ServerParam& SP = M_ctx.server_param;

    if (M_see_state.isSynch()
        && M_see_state.cyclesTillNextSee() == 0
        && M_worldmodel.seeTime() != M_current_time) {
        if (!(M_see_state.synchSeeMode() && SP.synchSeeOffset() > SP.synchOffset())) {
            M_see_state.setLastSeeTiming(SeeState::TIME_NOSYNCH);
        }
    }

    M_worldmodel.updateJustBeforeDecision(M_effector, M_current_time);
    M_effector.reset();
    handleActionStart();

    if (SP.synchMode() && !M_see_state.isSynch()) {
        adjustSeeSynchSynchMode(out_cmds);
    }

    actionImpl();
    doArmAction();
    doViewAction();
    doNeckAction();
    doFocusAction();
    communicationImpl();

    M_worldmodel.updateJustAfterDecision(M_effector);
    if (M_effector.changeViewCommand()) {
        M_see_state.setViewMode(
            M_effector.changeViewCommand()->width(),
            M_effector.changeViewCommand()->quality()
        );
    }

    M_effector.makeCommands(out_cmds);
    M_last_decision_time = M_current_time;
    handleActionEnd();
    M_effector.clearAllCommands();
}

void PlayerAgent::adjustSeeSynchSynchMode(std::vector<protocol::CmdPayload>& out_cmds) {
    if (M_see_state.isSynch()) return;

    auto emit_cv = [&](ViewWidth w, ViewQuality q) {
        protocol::CmdChangeView cv;
        cv.width = w.to_protocol();
        if (!M_see_state.synchSeeMode()) cv.quality = q.to_protocol();
        out_cmds.push_back(cv);
        M_effector.incCommandCount(PlayerCommand::CHANGE_VIEW);
        M_worldmodel.setViewMode(w, q);
        M_see_state.setViewMode(w, q);
    };

    if (M_see_state.isSynchedSeeCountSynchMode()) {
        M_see_state.setLastSeeTiming(SeeState::TIME_50_0);
        emit_cv(ViewWidth::NARROW, ViewQuality::HIGH);
        return;
    }
    if (M_worldmodel.gameMode().type() == GameMode::PlayOn) {
        if (M_worldmodel.self().viewQuality().type() == ViewQuality::LOW) {
            emit_cv(ViewWidth::NARROW, ViewQuality::HIGH);
        }
        return;
    }
    if (M_worldmodel.self().viewWidth() != ViewWidth::NARROW
        && M_worldmodel.self().viewQuality() != ViewQuality::LOW) {
        emit_cv(ViewWidth::NARROW, ViewQuality::LOW);
    }
}

void PlayerAgent::doArmAction() {
    if (M_arm_action && M_worldmodel.self().armMovable() == 0) {
        M_arm_action->execute(this);
        M_arm_action.reset();
    }
}

void PlayerAgent::doViewAction() {
    if (!M_see_state.isSynch() && M_worldmodel.gameMode().type() != GameMode::PlayOn) {
        return;
    }
    if (M_view_action) {
        M_view_action->execute(this);
        M_view_action.reset();
    }
}

void PlayerAgent::doNeckAction() {
    if (M_neck_action) {
        M_neck_action->execute(this);
        M_neck_action.reset();
    }
}

void PlayerAgent::doFocusAction() {
    if (M_focus_action) {
        M_focus_action->execute(this);
        M_focus_action.reset();
    }
}

bool PlayerAgent::doKick(const double& power, const AngleDeg& rel_dir) {
    if (!world().self().isKickable() || world().self().isFrozen()) return false;
    M_effector.setKick(power, rel_dir);
    return true;
}

bool PlayerAgent::doTurn(const AngleDeg& moment) {
    if (world().self().isFrozen()) return false;
    M_effector.setTurn(moment);
    return true;
}

bool PlayerAgent::doDash(const double& power, const AngleDeg& rel_dir) {
    if (world().self().isFrozen()) return false;
    M_effector.setDash(power, rel_dir);
    return true;
}

bool PlayerAgent::doDash(double left_power, const AngleDeg& left_dir, double right_power, const AngleDeg& right_dir) {
    if (world().self().isFrozen()) return false;
    M_effector.setDash(left_power, left_dir, right_power, right_dir);
    return true;
}

bool PlayerAgent::doMove(const double& x, const double& y) {
    if (world().self().isFrozen()) return false;
    if (!(world().gameMode().type() == GameMode::BeforeKickOff
          || world().gameMode().type() == GameMode::AfterGoal_
          || (world().self().goalie()
              && world().gameMode().type() == GameMode::GoalieCatch_
              && world().gameMode().side() == world().ourSide()))) {
        return false;
    }
    M_effector.setMove(x, y);
    return true;
}

bool PlayerAgent::doCatch() {
    if (world().self().isFrozen() || !world().self().goalie()) return false;
    if (world().gameMode().type() != GameMode::PlayOn
        && world().gameMode().type() != GameMode::PenaltyTaken_) {
        return false;
    }
    if (!world().ball().rposValid()) return false;
    M_effector.setCatch();
    return true;
}

bool PlayerAgent::doTackle(const double& power_or_dir, bool foul) {
    if (world().self().isFrozen()) return false;
    M_effector.setTackle(power_or_dir, foul);
    return true;
}

bool PlayerAgent::doTurnNeck(const AngleDeg& moment) {
    M_effector.setTurnNeck(moment);
    return true;
}

bool PlayerAgent::doChangeView(const ViewWidth& width) {
    if (M_see_state.isSynch()) {
        if (!M_see_state.canSendChangeView(width, world().time())) return false;
    } else if (world().gameMode().type() != GameMode::PlayOn) {
        return false;
    }
    if (width == M_effector.queuedNextViewWidth()) return false;
    M_effector.setChangeView(width);
    return true;
}

bool PlayerAgent::doChangeFocus(double moment_dist, const AngleDeg& moment_dir) {
    double aligned_dist = moment_dist;
    if (world().self().focusDist() + aligned_dist < 0.0) {
        aligned_dist = -world().self().focusDist();
    } else if (world().self().focusDist() + aligned_dist > 40.0) {
        aligned_dist = 40.0 - world().self().focusDist();
    }
    const ViewWidth next_width = M_effector.queuedNextViewWidth();
    const double next_half_angle = next_width.width(M_ctx.server_param, M_see_state.synchSeeMode()) * 0.5;
    AngleDeg aligned_dir = moment_dir;
    if (world().self().focusDir().degree() + aligned_dir.degree() < -next_half_angle) {
        aligned_dir = -next_half_angle - world().self().focusDir().degree();
    } else if (world().self().focusDir().degree() + aligned_dir.degree() > next_half_angle) {
        aligned_dir = next_half_angle - world().self().focusDir().degree();
    }
    M_effector.setChangeFocus(aligned_dist, aligned_dir);
    return true;
}

bool PlayerAgent::doPointto(const double& x, const double& y) {
    if (world().self().armMovable() > 0 || !world().self().posValid()) return false;
    M_effector.setPointto(x, y);
    return true;
}

bool PlayerAgent::doPointtoOff() {
    if (world().self().armMovable() > 0) return false;
    M_effector.setPointtoOff();
    return true;
}

bool PlayerAgent::doAttentionto(SideID side, int unum) {
    if (side == NEUTRAL || unum == Unum_Unknown || unum < 1 || 11 < unum) return false;
    if (world().ourSide() == side && world().self().unum() == unum) return false;
    M_effector.setAttentionto(side, unum);
    return true;
}

bool PlayerAgent::doAttentiontoOff() {
    M_effector.setAttentiontoOff();
    return true;
}

void PlayerAgent::setArmAction(ArmAction* act) {
    M_arm_action.reset(act);
}

void PlayerAgent::setNeckAction(NeckAction* act) {
    M_neck_action.reset(act);
}

void PlayerAgent::setViewAction(ViewAction* act) {
    M_view_action.reset(act);
}

void PlayerAgent::setFocusAction(FocusAction* act) {
    M_focus_action.reset(act);
}

void PlayerAgent::addSayMessage(SayMessage* message) {
    if (!config().useCommunication()) {
        delete message;
        return;
    }
    M_effector.addSayMessage(message);
}

bool PlayerAgent::removeSayMessage(char header) {
    return M_effector.removeSayMessage(header);
}

void PlayerAgent::clearSayMessage() {
    M_effector.clearSayMessage();
}

void PlayerAgent::setIntention(SoccerIntention* intention) {
    M_intention.reset(intention);
}

bool PlayerAgent::doIntention() {
    if (M_intention) {
        if (M_intention->finished(this)) {
            M_intention.reset();
            return false;
        }
        return M_intention->execute(this);
    }
    return false;
}

} // namespace lisan_al_gaib::agent::iso
