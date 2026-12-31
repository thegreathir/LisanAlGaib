#include "lisan_al_gaib/runner/match_runner.hpp"

#include "lisan_al_gaib/protocol/validator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace lisan_al_gaib::runner {

namespace {

// Tracks Trace v1 command envelope metadata per agent identically to harness/protocol_decoder.py.
struct AgentCmdCursor {
    std::uint64_t next_index = 0;
    std::int32_t cur_cycle = protocol::kPreInitCycle;
    std::uint32_t cur_stopped = 0;
    std::uint32_t primary_count = 0;
    std::int32_t ord_cycle = protocol::kPreInitCycle;
    std::uint32_t ord_stopped = 0;
    std::array<std::uint16_t, 16> phase_ordinals{};

    void observe(const protocol::ObsEvent& obs) noexcept {
        cur_cycle = obs.cycle;
        cur_stopped = obs.stopped_count;
        if (std::holds_alternative<protocol::ObsSeeGlobal>(obs.payload) ||
            std::holds_alternative<protocol::ObsSenseBody>(obs.payload)) {
            ++primary_count;
        }
    }

    protocol::CmdEvent make_cmd(protocol::AgentId aid, protocol::CmdPayload payload) {
        protocol::Phase phase = protocol::Phase::DecisionCmd;
        if (std::holds_alternative<protocol::CmdInit>(payload)) {
            phase = protocol::Phase::PreInit;
        } else if (std::holds_alternative<protocol::CmdBye>(payload)) {
            phase = protocol::Phase::Disconnect;
        } else if (std::holds_alternative<protocol::CmdEye>(payload) ||
                   std::holds_alternative<protocol::CmdEar>(payload) ||
                   std::holds_alternative<protocol::CmdSynchSee>(payload) ||
                   std::holds_alternative<protocol::CmdClang>(payload) ||
                   std::holds_alternative<protocol::CmdCompression>(payload)) {
            phase = (cur_cycle <= 0 && primary_count == 0)
                ? protocol::Phase::ParamSetup
                : protocol::Phase::Control;
        } else {
            phase = protocol::Phase::DecisionCmd;
        }

        if (ord_cycle != cur_cycle || ord_stopped != cur_stopped) {
            ord_cycle = cur_cycle;
            ord_stopped = cur_stopped;
            phase_ordinals.fill(0);
        }
        const std::uint16_t ord = phase_ordinals[static_cast<std::size_t>(phase)]++;

        protocol::CmdEvent ev;
        ev.stream_index = next_index++;
        ev.cycle = cur_cycle;
        ev.stopped_count = cur_stopped;
        ev.phase = phase;
        ev.message_ordinal = ord;
        ev.payload = std::move(payload);

        // Enforce strict Profile E1 fail-closed competition protocol validation on every command.
        protocol::validate_cmd_event(aid.role, ev);
        return ev;
    }
};

} // namespace

MatchRunnerConfig MatchRunnerConfig::make_e1_default(
    std::int64_t seed,
    std::string_view server_overlay_text,
    std::string team_left,
    std::string team_right
) {
    MatchRunnerConfig cfg;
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
    for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
        if (!roster.players[i]) {
            throw std::invalid_argument("MatchRunner::run: null player actor at index " + std::to_string(i));
        }
    }
    if (!roster.coach_left || !roster.coach_right) {
        throw std::invalid_argument("MatchRunner::run: null online coach actor");
    }

    if (sink) {
        sink->reset();
    }

    if (config.reset_actors) {
        for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
            roster.players[i]->reset(config.player_configs[i]);
        }
        roster.coach_left->reset(config.coach_left_config);
        roster.coach_right->reset(config.coach_right_config);
    }

    std::array<AgentCmdCursor, protocol::kNumAgents> cmd_cursors{};
    std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents> pending_immediate{};
    std::array<bool, protocol::kNumAgents> think_pending{};
    bool in_setup_phase = true;

    auto emit_cmd = [&](protocol::AgentId aid, protocol::CmdPayload payload) -> protocol::CmdEvent {
        const std::size_t idx = aid.canonical_index();
        protocol::CmdEvent ev = cmd_cursors[idx].make_cmd(aid, std::move(payload));
        if (sink) {
            sink->on_cmd(aid, ev);
        }
        return ev;
    };

    sim::SimCallbacks cb;
#ifdef LISAN_AL_GAIB_HAS_ULG6
    if (sink && sink->record_ulg6()) {
        sink->ulg6_writer().attach(cb);
    }
