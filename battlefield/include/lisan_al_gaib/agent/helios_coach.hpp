#pragma once

#include "lisan_al_gaib/agent/actor.hpp"
#include "lisan_al_gaib/agent/coach_context.hpp"

#include <array>
#include <string>
#include <vector>

namespace lisan_al_gaib::agent {

// 100% instance-owned, single-threaded HELIOS Base online coach actor.
// Zero mutable globals, zero static locals, zero networking, zero s-expressions.
class HeliosCoach final : public ICoachActor {
public:
    HeliosCoach() = default;

    void reset(const CoachActorConfig& config) override;
    [[nodiscard]] protocol::CmdInit initial_command() const override;
    void on_observation(
        const protocol::ObsEvent& obs,
        std::vector<protocol::CmdPayload>& out_immediate_cmds
    ) override;
    void decide(std::vector<protocol::CmdPayload>& out_cmds) override;

private:
    void update_current_time(std::int64_t new_cycle, bool by_see_global);
    void update_server_status();
    void handle_coach_init(
        const protocol::ObsCoachInit& init,
        std::vector<protocol::CmdPayload>& out_cmds
    );
    void handle_see_global(const protocol::ObsSeeGlobal& obs);
    void handle_hear(
        const protocol::ObsHear& hear,
        std::vector<protocol::CmdPayload>& out_cmds
    );
    void handle_change_player_type(const protocol::ObsChangePlayerType& cpt);
    void handle_ok(const protocol::ObsOk& ok);

    void do_substitute(std::vector<protocol::CmdPayload>& out_cmds);
    void do_first_substitute(std::vector<protocol::CmdPayload>& out_cmds);
    void do_substitute_tired_players(std::vector<protocol::CmdPayload>& out_cmds);
    void substitute_to(int unum, int type, std::vector<protocol::CmdPayload>& out_cmds);
    int get_fastest_type(std::vector<const AgentPlayerType*>& candidates) const;
    void say_player_types();
    void send_freeform_messages(std::vector<protocol::CmdPayload>& out_cmds);

    CoachActorConfig config_;
    AgentServerParams sp_;
    AgentPlayerParams pp_;
    AgentPlayerTypeSet pts_;
    AgentAudioCodec audio_codec_;
    CoachWorldModel world_;

    bool server_alive_ = true;
    bool think_received_ = false;
    bool server_cycle_stopped_ = true;
    GameTime last_decision_time_{-1, 0};
    GameTime current_time_{0, 0};
    AgentGameMode game_mode_;
    CoachVisualData visual_;

    // Instance-owned replacements for SampleCoach statics
    bool first_substituted_ = false;
    GameTime last_say_time_{0, 0};
    std::array<int, 11> opponent_player_types_{};
    std::vector<std::string> pending_freeform_messages_;
};

} // namespace lisan_al_gaib::agent
