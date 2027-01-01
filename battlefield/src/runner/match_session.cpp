#include "lisan_al_gaib/runner/match_session.hpp"
#include "lisan_al_gaib/agent/helios_coach.hpp"
#include "lisan_al_gaib/agent/helios_player.hpp"

#include <limits>

#include "lisan_al_gaib/protocol/validator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace lisan_al_gaib::runner {

struct MatchSession::Impl {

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


    MatchRunnerConfig config;
    ActorRoster roster;
    ArtifactSink* sink;
    std::vector<agent::HeliosPlayer> players;
    std::unique_ptr<agent::HeliosCoach> left, right;
    std::unique_ptr<sim::MatchEngine> owned_engine;
    sim::MatchEngine& engine_;
    bool complete = false;
    bool failed = false;
    std::array<AgentCmdCursor, protocol::kNumAgents> cmd_cursors{};
    std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents> pending_immediate{};
    std::array<bool, protocol::kNumAgents> think_pending{};
    bool in_setup_phase = true;

    std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents> round_cmds;
    std::array<std::uint32_t, protocol::kNumAgents> round_dgrams{};
    std::vector<protocol::CmdPayload> decision_buf;

    Impl(const MatchRunnerConfig& cfg, const ActorRoster& actors, ArtifactSink* capture,
         sim::MatchEngine* engine = nullptr)
        : config(cfg), roster(actors), sink(capture),
          owned_engine(engine ? nullptr : std::make_unique<sim::MatchEngine>()),
          engine_(engine ? *engine : *owned_engine) {
        decision_buf.reserve(8);
    }

    ~Impl() {
        // MatchRunner retains its final engine for inspection.
        if (!owned_engine) engine_.detach_callbacks();
    }

    protocol::CmdEvent emit_cmd(protocol::AgentId aid, protocol::CmdPayload payload) {
        const std::size_t idx = aid.canonical_index();
        protocol::CmdEvent ev = cmd_cursors[idx].make_cmd(aid, std::move(payload));
        if (sink) {
            sink->on_cmd(aid, ev);
        }
        return ev;
    }

    void initialize(bool reset_actors) {
        complete = false;
        failed = true;
        cmd_cursors = {};
        for (auto& pending : pending_immediate) pending.clear();
        think_pending.fill(false);
        in_setup_phase = true;
        for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
            if (!roster.players[i]) {
                throw std::invalid_argument("MatchSession: null player actor at index " + std::to_string(i));
            }
        }
        if (!roster.coach_left || !roster.coach_right) {
            throw std::invalid_argument("MatchSession: null online coach actor");
        }

        if (sink) {
            sink->reset();
        }

        if (reset_actors) {
            for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
                roster.players[i]->reset(config.player_configs[i]);
            }
            roster.coach_left->reset(config.coach_left_config);
            roster.coach_right->reset(config.coach_right_config);
        }

        sim::SimCallbacks cb;
#ifdef LISAN_AL_GAIB_HAS_ULG6
        if (sink && sink->record_ulg6()) {
            sink->ulg6_writer().attach(cb);
        }
#endif
        cb.on_obs = [this](protocol::AgentId aid, const protocol::ObsEvent& ev) {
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
            cb.on_commit_diag = [this](const protocol::CommitDiagRecord& rec) {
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

        // Prime the first think without committing a decision.
        complete = !engine_.advance_to_next_decision_round();
        failed = false;
    }

    void step() {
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
        // Drain time_up and close the log on the last commit. Otherwise
        // leave the next complete set of observations ready for decisions.
        complete = !engine_.advance_to_next_decision_round();
    }
};

MatchSession::MatchSession(const MatchRunnerConfig& cfg, const ActorRoster& roster,
                           ArtifactSink* sink, sim::MatchEngine& engine)
    : impl_(std::make_unique<Impl>(cfg, roster, sink, &engine)) {
    impl_->initialize(cfg.reset_actors);
}

MatchSession::MatchSession(const MatchRunnerConfig& cfg, const ActorRoster& roster, ArtifactSink* sink)
    : impl_(std::make_unique<Impl>(cfg, roster, sink)) {
    impl_->initialize(cfg.reset_actors);
}

MatchSession::MatchSession(const MatchRunnerConfig& cfg, ArtifactSink* sink)
    : MatchSession(cfg, sink, agent::FormationSet::load_from_dir(agent::FormationSet::default_formations_dir()),
                   nullptr) {}

MatchSession::MatchSession(const MatchRunnerConfig& cfg, ArtifactSink* sink,
                           std::shared_ptr<const agent::FormationSet> formations,
                           std::shared_ptr<const agent::KickTableData> kicks)
    : impl_(std::make_unique<Impl>(cfg, ActorRoster{}, sink)) {
    auto& m = *impl_;
    if (!kicks) {
        agent::AgentServerParams sp;
        agent::AgentPlayerParams pp;
        sp.apply(cfg.sim_config.server.to_obs_server_param(18));
        pp.apply(cfg.sim_config.player.to_obs_player_param(18));
        kicks = agent::KickTableData::create(sp, pp);
    }
    m.players.reserve(protocol::kNumPlayers);
    for (auto& slot : m.roster.players) {
        slot = &m.players.emplace_back(formations, kicks);
    }
    m.left = std::make_unique<agent::HeliosCoach>();
    m.right = std::make_unique<agent::HeliosCoach>();
    m.roster.coach_left = m.left.get();
    m.roster.coach_right = m.right.get();
    m.initialize(true);
}

MatchSession::~MatchSession() = default;

std::unique_lock<std::mutex> MatchSession::lock_if_pooled() const {
    if (!pool_mutex_) return {};
    std::unique_lock lock(*pool_mutex_, std::try_to_lock);
    if (!lock) throw std::logic_error("MatchPool is busy");
    return lock;
}

void MatchSession::reset(std::uint64_t seed) {
    auto lock = lock_if_pooled();
    if (seed > std::numeric_limits<std::int32_t>::max()) {
        throw std::invalid_argument("E1 seed out of range");
    }
    impl_->config.sim_config.seed = static_cast<std::int32_t>(seed);
    impl_->initialize(true);
}

void MatchSession::step() {
    advance(1);
}

void MatchSession::advance(std::size_t rounds) {
    auto lock = lock_if_pooled();
    advance_exclusive(rounds);
}

void MatchSession::advance_exclusive(std::size_t rounds) {
    if (impl_->failed) throw std::logic_error("Reset failed match before resuming");
    try {
        for (std::size_t i = 0; i < rounds && !done(); ++i) impl_->step();
    } catch (...) {
        impl_->failed = true;
        throw;
    }
}

ArtifactSink* MatchSession::capture() const noexcept {
    return impl_->sink;
}

bool MatchSession::done() const noexcept {
    return impl_->complete;
}

bool MatchSession::finished() const {
    auto lock = lock_if_pooled();
    return done();
}

std::uint64_t MatchSession::decision_round() const {
    auto lock = lock_if_pooled();
    return impl_->engine_.round_ordinal();
}

MatchResult MatchSession::result() const {
    auto lock = lock_if_pooled();
    if (!done()) throw std::logic_error("Match is incomplete");
    const auto& engine = impl_->engine_;
    return {engine.time(), engine.team_left().point, engine.team_right().point, engine.round_ordinal()};
}

} // namespace lisan_al_gaib::runner