#endif
    cb.on_obs = [&](protocol::AgentId aid, const protocol::ObsEvent& ev) {
        const std::size_t idx = aid.canonical_index();
        if (sink) {
            sink->on_obs(aid, ev);
        }
        cmd_cursors[idx].observe(ev);

        std::vector<protocol::CmdPayload> immediate;
        if (idx < protocol::kNumPlayers) {
            roster.players[idx]->on_observation(ev, immediate);
        } else if (idx == protocol::kNumPlayers) {
            roster.coach_left->on_observation(ev, immediate);
        } else {
            roster.coach_right->on_observation(ev, immediate);
        }

        for (auto& payload : immediate) {
            const bool is_bye = std::holds_alternative<protocol::CmdBye>(payload);
            protocol::CmdEvent cmd_ev = emit_cmd(aid, std::move(payload));
            if (in_setup_phase || !is_bye) {
                pending_immediate[idx].push_back(std::move(cmd_ev));
            }
        }

        if (std::holds_alternative<protocol::ObsThink>(ev.payload)) {
            think_pending[idx] = true;
        }
    };
    if (sink && sink->record_commit_diag()) {
        cb.on_commit_diag = [&](const protocol::CommitDiagRecord& rec) {
            sink->on_commit_diag(rec);
        };
    }

    engine_.reset(config.sim_config, std::move(cb));

    // Phase 1: Register 22 players in canonical order (L01..L11, R01..R11)
    for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
        const protocol::AgentId expected_aid = protocol::AgentId::from_canonical_index(i);
        const protocol::CmdInit init = roster.players[i]->initial_command();
        (void)emit_cmd(expected_aid, init);

        const protocol::AgentId aid = engine_.register_player(init);
        if (aid != expected_aid) {
            throw std::logic_error("MatchRunner: player registration order mismatch");
        }
        while (!pending_immediate[i].empty()) {
            auto batch = std::move(pending_immediate[i]);
            pending_immediate[i].clear();
            for (const auto& cmd_ev : batch) {
                engine_.apply_setup_command(aid, cmd_ev);
            }
        }
    }

    // Phase 2: Register 2 online coaches in canonical order (LC, RC)
    for (std::size_t c = 0; c < protocol::kNumOnlineCoaches; ++c) {
        const std::size_t idx = protocol::kNumPlayers + c;
        const protocol::AgentId expected_aid = protocol::AgentId::from_canonical_index(idx);
        agent::ICoachActor* coach = (c == 0) ? roster.coach_left : roster.coach_right;
        const protocol::CmdInit init = coach->initial_command();
        (void)emit_cmd(expected_aid, init);

        const protocol::AgentId aid = engine_.register_online_coach(init);
        if (aid != expected_aid) {
            throw std::logic_error("MatchRunner: online coach registration order mismatch");
        }
        while (!pending_immediate[idx].empty()) {
            auto batch = std::move(pending_immediate[idx]);
            pending_immediate[idx].clear();
            for (const auto& cmd_ev : batch) {
                engine_.apply_setup_command(aid, cmd_ev);
            }
        }
    }

    in_setup_phase = false;
    engine_.finalize_roster_and_start();

    // Phase 3: Single-threaded closed-loop synchronous decision loop
    std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents> round_cmds;
    std::array<std::uint32_t, protocol::kNumAgents> round_dgrams{};
    std::vector<protocol::CmdPayload> decision_buf;
    decision_buf.reserve(8);

    while (engine_.advance_to_next_decision_round()) {
        for (std::size_t i = 0; i < protocol::kNumAgents; ++i) {
            round_cmds[i].clear();
            round_dgrams[i] = 0;

            std::uint32_t extra_dgrams = 0;
            if (!pending_immediate[i].empty()) {
                extra_dgrams = static_cast<std::uint32_t>(pending_immediate[i].size());
                for (auto& cmd_ev : pending_immediate[i]) {
                    round_cmds[i].push_back(std::move(cmd_ev));
                }
                pending_immediate[i].clear();
            }

            if (think_pending[i]) {
                think_pending[i] = false;
                decision_buf.clear();
                const protocol::AgentId aid = protocol::AgentId::from_canonical_index(i);

                if (i < protocol::kNumPlayers) {
                    roster.players[i]->decide(decision_buf);
                } else if (i == protocol::kNumPlayers) {
                    roster.coach_left->decide(decision_buf);
                } else {
                    roster.coach_right->decide(decision_buf);
                }

                const std::size_t decision_count = decision_buf.size();
                for (auto& payload : decision_buf) {
                    round_cmds[i].push_back(emit_cmd(aid, std::move(payload)));
                }

                if (i < protocol::kNumPlayers) {
                    // librcsc ActionEffector packs all player decision commands into 1 datagram.
                    round_dgrams[i] = extra_dgrams + (decision_count > 0 ? 1U : 0U);
                } else {
                    // librcsc CoachAgent sends each online coach command as its own datagram.
                    round_dgrams[i] = extra_dgrams + static_cast<std::uint32_t>(decision_count);
                }
            } else {
                round_dgrams[i] = extra_dgrams;
            }
        }

        engine_.commit_decision_round(round_cmds, round_dgrams);
    }

    MatchResult result;
    result.final_cycle = engine_.time();
    result.score_left = engine_.team_left().point;
    result.score_right = engine_.team_right().point;
    result.total_rounds = engine_.round_ordinal();
    return result;
}

} // namespace lisan_al_gaib::runner
