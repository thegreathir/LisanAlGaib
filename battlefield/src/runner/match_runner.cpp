#include "lisan_al_gaib/runner/match_runner.hpp"
#include "lisan_al_gaib/runner/match_session.hpp"

#include <limits>

namespace lisan_al_gaib::runner {

MatchRunnerConfig MatchRunnerConfig::make_e1_default(
    std::int64_t seed,
    std::string_view server_overlay_text,
    std::string team_left,
    std::string team_right
) {
    MatchRunnerConfig cfg;
    // The embedded runner has no external controller to start or end play.
    auto& server = cfg.sim_config.server;
    server.auto_mode = true;
    server.synch_mode = true;
    server.nr_extra_halfs = 0;
    server.penalty_shoot_outs = false;
    server.max_monitors = 0;

    if (!server_overlay_text.empty()) {
        cfg.sim_config.apply_overlay_text(server_overlay_text);
    }
    cfg.sim_config.seed = seed;

    for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
        const bool is_left = (i < 11);
        const bool goalie = ((i % 11) == 0);
        auto& pc = cfg.player_configs[i];
        pc.team_name = is_left ? team_left : team_right;
        pc.version = 18.0;
        pc.goalie = goalie;
        pc.synch_see = true;
        pc.use_communication = true;
        pc.hear_opponent_audio = false;
        pc.audio_shift = 0;
        pc.normal_view_time_thr = 20;
        pc.compression = -1;
    }

    auto make_coach = [](const std::string& team) {
        agent::CoachActorConfig cc;
        cc.team_name = team;
        cc.version = 18.0;
        cc.use_coach_name = false;
        cc.use_eye = true;
        cc.hear_say = true;
        cc.use_hetero = true;
        cc.use_advise = true;
        cc.use_freeform = true;
        cc.use_team_graphic = false;
        cc.analyze_player_type = true;
        cc.audio_shift = 0;
        cc.compression = -1;
        return cc;
    };

    cfg.coach_left_config = make_coach(team_left);
    cfg.coach_right_config = make_coach(team_right);
    cfg.reset_actors = true;
    return cfg;
}

MatchResult MatchRunner::run(
    const MatchRunnerConfig& config,
    const ActorRoster& roster,
    ArtifactSink* sink
) {
    MatchSession session(config, roster, sink, engine_);
    session.advance(std::numeric_limits<std::size_t>::max());
    return session.result();
}

} // namespace lisan_al_gaib::runner
