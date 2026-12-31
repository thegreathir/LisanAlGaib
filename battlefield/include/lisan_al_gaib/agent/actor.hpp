#pragma once

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <string>
#include <vector>

namespace lisan_al_gaib::agent {

struct PlayerActorConfig {
    std::string team_name = "HELIOS_base";
    double version = 18.0;
    bool goalie = false;
    bool synch_see = true;
    bool use_communication = true;
    bool hear_opponent_audio = false;
    int audio_shift = 0;
    int normal_view_time_thr = 20;
    int compression = -1;
};

struct CoachActorConfig {
    std::string team_name = "HELIOS_base";
    double version = 18.0;
    bool use_coach_name = false;
    std::string coach_name;
    bool use_eye = true;
    bool hear_say = true;
    bool use_hetero = true;
    bool use_advise = true;
    bool use_freeform = true;
    bool use_team_graphic = false;
    bool analyze_player_type = true;
    int audio_shift = 0;
    int compression = -1;
};

// Narrow role-specific player actor boundary:
// No server pointers, truth buffers, simulation RNG handles, or diagnostic hooks.
class IPlayerActor {
public:
    virtual ~IPlayerActor() = default;

    virtual void reset(const PlayerActorConfig& config) = 0;
    [[nodiscard]] virtual protocol::CmdInit initial_command() const = 0;
    virtual void on_observation(
        const protocol::ObsEvent& obs,
        std::vector<protocol::CmdPayload>& out_immediate_cmds
    ) = 0;
    virtual void decide(std::vector<protocol::CmdPayload>& out_cmds) = 0;
};

// Narrow role-specific online coach actor boundary:
// No server pointers, truth buffers, simulation RNG handles, or diagnostic hooks.
class ICoachActor {
public:
    virtual ~ICoachActor() = default;

    virtual void reset(const CoachActorConfig& config) = 0;
    [[nodiscard]] virtual protocol::CmdInit initial_command() const = 0;
    virtual void on_observation(
        const protocol::ObsEvent& obs,
        std::vector<protocol::CmdPayload>& out_immediate_cmds
    ) = 0;
    virtual void decide(std::vector<protocol::CmdPayload>& out_cmds) = 0;
};

} // namespace lisan_al_gaib::agent
