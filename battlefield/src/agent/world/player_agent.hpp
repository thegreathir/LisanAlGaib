#pragma once

#include "action_effector.hpp"
#include "audio_sensor.hpp"
#include "body_sensor.hpp"
#include "iso_common.hpp"
#include "iso_context.hpp"
#include "see_state.hpp"
#include "soccer_action.hpp"
#include "soccer_intention.hpp"
#include "visual_sensor.hpp"
#include "world_model.hpp"

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <memory>
#include <vector>

namespace lisan_al_gaib::agent::iso {

// Pure single-threaded, zero-networking, zero-s-expression, zero-global PlayerAgent base.
class PlayerAgent {
public:
    explicit PlayerAgent(PlayerRuntimeCtx& ctx);
    virtual ~PlayerAgent() = default;

    PlayerAgent(const PlayerAgent&) = delete;
    PlayerAgent& operator=(const PlayerAgent&) = delete;

    void resetBase(const PlayerActorConfig& cfg);
    [[nodiscard]] protocol::CmdInit initialCommand() const;

    void onObservation(
        const protocol::ObsEvent& obs,
        std::vector<protocol::CmdPayload>& out_immediate_cmds
    );
    void decide(std::vector<protocol::CmdPayload>& out_cmds);

    [[nodiscard]] PlayerRuntimeCtx& ctx() const noexcept { return M_ctx; }
    [[nodiscard]] const PlayerConfig& config() const noexcept { return M_config; }
    [[nodiscard]] DebugClient& debugClient() noexcept { return M_debug_client; }
    [[nodiscard]] const WorldModel& world() const noexcept { return M_worldmodel; }
    [[nodiscard]] const ActionEffector& effector() const noexcept { return M_effector; }
    [[nodiscard]] const BodySensor& bodySensor() const noexcept { return M_body; }
    [[nodiscard]] const VisualSensor& visualSensor() const noexcept { return M_visual; }
    [[nodiscard]] const AudioSensor& audioSensor() const noexcept { return M_audio; }
    [[nodiscard]] const SeeState& seeState() const noexcept { return M_see_state; }
    [[nodiscard]] const TimeStamp& bodyTimeStamp() const noexcept { return M_body_time_stamp; }
    [[nodiscard]] const TimeStamp& seeTimeStamp() const noexcept { return M_worldmodel.seeTimeStamp(); }

    bool doKick(const double& power, const AngleDeg& rel_dir);
    bool doDash(const double& power, const AngleDeg& rel_dir = 0.0);
    bool doDash(double left_power, const AngleDeg& left_dir, double right_power, const AngleDeg& right_dir);
    bool doTurn(const AngleDeg& moment);
    bool doCatch();
    bool doMove(const double& x, const double& y);
    bool doTackle(const double& power_or_dir, bool foul = false);
    bool doTurnNeck(const AngleDeg& moment);
    bool doChangeView(const ViewWidth& width);
    bool doChangeFocus(double moment_dist, const AngleDeg& moment_dir);
    bool doPointto(const double& x, const double& y);
    bool doPointtoOff();
    bool doAttentionto(SideID side, int unum);
    bool doAttentiontoOff();

    void setArmAction(ArmAction* act);
    void setNeckAction(NeckAction* act);
    void setViewAction(ViewAction* act);
    void setFocusAction(FocusAction* act);
    void addSayMessage(SayMessage* message);
    bool removeSayMessage(char header);
    void clearSayMessage();
    void setIntention(SoccerIntention* intention);
    bool doIntention();

protected:
    virtual void actionImpl() = 0;
    virtual void communicationImpl() {}
    virtual void handleActionStart() {}
    virtual void handleActionEnd() {}
    virtual void handleInitMessage() {}
    virtual void handleServerParam() {}
    virtual void handlePlayerParam() {}
    virtual void handlePlayerType() {}
    virtual void handleOnlineCoachAudio() {}

    void addSayMessageParser(SayMessageParser* parser);
    void addFreeformMessageParser(FreeformMessageParser* parser);

    PlayerRuntimeCtx& M_ctx;
    PlayerConfig M_config;
    DebugClient M_debug_client;
    WorldModel M_worldmodel;
    ActionEffector M_effector;
    BodySensor M_body;
    VisualSensor M_visual;
    AudioSensor M_audio;
    SeeState M_see_state;

private:
    void updateCurrentTime(long new_time, bool by_sense_body);
    void updateServerStatus();
    void sendSettingCommands(std::vector<protocol::CmdPayload>& out_cmds);
    void handleInit(const protocol::ObsInit& init, std::vector<protocol::CmdPayload>& out_cmds);
    void handleSenseBody(const protocol::ObsSenseBody& sb);
    void handleSee(const protocol::ObsSee& see);
    void handleHear(const protocol::ObsHear& hear, std::vector<protocol::CmdPayload>& out_cmds);
    void handleChangePlayerType(const protocol::ObsChangePlayerType& cpt);
    void handleOk(const protocol::ObsOk& ok);

    void doArmAction();
    void doViewAction();
    void doNeckAction();
    void doFocusAction();
    void adjustSeeSynchSynchMode(std::vector<protocol::CmdPayload>& out_cmds);

    bool M_server_alive = true;
    bool M_think_received = false;
    bool M_server_cycle_stopped = true;
    GameTime M_last_decision_time{-1, 0};
    GameTime M_current_time{0, 0};
    GameMode M_game_mode;
    int M_clang_min = 0;
    int M_clang_max = 0;
    TimeStamp M_body_time_stamp;

    std::shared_ptr<ArmAction> M_arm_action;
    std::shared_ptr<NeckAction> M_neck_action;
    std::shared_ptr<ViewAction> M_view_action;
    std::shared_ptr<FocusAction> M_focus_action;
    std::shared_ptr<SoccerIntention> M_intention;
};

} // namespace lisan_al_gaib::agent::iso
