#pragma once

#include "lisan_al_gaib/battlefield.hpp"

#include <array>
#include <memory>

namespace lisan_al_gaib::test_support {

using agent::AgentPlayerParams;
using agent::AgentServerParams;
using agent::FormationSet;
using agent::HeliosCoach;
using agent::HeliosPlayer;
using agent::KickTableData;
using protocol::kNumPlayers;
using runner::ActorRoster;
using runner::MatchRunnerConfig;

inline std::array<HeliosPlayer, kNumPlayers> make_22_players(
    const std::shared_ptr<const FormationSet>& formations,
    const std::shared_ptr<const KickTableData>& kick_table_data
) {
    return std::array<HeliosPlayer, kNumPlayers>{
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data),
        HeliosPlayer(formations, kick_table_data), HeliosPlayer(formations, kick_table_data)
    };
}

inline ActorRoster make_roster(
    std::array<HeliosPlayer, kNumPlayers>& players,
    HeliosCoach& lc,
    HeliosCoach& rc
) {
    ActorRoster roster;
    for (std::size_t i = 0; i < kNumPlayers; ++i) {
        roster.players[i] = &players[i];
    }
    roster.coach_left = &lc;
    roster.coach_right = &rc;
    return roster;
}

inline std::shared_ptr<const KickTableData> build_kick_table_from_config(const MatchRunnerConfig& cfg) {
    AgentServerParams sp;
    AgentPlayerParams pp;
    sp.apply(cfg.sim_config.server.to_obs_server_param(18));
    pp.apply(cfg.sim_config.player.to_obs_player_param(18));
    return KickTableData::create(sp, pp);
}

inline MatchRunnerConfig closed_loop_config(std::int64_t seed, std::string_view overlay) {
    auto cfg = MatchRunnerConfig::make_e1_default(seed, overlay);
    cfg.sim_config.server.game_log_dir = "/tmp/lisan_private/rcg/";
    return cfg;
}

} // namespace lisan_al_gaib::test_support
