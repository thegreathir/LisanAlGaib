#include "lisan_al_gaib/sim/match_engine.hpp"

#include "lisan_al_gaib/protocol/validator.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace lisan_al_gaib::sim {

namespace {

double normalize_dash_power(const ServerParams& sp, double p) noexcept {
    return std::clamp(p, sp.min_dash_power, sp.max_dash_power);
}

double normalize_dash_angle(const ServerParams& sp, double d) noexcept {
    double dir = std::clamp(d, sp.min_dash_angle, sp.max_dash_angle);
    if (sp.dash_angle_step >= kEps) {
        dir = sp.dash_angle_step * std::rint(dir / sp.dash_angle_step);
    }
    return dir;
}

double normalize_kick_power(const ServerParams& sp, double p) noexcept {
    return std::clamp(p, sp.minpower, sp.maxpower);
}

double normalize_moment_rad(const ServerParams& sp, double deg) noexcept {
    return deg2rad(std::clamp(deg, sp.minmoment, sp.maxmoment));
}

double normalize_neck_moment_rad(const ServerParams& sp, double deg) noexcept {
    return deg2rad(std::clamp(deg, sp.minneckmoment, sp.maxneckmoment));
}

double normalize_neck_angle_rad(const ServerParams& sp, double rad) noexcept {
    return std::clamp(rad, deg2rad(sp.minneckang), deg2rad(sp.maxneckang));
}

double normalize_catch_angle_deg(const ServerParams& sp, double deg) noexcept {
    return std::clamp(deg, sp.min_catch_angle, sp.max_catch_angle);
}

Vec2 calc_leg_dash_accel(const ServerParams& sp, const PlayerState& p, const LegState& leg, double consumed_stamina) noexcept {
    const double power = normalize_dash_power(sp, leg.dash_power < 0.0 ? -consumed_stamina : consumed_stamina * 2.0);
    const double adir = std::fabs(leg.dash_dir);
    const double dir_rate = std::clamp(
        adir > 90.0
            ? sp.back_dash_rate - ((sp.back_dash_rate - sp.side_dash_rate) * (1.0 - (adir - 90.0) / 90.0))
            : sp.side_dash_rate + ((1.0 - sp.side_dash_rate) * (1.0 - adir / 90.0)),
        0.0,
        1.0
    );
    double accel_mag = std::fabs(p.effort * power * dir_rate * p.player_type->dash_power_rate);
    if (p.pos.y < 0.0) {
        accel_mag /= (p.side == SimSide::Left ? sp.slowness_on_top_for_left_team : sp.slowness_on_top_for_right_team);
    }
    Vec2 accel = Vec2::from_polar(accel_mag, normalize_angle(p.angle_body_committed + deg2rad(leg.dash_dir)));
    if (power < 0.0) {
        accel = -accel;
    }
    return accel;
}

double side_direction(SimSide s) noexcept {
    return (s == SimSide::Left) ? 0.0 : kPi;
}

} // namespace

void MatchEngine::reset(const MatchConfig& config, SimCallbacks callbacks) {
    config.validate_competition_legal();
    config_ = config;
    config_.server.random_seed = config.seed;
    if (config_.player.random_seed < 0) {
        config_.player.random_seed = config.seed;
    }
    callbacks_ = std::move(callbacks);

    rng_.seed(static_cast<std::uint32_t>(config_.seed));
    player_types_ = generate_player_types(config_.server, config_.player, config_.player.random_seed);
    field_.init_defaults(config_.server.goal_width);
    weather_.init(config_.server);
    referees_.reset();
    audio_.reset();

    // Ball
    ball_ = BallState{};
    ball_.pos = Vec2{0.0, 0.0};
    ball_.vel = Vec2{0.0, 0.0};
    ball_.accel = Vec2{0.0, 0.0};
    ball_.size = config_.server.ball_size;
    ball_.decay = config_.server.ball_decay;
    ball_.randp = config_.server.ball_rand;
    ball_.weight = config_.server.ball_weight;
    ball_.max_speed = config_.server.ball_speed_max;
    ball_.max_accel = config_.server.ball_accel_max;
    ball_.enabled = true;

    // Teams
    teams_[0] = TeamState{};
    teams_[0].side = SimSide::Left;
    teams_[0].point = config_.server.start_goal_l;
    teams_[1] = TeamState{};
    teams_[1].side = SimSide::Right;
    teams_[1].point = config_.server.start_goal_r;

    // Players (22 slots: 0..10 Left 1..11, 11..21 Right 1..11)
    for (int i = 0; i < 11; ++i) {
        for (int t = 0; t < 2; ++t) {
            const int idx = t * 11 + i;
            PlayerState& p = players_[static_cast<std::size_t>(idx)];
            p = PlayerState{};
            p.side = (t == 0) ? SimSide::Left : SimSide::Right;
            p.unum = i + 1;
            p.team_index = t;
            p.canonical_index = idx;
            p.enabled = false;
            p.connected = false;
            p.state = player_state::kDisable;
            p.player_type_id = 0;
            p.player_type = &player_types_[0];
            p.size = player_types_[0].player_size;
            p.decay = player_types_[0].player_decay;
            p.randp = config_.server.player_rand;
            p.weight = config_.server.player_weight;
            p.max_speed = player_types_[0].player_speed_max;
            p.max_accel = config_.server.player_accel_max;
            p.kick_rand = player_types_[0].kick_rand;
            p.stamina = config_.server.stamina_max;
            p.recovery = config_.server.recover_init;
            p.effort = config_.server.effort_init;
            p.stamina_capacity = config_.server.stamina_capacity;
            p.visible_angle = deg2rad(config_.server.visible_angle);
            p.visible_distance = config_.server.visible_distance;
            p.dist_qstep = config_.server.quantize_step;
            p.land_dist_qstep = config_.server.quantize_step_l;
            p.dir_qstep = 0.1;
            p.hear_capacity_from_teammate = config_.server.hear_max;
            p.hear_capacity_from_opponent = config_.server.hear_max;
            p.arm.init(config_.server.point_to_duration, config_.server.point_to_ban);
            p.pos = Vec2{-static_cast<double>(p.unum * 3 * static_cast<int>(p.side)), -kPitchWidth * 0.5 - 3.0};
            teams_[static_cast<std::size_t>(t)].player_indices[static_cast<std::size_t>(i)] = idx;
        }
    }

    // Online coaches (0=Left, 1=Right)
    for (int t = 0; t < 2; ++t) {
        auto& oc = olcoaches_[static_cast<std::size_t>(t)];
        oc = OnlineCoachState{};
        oc.side = (t == 0) ? SimSide::Left : SimSide::Right;
        oc.team_index = t;
        oc.freeform_messages_allowed = config_.server.say_coach_cnt_max;
        oc.define_messages_left = config_.server.clang_define_win;
        oc.meta_messages_left = config_.server.clang_meta_win;
        oc.advice_messages_left = config_.server.clang_advice_win;
        oc.info_messages_left = config_.server.clang_info_win;
        oc.del_messages_left = config_.server.clang_del_win;
        oc.rule_messages_left = config_.server.clang_rule_win;
        oc.last_window_reset_time = -1;
    }

    movable_order_.clear();
    movable_order_.push_back(0); // ball
    remote_player_order_.clear();
    listener_order_.clear();
    shuffle_players_.clear();
    long_kick_last_time_ = 0;
    long_kick_last_stoppage_ = 0;

    playmode_ = PlayMode::BeforeKickOff;
    time_ = 0;
    stoppage_time_ = 0;
    kick_off_side_ = SimSide::Left;
    last_playon_start_ = 0;
    ball_catcher_idx_ = -1;
    kick_off_wait_ = std::max(0, config_.server.kick_off_wait);
    connect_wait_ = std::max(0, config_.server.connect_wait);
    game_over_wait_ = config_.server.game_over_wait;
    alive_ = true;
    round_ordinal_ = 0;
    waiting_for_commit_ = false;
    time_over_drained_ = false;

    for (auto& cur : obs_cursors_) {
        cur = AgentTraceCursor{};
    }

    // SyncTimer initial state
    const int lcm = config_.server.lcm_step();
    lcmt_ = 0.0;
    c_simt_ = 1;
    c_sent_ = 1;
    c_sbt_ = 1;
    c_svt_ = 1;
    c_synch_ = 1;
    c_synch_see_ = 1;
    q_simt_ = lcm / config_.server.simulator_step;
    q_sent_ = (lcm / config_.server.send_step) * 4;
    q_sbt_ = lcm / config_.server.sense_body_step;
    q_svt_ = lcm / config_.server.send_vi_step;
    sent_synch_see_ = false;

    if (callbacks_.on_game_log_open) {
        callbacks_.on_game_log_open(*this);
    }
}

void MatchEngine::emit_obs(protocol::AgentId agent, protocol::Phase phase, protocol::ObsPayload payload) {
    const std::size_t idx = agent.canonical_index();
    auto& cur = obs_cursors_[idx];

    // Match Trace v1 envelope rules from harness/protocol_decoder.py verbatim:
    if (std::holds_alternative<protocol::ObsInit>(payload) ||
        std::holds_alternative<protocol::ObsCoachInit>(payload)) {
        cur.cycle = 0;
        cur.stopped_count = 0;
    } else if (const auto* sb = std::get_if<protocol::ObsSenseBody>(&payload)) {
        if (!cur.has_primary || sb->time > cur.last_primary_cycle) {
            cur.cycle = sb->time;
            cur.stopped_count = 0;
        } else if (sb->time == cur.last_primary_cycle) {
            cur.stopped_count += 1;
        }
        cur.has_primary = true;
        cur.last_primary_cycle = sb->time;
        cur.primary_count += 1;
    } else if (const auto* sg = std::get_if<protocol::ObsSeeGlobal>(&payload)) {
        if (!cur.has_primary || sg->time > cur.last_primary_cycle) {
            cur.cycle = sg->time;
            cur.stopped_count = 0;
        } else if (sg->time == cur.last_primary_cycle) {
            cur.stopped_count += 1;
        }
        cur.has_primary = true;
        cur.last_primary_cycle = sg->time;
        cur.primary_count += 1;
    } else if (const auto* see = std::get_if<protocol::ObsSee>(&payload)) {
        if (see->time > cur.cycle) {
            cur.cycle = see->time;
            cur.stopped_count = 0;
        }
    } else if (const auto* hear = std::get_if<protocol::ObsHear>(&payload)) {
        if (hear->time > cur.cycle) {
            cur.cycle = hear->time;
            cur.stopped_count = 0;
        }
    } else if (std::holds_alternative<protocol::ObsClangVer>(payload) ||
               std::holds_alternative<protocol::ObsOk>(payload)) {
        phase = (cur.cycle <= 0 && cur.primary_count == 0)
            ? protocol::Phase::ParamSetup
            : protocol::Phase::Control;
    }

    if (cur.ord_cycle != cur.cycle || cur.ord_stopped != cur.stopped_count) {
        cur.ord_cycle = cur.cycle;
        cur.ord_stopped = cur.stopped_count;
        cur.phase_ordinals.fill(0);
    }
    const std::uint16_t ordinal = cur.phase_ordinals[static_cast<std::size_t>(phase)]++;

    protocol::ObsEvent ev;
    ev.stream_index = cur.stream_index++;
    ev.cycle = cur.cycle;
    ev.stopped_count = cur.stopped_count;
    ev.phase = phase;
    ev.message_ordinal = ordinal;
    ev.payload = std::move(payload);

    protocol::validate_obs_event(agent.role, ev);

    if (callbacks_.on_obs) {
        callbacks_.on_obs(agent, ev);
    }
}

protocol::AgentId MatchEngine::register_player(const protocol::CmdInit& init) {
    TeamState* team = nullptr;
    if (teams_[0].name.empty()) {
        teams_[0].name = init.team_name;
        teams_[0].enabled = true;
        team = &teams_[0];
    } else if (teams_[0].name == init.team_name) {
        team = &teams_[0];
    } else if (teams_[1].name.empty()) {
        teams_[1].name = init.team_name;
        teams_[1].enabled = true;
        team = &teams_[1];
    } else if (teams_[1].name == init.team_name) {
        team = &teams_[1];
    } else {
        throw std::runtime_error("Too many teams during register_player: " + init.team_name);
    }

    PlayerState* slot = nullptr;
    for (int idx : team->player_indices) {
        auto& p = players_[static_cast<std::size_t>(idx)];
        if (!p.connected && !p.dismissed) {
            slot = &p;
            break;
        }
    }
    if (!slot) {
        throw std::runtime_error("No more player slots for team: " + init.team_name);
    }

    slot->version = init.version;
    slot->goalie = init.goalie;
    slot->connected = true;
    slot->enabled = true;
    slot->state = player_state::kStand | (init.goalie ? player_state::kGoalie : 0U);
    slot->angle_body_committed = side_direction(slot->side);
    slot->angle_body = slot->angle_body_committed;
    slot->goalie_catch_ban = 0;
    slot->goalie_moves_since_catch = 0;

    team->ptype_used_count[-1] += 1;

    remote_player_order_.push_back(slot->canonical_index);
    movable_order_.push_back(slot->canonical_index + 1);

    const protocol::AgentId id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(slot->canonical_index));

    // sendInit(): (init <side> <unum> <play_mode>), server_param, player_param, 18 x player_type
    emit_obs(id, protocol::Phase::Init, protocol::ObsInit{
        to_proto_side(slot->side),
        static_cast<std::uint8_t>(slot->unum),
        std::string(playmode_to_string(playmode_))
    });
    const int ver = static_cast<int>(slot->version);
    emit_obs(id, protocol::Phase::ParamSetup, config_.server.to_obs_server_param(ver));
    emit_obs(id, protocol::Phase::ParamSetup, config_.player.to_obs_player_param(ver));
    for (const auto& pt : player_types_) {
        emit_obs(id, protocol::Phase::ParamSetup, pt.to_obs_player_type(ver));
    }

    // initObservationMode(): v18 automatically enables synch_see and emits (ok synch_see)
    if (slot->version >= 18.0) {
        slot->synch_see = true;
        slot->high_quality = true;
        slot->visible_angle = deg2rad(config_.server.visible_angle) * (4.0 / 3.0);
        slot->visual_send_interval = 2;
        emit_obs(id, protocol::Phase::ParamSetup, protocol::ObsOk{"synch_see", {}});
    }

    return id;
}

protocol::AgentId MatchEngine::register_online_coach(const protocol::CmdInit& init) {
    OnlineCoachState* oc = nullptr;
    if (!teams_[0].name.empty() && teams_[0].name == init.team_name) {
        oc = &olcoaches_[0];
    } else if (!teams_[1].name.empty() && teams_[1].name == init.team_name) {
        oc = &olcoaches_[1];
    } else {
        throw std::runtime_error("Unknown team for online coach: " + init.team_name);
    }
    if (oc->assigned) {
        throw std::runtime_error("Team already has online coach: " + init.team_name);
    }

    oc->assigned = true;
    oc->connected = true;
    oc->version = init.version;
    if (init.coach_name) {
        oc->name = *init.coach_name;
    }

    const protocol::AgentId id = protocol::AgentId{to_proto_side(oc->side), 0, protocol::AgentRole::OnlineCoach};

    emit_obs(id, protocol::Phase::Init, protocol::ObsCoachInit{to_proto_side(oc->side)});
    const int ver = static_cast<int>(oc->version);
    emit_obs(id, protocol::Phase::ParamSetup, config_.server.to_obs_server_param(ver));
    emit_obs(id, protocol::Phase::ParamSetup, config_.player.to_obs_player_param(ver));
    for (const auto& pt : player_types_) {
        emit_obs(id, protocol::Phase::ParamSetup, pt.to_obs_player_type(ver));
    }

    // Canonical sendPlayerClangVer() in players_ order (L01..L11, R01..R11)
    for (const auto& p : players_) {
        if (p.enabled && (p.clang_min_ver != 0 || p.clang_max_ver != 0)) {
            std::string pname = "(p \"" + team(p.side).name + "\" " + std::to_string(p.unum);
            if (p.goalie) pname += " goalie";
            pname += ")";
            emit_obs(id, protocol::Phase::Control, protocol::ObsClangVer{pname, p.clang_min_ver, p.clang_max_ver});
        }
    }

    return id;
}

void MatchEngine::apply_setup_command(protocol::AgentId agent, const protocol::CmdEvent& cmd) {
    if (agent.role == protocol::AgentRole::Player) {
        apply_player_command(players_[agent.canonical_index()], cmd);
    } else {
        const std::size_t cidx = (agent.side == protocol::Side::Left) ? 0 : 1;
        apply_coach_command(olcoaches_[cidx], cmd);
    }
}

void MatchEngine::finalize_roster_and_start() {
    // Canonicalize containers exactly matching patch 0004 canonicalizeDeterministicContainers()
    remote_player_order_.clear();
    remote_player_order_.reserve(protocol::kNumPlayers);
    for (int i = 0; i < static_cast<int>(protocol::kNumPlayers); ++i) {
        remote_player_order_.push_back(i);
    }
    listener_order_.clear();
    listener_order_.reserve(protocol::kNumAgents);
    for (int i = 0; i < static_cast<int>(protocol::kNumAgents); ++i) {
        listener_order_.push_back(i);
    }
    movable_order_.clear();
    movable_order_.reserve(protocol::kNumPlayers + 1);
    movable_order_.push_back(0); // ball
    for (int i = 0; i < static_cast<int>(protocol::kNumPlayers); ++i) {
        movable_order_.push_back(i + 1);
    }
    shuffle_players_.clear();
    shuffle_players_.reserve(protocol::kNumPlayers);
    for (int i = 0; i < static_cast<int>(protocol::kNumPlayers); ++i) {
        shuffle_players_.push_back(i);
    }
}

bool MatchEngine::advance_to_next_decision_round() {
    if (waiting_for_commit_) {
        return alive_;
    }

    const int lcm = config_.server.lcm_step();
    const int sim_step = config_.server.simulator_step;
    const int sb_step = config_.server.sense_body_step;
    const double send_quarter = config_.server.send_step * 0.25;
    const int vi_step = config_.server.send_vi_step;

    while (alive_) {
        lcmt_ += kTimeDeltaMs;

        if (lcmt_ >= sim_step * c_simt_) {
            do_new_simulator_step();
            if (q_simt_ <= c_simt_) c_simt_ = 1;
            else ++c_simt_;
            sent_synch_see_ = false;
            if (!alive_) break;
        }

        if (lcmt_ >= sb_step * c_sbt_) {
            do_send_sense_body();
            c_sbt_ = static_cast<int>(std::floor(lcmt_ / sb_step));
            if (q_sbt_ <= c_sbt_) c_sbt_ = 1;
            else ++c_sbt_;
        }

        if (lcmt_ >= send_quarter * c_sent_) {
            do_send_visuals();
            c_sent_ = static_cast<int>(std::floor(lcmt_ / send_quarter));
            if (q_sent_ <= c_sent_) c_sent_ = 1;
            else ++c_sent_;
        }

        if (!sent_synch_see_ &&
            lcmt_ >= (sim_step * (c_synch_see_ - 1) + config_.server.synch_see_offset)) {
            do_send_synch_visuals();
            ++c_synch_see_;
            sent_synch_see_ = true;
        }

        if (lcmt_ >= vi_step * c_svt_) {
            do_send_coach_messages();
            c_svt_ = static_cast<int>(std::floor(lcmt_ / vi_step));
            if (q_svt_ <= c_svt_) c_svt_ = 1;
            else ++c_svt_;
        }

        bool triggered_think = false;
        if (lcmt_ >= sim_step * (c_synch_ - 1) + config_.server.synch_offset) {
            ++c_synch_;
            triggered_think = true;
        }

        if (lcmt_ >= lcm) {
            lcmt_ = 0.0;
            c_synch_ = 1;
            c_synch_see_ = 1;
        }

        if (triggered_think) {
            if (time_over_drained_) {
                continue; // All 24 agents disconnected on time_up; finish game_over_wait -> finalize_match()
            }
            // Emit (think) to all connected players (canonical order) and online coaches
            for (const auto& p : players_) {
                if (p.dismissed) continue;
                if (!p.enabled || !p.connected) {
                    throw std::runtime_error("Unexpected player disconnect before time_over");
                }
                const auto id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(p.canonical_index));
                emit_obs(id, protocol::Phase::Think, protocol::ObsThink{});
            }
            for (const auto& oc : olcoaches_) {
                if (oc.assigned && oc.connected) {
                    const auto id = protocol::AgentId{to_proto_side(oc.side), 0, protocol::AgentRole::OnlineCoach};
                    emit_obs(id, protocol::Phase::Think, protocol::ObsThink{});
                }
            }
            waiting_for_commit_ = true;
            return true;
        }
    }

    return false;
}

void MatchEngine::commit_decision_round(
    const std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents>& round_cmds,
    const std::array<std::uint32_t, protocol::kNumAgents>& round_dgram_counts
) {
    if (!waiting_for_commit_) {
        throw std::logic_error("commit_decision_round called when not waiting for commit");
    }
    waiting_for_commit_ = false;

    // Matches Stadium::applyDelayedLongKicks() called at start of commit round
    if (long_kick_last_time_ != time_ && long_kick_last_stoppage_ != stoppage_time_) {
        long_kick_last_time_ = time_;
        long_kick_last_stoppage_ = stoppage_time_;
        rng_.shuffle(shuffle_players_.begin(), shuffle_players_.end());
    }

    // Start each round in canonical order, independent of prior sensor shuffles.
    std::array<int, protocol::kNumPlayers> indices;
    std::size_t active_count = 0;
    for (const auto& p : players_) {
        if (p.enabled && p.connected) indices[active_count++] = p.canonical_index;
    }
    auto commit_players = std::span(indices).first(active_count);
    rng_.shuffle(commit_players.begin(), commit_players.end());

    const std::uint32_t rng_before = rng_.peek_next();

    // Apply each player's commands in shuffled player order, preserving per-player submission order
    for (int pidx : commit_players) {
        auto& p = players_[static_cast<std::size_t>(pidx)];
        for (const auto& cmd : round_cmds[static_cast<std::size_t>(pidx)]) {
            apply_player_command(p, cmd);
        }
    }

    // Apply online coaches in canonical LC, RC order
    for (std::size_t c = 0; c < 2; ++c) {
        auto& oc = olcoaches_[c];
        for (const auto& cmd : round_cmds[protocol::kNumPlayers + c]) {
            apply_coach_command(oc, cmd);
        }
    }

    // Stadium::removeDisconnectedClients runs after both player and coach input.
    // Preserve the current relative order of each independently shuffled list.
    std::erase_if(remote_player_order_, [&](int idx) {
        auto& p = players_[static_cast<std::size_t>(idx)];
        if (p.connected) return false;
        if (!p.dismissed) {
            throw std::runtime_error("Unexpected player disconnect before time_over");
        }
        disable_player(p); // Upstream cleanup retains RED_CARD and clears DISCARD.
        std::erase(listener_order_, idx);
        return true;
    });

    const std::uint32_t rng_after = rng_.peek_next();

    if (callbacks_.on_commit_diag) {
        protocol::CommitDiagRecord diag;
        diag.round = round_ordinal_;
        diag.cycle = time_;
        diag.stopped = static_cast<std::uint32_t>(stoppage_time_);
        diag.playmode = static_cast<std::int32_t>(playmode_);
        diag.rng_before = rng_before;
        diag.rng_after = rng_after;
        diag.perm.reserve(protocol::kNumPlayers);
        for (int pidx : commit_players) {
            diag.perm.push_back(protocol::AgentId::from_canonical_index(static_cast<std::size_t>(pidx)).to_string());
        }
        for (std::size_t i = 0; i < protocol::kNumAgents; ++i) {
            const auto id = protocol::AgentId::from_canonical_index(i).to_string();
            diag.dgrams.emplace(id, round_dgram_counts[i]);
        }
        callbacks_.on_commit_diag(diag);
    }
    ++round_ordinal_;
}

void MatchEngine::finalize_match() {
    if (!alive_ && time_over_drained_) {
        return;
    }
    // Emit ULG6 result message: (msg <time> 1 "(result 197001010000 <team_l>_<score_l>-vs-<team_r>_<score_r>)")
    if (callbacks_.on_game_log_msg) {
        const std::string result_msg =
            "(result 197001010000 " + teams_[0].name + "_" + std::to_string(teams_[0].point) +
            "-vs-" + teams_[1].name + "_" + std::to_string(teams_[1].point) + ")";
        callbacks_.on_game_log_msg(*this, time_, 1, result_msg);
    }
    if (callbacks_.on_game_log_close) {
        callbacks_.on_game_log_close(*this);
    }
    alive_ = false;
    time_over_drained_ = true;
}

// =========================================================================
// Simulation step & AutoMode
// =========================================================================

void MatchEngine::do_new_simulator_step() {
    step();
    check_auto_mode();
}

void MatchEngine::check_auto_mode() {
    if (!config_.server.auto_mode) return;

    const int max_time = config_.server.half_time_cycles() * config_.server.nr_normal_halfs +
                         config_.server.extra_half_time_cycles() * config_.server.nr_extra_halfs;

    if (playmode_ == PlayMode::BeforeKickOff && time_ < max_time) {
        if (remote_player_order_.size() == protocol::kNumPlayers || time_ > 0) {
            if (kick_off_wait_ > 0) --kick_off_wait_;
        } else {
            if (connect_wait_ > 0) --connect_wait_;
        }
        if (kick_off_wait_ <= 0 || connect_wait_ <= 0) {
            kick_off();
        }
    } else {
        kick_off_wait_ = std::max(0, config_.server.kick_off_wait);
        connect_wait_ = std::max(0, config_.server.connect_wait);
    }

    if (playmode_ == PlayMode::TimeOver) {
        if (game_over_wait_ > 0) --game_over_wait_;
        if (game_over_wait_ <= 0) {
            finalize_match();
        }
    } else {
        game_over_wait_ = config_.server.game_over_wait;
    }
}

void MatchEngine::step() {
    // 1. Apply leg effects & reset command flags
    for (auto& p : players_) {
        apply_dash_effect(p);
        reset_player_command_flags(p);
        p.arm.inc_age();
    }

    for (auto& oc : olcoaches_) {
        oc.done_received = false;
        check_coach_message_queue(oc);
        update_coach_messages_left(oc);
    }

    // 2. Update objects & run referees
    if (playmode_ == PlayMode::BeforeKickOff) {
        turn_movable_objects();
        ++stoppage_time_;
        referees_.analyse(*this);
    } else if (is_stoppage_playmode(playmode_)) {
        const PlayMode prev_pm = playmode_;
        clear_ball_catcher();
        inc_movable_objects();
        ++stoppage_time_;
        referees_.analyse(*this);
        if (prev_pm != playmode_) {
            ++time_;
            stoppage_time_ = 0;
        }
    } else if (playmode_ != PlayMode::BeforeKickOff && playmode_ != PlayMode::TimeOver) {
        inc_movable_objects();
        ++time_;
        stoppage_time_ = 0;
        referees_.analyse(*this);
    } else if (playmode_ == PlayMode::TimeOver) {
        ++stoppage_time_;
    }

    // 3. Stamina & capacity
    for (auto& p : players_) {
        if (!p.enabled) continue;
        update_player_stamina(p);
        update_player_capacity(p);
    }

    if (stoppage_time_ == 0 && time_ > 0 && config_.server.nr_normal_halfs > 0 &&
        time_ % (config_.server.nr_normal_halfs * config_.server.half_time_cycles()) == 0) {
        for (auto& oc : olcoaches_) {
            if (oc.freeform_messages_allowed > 0) {
                oc.freeform_messages_allowed += config_.server.say_coach_cnt_max;
            }
        }
    }

    // 4. Write game log
    if (callbacks_.on_game_log_step) {
        callbacks_.on_game_log_step(*this);
    }

    // 5. Reset player transient state flags
    for (auto& p : players_) {
        reset_player_state(p);
    }
}

void MatchEngine::turn_movable_objects() {
    rng_.shuffle(movable_order_.begin(), movable_order_.end());
    for (int id : movable_order_) {
        if (id == 0) continue; // ball has no turn
        auto& p = players_[static_cast<std::size_t>(id - 1)];
        p.angle_body_committed = p.angle_body;
        p.angle_neck_committed = p.angle_neck;
        p.vel = Vec2{};
        p.accel = Vec2{};
    }
}

void MatchEngine::inc_movable_objects() {
    rng_.shuffle(movable_order_.begin(), movable_order_.end());
    for (int id : movable_order_) {
        if (id == 0) {
            if (ball_.enabled) inc_object(ball_, true, nullptr);
        } else {
            auto& p = players_[static_cast<std::size_t>(id - 1)];
            if (p.enabled) inc_object(p, false, &p);
        }
    }

    collisions();

    if (ball_catcher_idx_ >= 0) {
        const auto& c = players_[static_cast<std::size_t>(ball_catcher_idx_)];
        const Vec2 rpos = Vec2::from_polar(c.size + config_.server.ball_size, c.angle_body_committed);
        ball_.pos = c.pos + rpos;
    }
}

void MatchEngine::inc_object(MovableObject& obj, bool is_ball, PlayerState* p) {
    if (obj.accel.x != 0.0 || obj.accel.y != 0.0) {
        const double max_a = is_ball ? obj.max_accel : p->effective_max_accel();
        const double max_s = is_ball ? obj.max_speed : p->effective_max_speed();

        double tmp = obj.accel.r();
        if (tmp > max_a) {
            obj.accel *= (max_a / tmp);
        }
        obj.vel += obj.accel;
        tmp = obj.vel.r();
        if (tmp > max_s) {
            obj.vel *= (max_s / tmp);
        }
    }

    if (p) {
        p->angle_body_committed = p->angle_body;
        p->angle_neck_committed = p->angle_neck;
    }

    // MPObject::noise(): rcssserver calls PVector::fromPolar(drand(0, maxrnd), drand(-pi, pi))
    // On GCC x86-64, arguments evaluate right-to-left: nth first, then nr.
    {
        const double maxrnd = obj.randp * obj.vel.r();
        const double nth = rng_.drand(-kPi, kPi);
        const double nr = rng_.drand(0.0, maxrnd);
        obj.vel += Vec2::from_polar(nr, nth);
    }

    // MPObject::wind(): PVector(x_expr, y_expr) evaluates y_expr before x_expr on GCC x86-64.
    // Note: rcssserver always does M_vel += wind() even when wind() returns (0.0, 0.0),
    // which normalizes IEEE-754 -0.0 to +0.0.
    if (weather_.wind_rand >= kEps) {
        const double speed = obj.vel.r();
        const double denom = obj.weight * 10000.0;
        const double wy = rng_.drand(-weather_.wind_rand, weather_.wind_rand);
        const double wx = rng_.drand(-weather_.wind_rand, weather_.wind_rand);
        obj.vel.x += speed * (weather_.wind_vector.x + wx) / denom;
        obj.vel.y += speed * (weather_.wind_vector.y + wy) / denom;
    } else {
        obj.vel += Vec2{0.0, 0.0};
    }

    CircleArea post = nearest_post(obj.pos, obj.size, config_.server.goal_width);
    while ((obj.pos - post.center).r() < post.radius) {
        Vec2 diff = obj.pos - post.center;
        if (diff == Vec2{}) {
            diff = Vec2::from_polar(post.radius, rng_.drand(-kPi, kPi));
        } else {
            diff.normalize(post.radius);
        }
        obj.pos = post.center + diff;
        while ((obj.pos - post.center).r() < post.radius) {
            diff.normalize(diff.r() * 1.01);
            obj.pos = post.center + diff;
        }
        if (obj.vel.x != 0.0 || obj.vel.y != 0.0) {
            const Vec2 pos2center = post.center - obj.pos;
            obj.vel.rotate(-pos2center.th());
            obj.vel.x = -obj.vel.x;
            obj.vel.rotate(pos2center.th());
        }
        post = nearest_post(obj.pos, obj.size, config_.server.goal_width);
        if (p) {
            p->post_collide = true;
            p->state |= player_state::kPostCollide;
        }
    }

    Vec2 new_pos = obj.pos + obj.vel;
    CircleArea second_post = nearest_post(new_pos, obj.size, config_.server.goal_width);
    Vec2 inter;
    bool second = false;

    while (obj.pos != new_pos &&
           (intersect_segment_circle(obj.pos, new_pos, post, inter) ||
            (post != second_post && (second = intersect_segment_circle(obj.pos, new_pos, second_post, inter))))) {
        obj.pos = inter;
        Vec2 rem = new_pos - obj.pos;
        const Vec2 coll_2_circle = (second ? second_post.center : post.center) - obj.pos;

        // Preserve upstream exact +180.0 bug/quirk (radians + 180.0)!
        obj.pos += Vec2::from_polar(kEps, coll_2_circle.th() + 180.0);

        rem.rotate(-coll_2_circle.th());
        rem.x = -rem.x;
        rem.rotate(coll_2_circle.th());

        new_pos = obj.pos + rem;
        post = nearest_post(obj.pos, obj.size, config_.server.goal_width);
        second_post = nearest_post(new_pos, obj.size, config_.server.goal_width);

        obj.vel = Vec2::from_polar(obj.vel.r(), rem.th());
        second = false;

        if (p) {
            p->post_collide = true;
            p->state |= player_state::kPostCollide;
        }
    }

    obj.pos = new_pos;
    obj.vel *= obj.decay;
    obj.accel = Vec2{0.0, 0.0};
}

void MatchEngine::collisions() {
    bool col = false;
    int max_loop = 10;
    do {
        col = false;
        ball_.clear_collision();
        for (auto& p : players_) {
            p.clear_collision();
        }

        // Player-to-ball
        for (std::size_t i = 0; i < players_.size(); ++i) {
            auto& p = players_[i];
            if (p.enabled && &p != (ball_catcher_idx_ >= 0 ? &players_[static_cast<std::size_t>(ball_catcher_idx_)] : nullptr) &&
                p.pos.distance2(ball_.pos) < std::pow(p.size + ball_.size, 2)) {
                col = true;
                p.ball_collide = true;
                p.state |= (player_state::kBallToPlayer | player_state::kBallCollide);
                referees_.on_ball_touched(*this, static_cast<int>(i));
                calc_ball_collision_pos(p);
            }
        }

        // Player-to-player
        for (std::size_t i = 0; i < players_.size() - 1; ++i) {
            for (std::size_t j = i + 1; j < players_.size(); ++j) {
                if (players_[i].enabled && players_[j].enabled &&
                    players_[i].pos.distance2(players_[j].pos) < std::pow(players_[i].size + players_[j].size, 2)) {
                    col = true;
                    players_[i].player_collide = true;
                    players_[i].state |= player_state::kPlayerCollide;
                    players_[j].player_collide = true;
                    players_[j].state |= player_state::kPlayerCollide;
                    calc_collision_pos(players_[i], players_[j]);
                }
            }
        }

        ball_.move_to_collision_pos();
        for (auto& p : players_) {
            p.move_to_collision_pos();
        }
        --max_loop;
    } while (col && max_loop > 0);

    ball_.update_collision_vel();
    for (auto& p : players_) {
        p.update_collision_vel();
    }
}

void MatchEngine::calc_ball_collision_pos(PlayerState& p) {
    if (playmode_ == PlayMode::PlayOn) {
        calc_collision_pos(ball_, p);
        return;
    }
    Vec2 b2p;
    if (ball_.pos == p.pos) {
        const double p_ang = rng_.drand(-kPi, kPi);
        b2p = Vec2::from_polar(ball_.size + p.size + kEps, p_ang);
    } else {
        b2p = p.pos - ball_.pos;
        b2p.normalize(ball_.size + p.size + kEps);
    }
    ball_.collide(ball_.pos);
    p.collide(ball_.pos + b2p);
}

void MatchEngine::calc_collision_pos(MovableObject& a, MovableObject& b) {
    Vec2 mid = (a.pos + b.pos) / 2.0;
    Vec2 mid2a = a.pos - mid;
    Vec2 mid2b = b.pos - mid;

    if (a.pos == b.pos || (mid2a.r() < kEps && mid2b.r() < kEps)) {
        const double a_ang = rng_.drand(-kPi, kPi);
        const double b_ang = normalize_angle(a_ang + kPi);
        mid2a = Vec2::from_polar((a.size + b.size) / 2.0 + kEps, a_ang);
        mid2b = Vec2::from_polar((a.size + b.size) / 2.0 + kEps, b_ang);
    } else {
        mid2a.normalize((a.size + b.size) / 2.0 + kEps);
        mid2b.normalize((a.size + b.size) / 2.0 + kEps);
    }

    Vec2 apos = mid + mid2a;
    Vec2 bpos = mid + mid2b;
    const double col_dist2 = std::pow(a.size + b.size, 2);
    int count = 0;
    while (apos.distance2(bpos) < col_dist2 && count < 10) {
        mid2a.normalize(mid2a.r() * 1.0001);
        mid2b.normalize(mid2b.r() * 1.0001);
        apos = mid + mid2a;
        bpos = mid + mid2b;
        ++count;
    }
    a.collide(apos);
    b.collide(bpos);
}

// =========================================================================
// Sensor dispatch hooks (exact SyncTimer order + shuffles)
// =========================================================================

void MatchEngine::do_send_sense_body() {
    rng_.shuffle(remote_player_order_.begin(), remote_player_order_.end());

    for (int idx : remote_player_order_) {
        auto& p = players_[static_cast<std::size_t>(idx)];
        if (p.enabled && p.connected) {
            const auto id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(idx));
            emit_obs(id, protocol::Phase::Body, build_sense_body(*this, p));
        }
        p.ball_collide = false;
        p.player_collide = false;
        p.post_collide = false;
    }

    // Flush queued player/self/coach audio in current M_listeners order (Stadium::doSendSenseBody)
    for (int lidx : listener_order_) {
        audio_.flush_listener_audio(*this, lidx);
    }
}

void MatchEngine::do_send_visuals() {
    rng_.shuffle(remote_player_order_.begin(), remote_player_order_.end());

    for (int idx : remote_player_order_) {
        auto& p = players_[static_cast<std::size_t>(idx)];
        if (p.enabled && p.connected && !p.synch_see) {
            ++p.visual_send_count;
            if (p.visual_send_count >= p.visual_send_interval) {
                p.visual_send_count = 0;
                const auto id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(idx));
                emit_obs(id, protocol::Phase::Visual, build_visual_see(*this, p));
            }
        }
    }
}

void MatchEngine::do_send_synch_visuals() {
    rng_.shuffle(remote_player_order_.begin(), remote_player_order_.end());

    for (int idx : remote_player_order_) {
        auto& p = players_[static_cast<std::size_t>(idx)];
        if (p.enabled && p.connected && p.synch_see) {
            ++p.visual_send_count;
            if (p.visual_send_count >= p.visual_send_interval) {
                p.visual_send_count = 0;
                const auto id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(idx));
                emit_obs(id, protocol::Phase::Visual, build_visual_see(*this, p));
            }
        }
    }
}

void MatchEngine::do_send_coach_messages() {
    for (int c = 0; c < 2; ++c) {
        const auto& oc = olcoaches_[static_cast<std::size_t>(c)];
        if (oc.assigned && oc.connected && oc.eye_on) {
            const auto id = protocol::AgentId{to_proto_side(oc.side), 0, protocol::AgentRole::OnlineCoach};
            emit_obs(id, protocol::Phase::Visual, build_coach_see_global(*this, oc));
        }
    }
}

// =========================================================================
// Playmode & Stadium mutations
// =========================================================================

void MatchEngine::change_play_mode(PlayMode pm) {
    playmode_ = pm;
    referees_.on_play_mode_change(*this, pm);

    if (pm == PlayMode::KickOffLeft || pm == PlayMode::KickInLeft ||
        pm == PlayMode::FreeKickLeft || pm == PlayMode::IndFreeKickLeft ||
        pm == PlayMode::CornerKickLeft || pm == PlayMode::GoalKickLeft ||
        pm == PlayMode::IllegalDefenseRight) {
        kick_off_side_ = SimSide::Left;
    } else if (pm == PlayMode::KickOffRight || pm == PlayMode::KickInRight ||
               pm == PlayMode::FreeKickRight || pm == PlayMode::IndFreeKickRight ||
               pm == PlayMode::CornerKickRight || pm == PlayMode::GoalKickRight ||
               pm == PlayMode::IllegalDefenseLeft) {
        kick_off_side_ = SimSide::Right;
    } else if (pm == PlayMode::DropBall) {
        kick_off_side_ = SimSide::Neutral;
    }

    if (pm == PlayMode::PlayOn) {
        last_playon_start_ = time_;
    }

    if (pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight) {
        send_referee_audio(playmode_to_string(pm));
    }
}

void MatchEngine::place_ball(SimSide side, const Vec2& pos) {
    ball_.pos = pos;
    ball_.vel = Vec2{};
    ball_.accel = Vec2{};
    kick_off_side_ = side;
}

void MatchEngine::place_ball(PlayMode pm, SimSide side, const Vec2& pos) {
    place_ball(side, pos);
    change_play_mode(pm);
}

void MatchEngine::move_ball(const Vec2& pos, const Vec2& vel) {
    ball_.pos = pos;
    ball_.vel = vel;
    ball_.accel = Vec2{};
}

void MatchEngine::place_players_in_field() {
    const double max_x = kPitchLength * 0.5 + kPitchMargin;
    const double max_y = kPitchWidth * 0.5 + kPitchMargin;
    for (auto& p : players_) {
        if (!p.enabled) continue;
        p.pos.x = std::clamp(p.pos.x, -max_x, max_x);
        p.pos.y = std::clamp(p.pos.y, -max_y, max_y);
    }
}

void MatchEngine::recovery_players() {
    for (auto& p : players_) {
        if (!p.enabled) continue;
        p.stamina = config_.server.stamina_max;
        p.recovery = 1.0;
        p.effort = p.player_type->effort_max;
        p.stamina_capacity = config_.server.stamina_capacity;
        p.consumed_stamina = 0.0;
        p.hear_capacity_from_teammate = config_.server.hear_max;
        p.hear_capacity_from_opponent = config_.server.hear_max;
    }
}

void MatchEngine::assign_player_types() {
    for (auto& t : teams_) {
        if (!t.enabled) continue;
        std::map<int, int> ptype_count;
        t.ptype_used_count.clear();
        for (int i = -1; i < config_.player.player_types; ++i) {
            ptype_count[i] = 0;
            t.ptype_used_count[i] = 0;
        }
        for (int idx : t.player_indices) {
            const auto& p = players_[static_cast<std::size_t>(idx)];
            if (!p.connected) continue;
            const int type = p.substituted ? p.player_type_id : -1;
            ptype_count[type] += 1;
            t.ptype_used_count[type] += 1;
        }
        if (config_.player.allow_mult_default_type ||
            (config_.server.nr_normal_halfs == 0 && config_.server.nr_extra_halfs == 0)) {
            continue;
        }

        std::vector<int> order;
        for (int idx : t.player_indices) {
            const auto& p = players_[static_cast<std::size_t>(idx)];
            if (!p.connected) continue;
            if (p.goalie) order.insert(order.begin(), idx);
            else order.push_back(idx);
        }

        for (int idx : order) {
            auto& p = players_[static_cast<std::size_t>(idx)];
            const int old_type = p.substituted ? p.player_type_id : -1;
            if (old_type >= 0 && t.ptype_used_count[old_type] <= config_.player.pt_max) {
                continue;
            }
            for (int type = 0; type < config_.player.player_types; ++type) {
                if (t.ptype_used_count[type] >= config_.player.pt_max) continue;
                ptype_count[type] += 1;
                t.ptype_used_count[type] += 1;
                ptype_count[old_type] -= 1;
                t.ptype_used_count[old_type] -= 1;
                if (p.player_type_id != type) {
                    p.player_type_id = type;
                    p.player_type = &player_types_[static_cast<std::size_t>(type)];
                    p.max_speed = p.player_type->player_speed_max;
                    p.decay = p.player_type->player_decay;
                    p.size = p.player_type->player_size;
                    p.kick_rand = p.player_type->kick_rand;
                    p.stamina = config_.server.stamina_max;
                    p.recovery = 1.0;
                    p.effort = p.player_type->effort_max;
                    p.stamina_capacity = config_.server.stamina_capacity;
                    p.consumed_stamina = 0.0;
                    p.hear_capacity_from_teammate = config_.server.hear_max;
                    p.hear_capacity_from_opponent = config_.server.hear_max;
                    p.state &= (player_state::kStand | player_state::kGoalie | player_state::kDiscard);
                    p.card_count = 0;
                    p.substituted = true;
                    broadcast_substitution(p.side, p.unum, type);
                }
                break;
            }
        }
    }
}

void MatchEngine::kick_off() {
    const int ht = config_.server.half_time_cycles();
    const int eht = config_.server.extra_half_time_cycles();
    const int normal_time = ht * config_.server.nr_normal_halfs;

    if (playmode_ == PlayMode::BeforeKickOff &&
        (ht <= 0 ||
         (time_ <= normal_time && time_ % ht == 0) ||
         (time_ > normal_time && eht > 0 && (time_ - normal_time) % eht == 0))) {
        int cur_t = time_;
        int period = ht;
        if (cur_t > normal_time) {
            cur_t -= normal_time;
            period = eht;
        }
        const bool left_ko = (period <= 0 || (cur_t / period) % 2 == 0);
        if (config_.server.nr_normal_halfs >= 0 && time_ < normal_time) {
            recovery_players();
        }
        place_ball(left_ko ? SimSide::Left : SimSide::Right, Vec2{0.0, 0.0});
        if (left_ko && time_ == 0) {
            assign_player_types();
        }
        change_play_mode(left_ko ? PlayMode::KickOffLeft : PlayMode::KickOffRight);
    }
}

void MatchEngine::call_half_time(SimSide kick_off_side, int half_time_count) {
    ball_catcher_idx_ = -1;
    place_ball(kick_off_side, Vec2{0.0, 0.0});
    change_play_mode(PlayMode::BeforeKickOff);

    const int ht = config_.server.half_time_cycles();
    if (half_time_count < config_.server.nr_normal_halfs) {
        time_ = ht * half_time_count;
    } else {
        const int extra_count = half_time_count - config_.server.nr_normal_halfs;
        time_ = ht * config_.server.nr_normal_halfs + config_.server.extra_half_time_cycles() * extra_count;
    }

    if (half_time_count == config_.server.nr_normal_halfs) {
        for (auto& p : players_) {
            if (p.enabled) p.stamina_capacity = config_.server.stamina_capacity;
        }
    }
    weather_.half_time(config_.server);
}

void MatchEngine::score(SimSide side) {
    team(side).point += 1;
}

void MatchEngine::set_player_state(SimSide side, int unum, std::uint32_t flag) {
    const int idx = (side == SimSide::Left ? 0 : 11) + (unum - 1);
    players_[static_cast<std::size_t>(idx)].state |= flag;
}

void MatchEngine::punish_foul_play(SimSide side, int unum) {
    const int idx = (side == SimSide::Left ? 0 : 11) + (unum - 1);
    auto& p = players_[static_cast<std::size_t>(idx)];
    p.foul_count += 1;
}

PlayerState* MatchEngine::card_recipient(SimSide side, int unum) {
    if (side == SimSide::Neutral || unum < 1 || unum > 11) return nullptr;
    auto& p = players_[static_cast<std::size_t>((side == SimSide::Left ? 0 : 11) + unum - 1)];
    return p.enabled ? &p : nullptr;
}

void MatchEngine::yellow_card(SimSide side, int unum) {
    auto* p = card_recipient(side, unum);
    if (!p) return;

    // Stadium::yellowCard announces both cards on a second caution.
    send_referee_audio(std::string("yellow_card_") + (side == SimSide::Left ? "l_" : "r_") + std::to_string(unum));
    if (p->has_yellow_card()) {
        red_card(side, unum);
        return;
    }
    p->state |= player_state::kYellowCard;
    ++p->card_count;
}

void MatchEngine::red_card(SimSide side, int unum) {
    auto* p = card_recipient(side, unum);
    if (!p) return;

    send_referee_audio(std::string("red_card_") + (side == SimSide::Left ? "l_" : "r_") + std::to_string(unum));
    disable_player(*p);
    p->state &= ~player_state::kYellowCard;
    p->state |= player_state::kDiscard | player_state::kRedCard;
    p->dismissed = true;
    p->card_count = 2;
}

void MatchEngine::send_referee_audio(std::string_view msg) {
    // Matches Stadium::sendRefereeAudio(): shuffle M_listeners first
    rng_.shuffle(listener_order_.begin(), listener_order_.end());

    for (int lidx : listener_order_) {
        if (lidx < static_cast<int>(protocol::kNumPlayers)) {
            const auto idx = static_cast<std::size_t>(lidx);
            if (players_[idx].enabled && players_[idx].connected) {
                protocol::ObsHear h;
                h.time = time_;
                h.sender_kind = protocol::HearSenderKind::Referee;
                h.message = std::string(msg);
                emit_obs(protocol::AgentId::from_canonical_index(idx), protocol::Phase::Audio, std::move(h));
            }
        } else {
            const std::size_t c = static_cast<std::size_t>(lidx - static_cast<int>(protocol::kNumPlayers));
            if (olcoaches_[c].assigned && olcoaches_[c].connected) {
                protocol::ObsHear h;
                h.time = time_;
                h.sender_kind = protocol::HearSenderKind::Referee;
                h.message = std::string(msg);
                const auto id = protocol::AgentId{to_proto_side(olcoaches_[c].side), 0, protocol::AgentRole::OnlineCoach};
                emit_obs(id, protocol::Phase::Audio, std::move(h));
            }
        }
    }

    if (!time_over_drained_ && (msg == "time_up" || msg == "time_up_without_a_team")) {
        // Matches patch 0004 Stadium::doOnDeterministicTimeOver():
        // all 24 agents immediately disconnect via (bye) in canonical order
        time_over_drained_ = true;
        for (auto& p : players_) {
            if (p.enabled || p.connected) {
                disable_player(p);
            }
        }
        for (auto& oc : olcoaches_) {
            oc.connected = false;
            oc.assigned = false;
        }
    }
}

void MatchEngine::send_coach_audio(const OnlineCoachState& coach, const std::string& msg, bool is_structured_clang) {
    // Matches Stadium::sendCoachStdAudio / sendCoachAudio: shuffle M_listeners first
    rng_.shuffle(listener_order_.begin(), listener_order_.end());

    const auto sender_kind = (coach.side == SimSide::Left)
        ? protocol::HearSenderKind::OnlineCoachLeft
        : protocol::HearSenderKind::OnlineCoachRight;

    for (int lidx : listener_order_) {
        if (lidx >= static_cast<int>(protocol::kNumPlayers)) continue;
        const auto idx = static_cast<std::size_t>(lidx);
        const auto& p = players_[idx];
        if (!p.enabled || !p.connected) continue;
        if (is_structured_clang) {
            if (p.side != coach.side) continue;
            protocol::ObsHear h;
            h.time = time_;
            h.sender_kind = sender_kind;
            h.message = msg;
            h.is_structured_clang = true;
            emit_obs(protocol::AgentId::from_canonical_index(idx), protocol::Phase::Audio, std::move(h));
        } else {
            audio_.queue_coach_audio(lidx, coach.side, msg);
        }
    }
}

// =========================================================================
// Player command execution
// =========================================================================

void MatchEngine::apply_dash_effect(PlayerState& p) {
    if (p.left_leg.cmd_type != LegState::CmdType::Dash &&
        p.right_leg.cmd_type != LegState::CmdType::Dash) {
        return;
    }
    ++p.dash_count;
    const double lp = p.left_leg.dash_power;
    const double rp = p.right_leg.dash_power;
    double l_stamina = (lp < 0.0) ? -lp : lp * 0.5;
    double r_stamina = (rp < 0.0) ? -rp : rp * 0.5;
    double consumed = l_stamina + r_stamina;
    if (consumed < 1.0e-5) {
        return;
    }
    consumed = std::min(consumed, p.stamina + p.player_type->extra_stamina);
    l_stamina = consumed * l_stamina / (l_stamina + r_stamina);
    r_stamina = consumed * r_stamina / (l_stamina + r_stamina);

    const Vec2 left_accel = calc_leg_dash_accel(config_.server, p, p.left_leg, l_stamina);
    const Vec2 right_accel = calc_leg_dash_accel(config_.server, p, p.right_leg, r_stamina);

    const Vec2 body_unit = Vec2::from_polar(1.0, p.angle_body_committed);
    const Vec2 vel_l = p.vel + left_accel;
    const Vec2 vel_r = p.vel + right_accel;
    const double vel_l_body = body_unit.x * vel_l.x + body_unit.y * vel_l.y;
    const double vel_r_body = body_unit.x * vel_r.x + body_unit.y * vel_r.y;

    const Vec2 new_vel = (vel_r + vel_l) / 2.0;
    p.accel += (new_vel - p.vel);

    if (p.left_leg.cmd_type == LegState::CmdType::Dash &&
        p.right_leg.cmd_type == LegState::CmdType::Dash) {
        const double omega = (vel_l_body - vel_r_body) / (p.player_type->player_size * 2.0);
        p.angle_body = normalize_angle(p.angle_body_committed + (1.0 + rng_.drand(-p.randp, p.randp)) * omega);
    }

    p.stamina = std::max(0.0, p.stamina - consumed);
}

void MatchEngine::update_player_stamina(PlayerState& p) {
    const auto& sp = config_.server;
    if (p.stamina <= sp.recover_dec_thr * sp.stamina_max) {
        if (p.recovery > sp.recover_min) p.recovery -= sp.recover_dec;
        if (p.recovery < sp.recover_min) p.recovery = sp.recover_min;
    }
    if (p.stamina <= sp.effort_dec_thr * sp.stamina_max) {
        if (p.effort > p.player_type->effort_min) p.effort -= sp.effort_dec;
        if (p.effort < p.player_type->effort_min) p.effort = p.player_type->effort_min;
    }
    if (p.stamina >= sp.effort_inc_thr * sp.stamina_max) {
        if (p.effort < p.player_type->effort_max) {
            p.effort += sp.effort_inc;
            if (p.effort > p.player_type->effort_max) p.effort = p.player_type->effort_max;
        }
    }

    double inc = std::min(p.recovery * p.player_type->stamina_inc_max, sp.stamina_max - p.stamina);
    if (sp.stamina_capacity >= 0.0) {
        if (inc > p.stamina_capacity) inc = p.stamina_capacity;
    }
    p.stamina += inc;
    if (p.stamina > sp.stamina_max) p.stamina = sp.stamina_max;
    if (sp.stamina_capacity >= 0.0) {
        p.stamina_capacity -= inc;
        if (p.stamina_capacity < 0.0) p.stamina_capacity = 0.0;
    }
}

void MatchEngine::update_player_capacity(PlayerState& p) {
    p.hear_capacity_from_teammate = std::min(p.hear_capacity_from_teammate + config_.server.hear_inc, config_.server.hear_max);
    p.hear_capacity_from_opponent = std::min(p.hear_capacity_from_opponent + config_.server.hear_inc, config_.server.hear_max);
    if (p.goalie_catch_ban > 0) --p.goalie_catch_ban;
}

void MatchEngine::reset_player_command_flags(PlayerState& p) {
    if (p.kick_cycles >= 0) --p.kick_cycles;
    if (p.dash_cycles >= 0) --p.dash_cycles;
    if (p.tackle_cycles > 0) --p.tackle_cycles;
    if (p.foul_cycles > 0) --p.foul_cycles;
    if (p.kick_cycles <= 0 && p.tackle_cycles == 0 && p.foul_cycles == 0) {
        p.command_done = false;
    }
    p.turn_neck_done = false;
    p.done_received = false;
    p.left_leg.reset();
    p.right_leg.reset();
}

void MatchEngine::reset_player_state(PlayerState& p) {
    std::uint32_t keep = player_state::kStand | player_state::kGoalie | player_state::kDiscard |
                         player_state::kYellowCard | player_state::kRedCard;
    if (p.kick_cycles > 0) keep |= (player_state::kKick | player_state::kKickFault);
    if (p.tackle_cycles > 0) keep |= (player_state::kTackle | player_state::kTackleFault);
    if (p.foul_cycles > 0) keep |= player_state::kFoulCharged;
    p.state &= keep;
}

void MatchEngine::disable_player(PlayerState& p) {
    if (p.goalie && ball_catcher_idx_ == p.canonical_index) {
        clear_ball_catcher();
    }
    p.enabled = false;
    const std::uint32_t card = p.state & (player_state::kYellowCard | player_state::kRedCard);
    p.state = player_state::kDisable | card;
    p.pos = Vec2{-static_cast<double>(p.unum * 3 * static_cast<int>(p.side)), -kPitchWidth * 0.5 - 3.0};
    p.vel = Vec2{};
    p.accel = Vec2{};
    p.connected = false;
}

void MatchEngine::substitute_player(PlayerState& p, int new_type_id) {
    auto& t = team(p.side);
    const int old_type = p.substituted ? p.player_type_id : -1;
    t.ptype_used_count[old_type] -= 1;
    t.ptype_used_count[new_type_id] += 1;
    if (time_ > 0) {
        t.subs_count += 1;
    }

    p.player_type_id = new_type_id;
    p.player_type = &player_types_[static_cast<std::size_t>(new_type_id)];
    p.max_speed = p.player_type->player_speed_max;
    p.decay = p.player_type->player_decay;
    p.size = p.player_type->player_size;
    p.kick_rand = p.player_type->kick_rand;
    p.stamina = config_.server.stamina_max;
    p.recovery = 1.0;
    p.effort = p.player_type->effort_max;
    p.stamina_capacity = config_.server.stamina_capacity;
    p.consumed_stamina = 0.0;
    p.hear_capacity_from_teammate = config_.server.hear_max;
    p.hear_capacity_from_opponent = config_.server.hear_max;
    p.state &= (player_state::kStand | player_state::kGoalie | player_state::kDiscard);
    p.card_count = 0;
    p.substituted = true;

    broadcast_substitution(p.side, p.unum, new_type_id);
}

void MatchEngine::broadcast_substitution(SimSide side, int unum, int player_type) {
    // Allies receive (change_player_type <unum> <type>); opponents receive (change_player_type <unum>)
    for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
        const auto& p = players_[i];
        if (!p.connected) continue;
        protocol::ObsChangePlayerType ev;
        ev.unum = static_cast<std::uint8_t>(unum);
        if (p.side == side) {
            ev.player_type = player_type;
        }
        emit_obs(protocol::AgentId::from_canonical_index(i), protocol::Phase::Control, ev);
    }
    for (std::size_t c = 0; c < 2; ++c) {
        const auto& oc = olcoaches_[c];
        if (!oc.assigned || !oc.connected) continue;
        protocol::ObsChangePlayerType ev;
        ev.unum = static_cast<std::uint8_t>(unum);
        if (oc.side == side) {
            ev.player_type = player_type;
        }
        const auto id = protocol::AgentId{to_proto_side(oc.side), 0, protocol::AgentRole::OnlineCoach};
        emit_obs(id, protocol::Phase::Control, ev);
    }
}

void MatchEngine::apply_player_command(PlayerState& p, const protocol::CmdEvent& cmd) {
    // A tackle can dismiss its sender partway through the batch.
    if (!p.enabled || !p.connected) return;
    const auto id = protocol::AgentId::from_canonical_index(static_cast<std::size_t>(p.canonical_index));
    const auto& sp = config_.server;

    std::visit(
        [&](const auto& c) {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, protocol::CmdDash>) {
                if (!p.command_done) {
                    const double dir = c.dir.value_or(0.0);
                    p.left_leg.cmd_type = LegState::CmdType::Dash;
                    p.left_leg.dash_power = normalize_dash_power(sp, c.power);
                    p.left_leg.dash_dir = normalize_dash_angle(sp, dir);
                    p.right_leg.cmd_type = LegState::CmdType::Dash;
                    p.right_leg.dash_power = p.left_leg.dash_power;
                    p.right_leg.dash_dir = p.left_leg.dash_dir;
                    p.dash_cycles = 1;
                    p.command_done = true;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdTurn>) {
                if (!p.command_done) {
                    p.left_leg.cmd_type = LegState::CmdType::Turn;
                    p.right_leg.cmd_type = LegState::CmdType::Turn;
                    p.angle_body = normalize_angle(
                        p.angle_body_committed +
                        (1.0 + rng_.drand(-p.randp, p.randp)) *
                            normalize_moment_rad(sp, c.moment) /
                            (1.0 + p.player_type->inertia_moment * p.vel.r())
                    );
                    ++p.turn_count;
                    p.command_done = true;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdTurnNeck>) {
                if (!p.turn_neck_done) {
                    p.angle_neck = normalize_neck_angle_rad(
                        sp, p.angle_neck_committed + normalize_neck_moment_rad(sp, c.moment)
                    );
                    ++p.turn_neck_count;
                    p.turn_neck_done = true;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdChangeFocus>) {
                p.focus_dist = std::clamp(p.focus_dist + c.moment_dist, 0.0, 40.0);
                p.focus_dir = std::clamp(
                    normalize_angle(p.focus_dir + deg2rad(c.moment_dir)),
                    -p.visible_angle * 0.5,
                    +p.visible_angle * 0.5
                );
                ++p.change_focus_count;
            } else if constexpr (std::is_same_v<T, protocol::CmdKick>) {
                if (p.command_done) return;
                p.command_done = true;
                p.kick_cycles = 1;
                const double power = normalize_kick_power(sp, c.power);
                const double dir = normalize_moment_rad(sp, c.dir);
                p.state |= player_state::kKick;

                if (playmode_ == PlayMode::BeforeKickOff || is_stoppage_playmode(playmode_) ||
                    playmode_ == PlayMode::TimeOver) {
                    p.state |= player_state::kKickFault;
                    return;
                }

                const bool kickable =
                    p.pos.distance2(ball_.pos) <= std::pow(p.kickable_area(sp.ball_size), 2);
                if (!kickable) {
                    p.state |= player_state::kKickFault;
                    referees_.on_failed_kick_taken(*this, p.canonical_index);
                    return;
                }

                const double dir_diff = std::fabs(p.angle_from_body(ball_.pos));
                const Vec2 rpos = ball_.pos - p.pos;
                const double dist_ball = rpos.r() - p.player_type->player_size - sp.ball_size;
                const double eff_power = power * p.player_type->kick_power_rate *
                    (1.0 - 0.25 * dir_diff / kPi - 0.25 * dist_ball / p.player_type->kickable_margin);
                Vec2 accel = Vec2::from_polar(eff_power, dir + p.angle_body_committed);

                const double pos_rate = 0.5 + 0.25 * (dir_diff / kPi + dist_ball / p.player_type->kickable_margin);
                const double speed_rate = 0.5 + 0.5 * (ball_.vel.r() / (sp.ball_speed_max * sp.ball_decay));
                const double max_rand = p.kick_rand * (power / sp.maxpower) * (pos_rate + speed_rate);
                // rcssserver PVector::fromPolar(drand(0, max_rand), drand(-pi, pi)): right-to-left on GCC x86-64
                const double nth = rng_.drand(-kPi, kPi);
                const double nr = rng_.drand(0.0, max_rand);
                accel += Vec2::from_polar(nr, nth);

                // Stadium::kickTaken
                clear_ball_catcher();
                ball_.accel += accel;
                referees_.on_kick_taken(*this, p.canonical_index, accel.r());
                ++p.kick_count;
            } else if constexpr (std::is_same_v<T, protocol::CmdTackle>) {
                if (p.command_done) return;
                p.command_done = true;
                p.tackle_cycles = sp.tackle_cycles;
                ++p.tackle_count;

                bool foul = c.foul.value_or(false);
                Vec2 p2b = ball_.pos - p.pos;
                p2b.rotate(-p.angle_body_committed);

                double tackle_dist = (p2b.x > 0.0) ? sp.tackle_dist : sp.tackle_back_dist;
                if (std::fabs(tackle_dist) <= 1.0e-5) {
                    p.state |= player_state::kTackleFault;
                    return;
                }

                double exponent = sp.tackle_exponent;
                if (foul) {
                    foul = false;
                    for (const auto& opp : players_) {
                        if (!opp.enabled || opp.side == p.side) continue;
                        if (opp.pos.distance2(ball_.pos) <= std::pow(opp.kickable_area(sp.ball_size), 2)) {
                            foul = true;
                            exponent = sp.foul_exponent;
                            break;
                        }
                    }
                }

                const double prob = std::pow(std::fabs(p2b.x) / tackle_dist, exponent) +
                                    std::pow(std::fabs(p2b.y) / sp.tackle_width, exponent);
                if (prob < 1.0) {
                    std::bernoulli_distribution dst(1.0 - prob);
                    if (dst(rng_.engine())) {
                        p.state |= player_state::kTackle;
                        if (playmode_ == PlayMode::BeforeKickOff || is_stoppage_playmode(playmode_) ||
                            playmode_ == PlayMode::TimeOver) {
                            return;
                        }
                        if (foul) p.tackle_cycles = 0;

                        const double angle = normalize_moment_rad(sp, c.power_or_dir);
                        double eff_power =
                            (sp.max_back_tackle_power +
                             (sp.max_tackle_power - sp.max_back_tackle_power) * (1.0 - std::fabs(angle) / kPi)) *
                            sp.tackle_power_rate;
                        eff_power *= (1.0 - 0.5 * (std::fabs(p2b.th()) / kPi));
                        Vec2 accel = Vec2::from_polar(eff_power, angle + p.angle_body_committed);

                        const double pos_rate = 0.5 + 0.5 * (1.0 - prob);
                        const double speed_rate = 0.5 + 0.5 * (ball_.vel.r() / (sp.ball_speed_max * sp.ball_decay));
                        const double max_rand = p.kick_rand * sp.tackle_rand_factor * (pos_rate + speed_rate);
                        // rcssserver PVector::fromPolar(drand(0, max_rand), drand(-pi, pi)): right-to-left on GCC x86-64
                        const double nth = rng_.drand(-kPi, kPi);
                        const double nr = rng_.drand(0.0, max_rand);
                        accel += Vec2::from_polar(nr, nth);

                        clear_ball_catcher();
                        ball_.accel += accel;
                        referees_.on_tackle_taken(*this, p.canonical_index, accel.r(), foul);
                    } else {
                        referees_.on_failed_tackle_taken(*this, p.canonical_index, foul);
                        p.state |= (player_state::kTackle | player_state::kTackleFault);
                    }
                } else {
                    referees_.on_failed_tackle_taken(*this, p.canonical_index, foul);
                    p.state |= player_state::kTackleFault;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdCatch>) {
                if (p.command_done) return;
                const double dir = normalize_catch_angle_deg(sp, c.dir);
                p.command_done = true;
                p.state |= player_state::kCatch;

                if (!p.goalie || p.goalie_catch_ban > 0 ||
                    (playmode_ != PlayMode::PlayOn && !RefereeSuite::is_penalty_shootout(playmode_))) {
                    p.state |= player_state::kCatchFault;
                    return;
                }

                p.goalie_catch_ban = sp.catch_ban_cycle;
                const double delta = sp.catchable_area_l * (p.player_type->catchable_area_l_stretch - 1.0);
                const double l_max = sp.catchable_area_l + delta;
                const double l_min = sp.catchable_area_l - delta;

                const RectArea max_catch = RectArea::from_center_size(Vec2{l_max * 0.5, 0.0}, Vec2{l_max, sp.catchable_area_w});
                const RectArea min_catch = RectArea::from_center_size(Vec2{l_min * 0.5, 0.0}, Vec2{l_min, sp.catchable_area_w});
                const double catch_angle = p.angle_body_committed + normalize_moment_rad(sp, dir);

                Vec2 rotated = ball_.pos - p.pos;
                rotated.rotate(-catch_angle);
                if (!max_catch.in_area(rotated)) {
                    p.state |= player_state::kCatchFault;
                    return;
                }

                bool success = false;
                if (min_catch.in_area(rotated)) {
                    std::bernoulli_distribution dst(sp.catch_probability);
                    success = dst(rng_.engine());
                } else {
                    double prob = sp.catch_probability -
                        sp.catch_probability * ((rotated.x - l_min) / (l_max - l_min));
                    prob = std::clamp(prob, 0.0, 1.0);
                    std::bernoulli_distribution dst(prob);
                    success = dst(rng_.engine());
                }

                if (success) {
                    Vec2 new_pos = ball_.pos - p.pos;
                    double mag = new_pos.r();
                    mag -= sp.ball_size + p.player_type->player_size;
                    new_pos.normalize(mag);
                    p.pos += new_pos;
                    p.angle_body = new_pos.th();
                    p.vel = Vec2{};

                    p.goalie_moves_since_catch = 0;
                    ball_.vel = Vec2{};
                    ball_.accel = Vec2{};
                    // Matches Stadium::ballCaught()
                    if (!RefereeSuite::is_penalty_shootout(playmode_)) {
                        send_referee_audio(p.side == SimSide::Left ? "goalie_catch_ball_l" : "goalie_catch_ball_r");
                    }
                    collisions();
                    referees_.on_ball_touched(*this, p.canonical_index);
                    referees_.on_ball_caught(*this, p.canonical_index);
                    if (playmode_ == PlayMode::FreeKickLeft || playmode_ == PlayMode::FreeKickRight) {
                        ball_catcher_idx_ = p.canonical_index;
                    }
                    ++p.catch_count;
                } else {
                    p.state |= player_state::kCatchFault;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdMove>) {
                if (p.command_done) return;
                if (playmode_ == PlayMode::BeforeKickOff ||
                    playmode_ == PlayMode::AfterGoalRight ||
                    playmode_ == PlayMode::AfterGoalLeft) {
                    if (playmode_ == PlayMode::BeforeKickOff && sp.forbid_kick_off_offside && c.x >= -p.size) {
                        emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"moving_to_opponent_field"});
                    }
                    p.pos.x = c.x * static_cast<int>(p.side);
                    p.pos.y = c.y * static_cast<int>(p.side);
                    collisions();
                } else if ((playmode_ == PlayMode::FreeKickLeft || playmode_ == PlayMode::FreeKickRight) &&
                           ball_catcher_idx_ == p.canonical_index) {
                    if (sp.goalie_max_moves < 0 || p.goalie_moves_since_catch < sp.goalie_max_moves) {
                        p.pos.x = c.x * static_cast<int>(p.side);
                        p.pos.y = c.y * static_cast<int>(p.side);
                        ++p.goalie_moves_since_catch;
                    } else {
                        emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"too_many_moves"});
                    }
                } else {
                    return;
                }
                p.left_leg.cmd_type = LegState::CmdType::Move;
                p.right_leg.cmd_type = LegState::CmdType::Move;
                p.command_done = true;
                ++p.move_count;
            } else if constexpr (std::is_same_v<T, protocol::CmdChangeView>) {
                const double base_ang = deg2rad(sp.visible_angle);
                p.view_width = c.width;
                if (c.quality) {
                    p.high_quality = (*c.quality == protocol::ViewQuality::High);
                }
                if (p.synch_see) {
                    p.high_quality = true;
                    if (c.width == protocol::ViewWidth::Narrow) {
                        p.visible_angle = base_ang * (2.0 / 3.0);
                        p.visual_send_interval = 1;
                    } else if (c.width == protocol::ViewWidth::Normal) {
                        p.visible_angle = base_ang * (4.0 / 3.0);
                        p.visual_send_interval = 2;
                    } else {
                        p.visible_angle = base_ang * (6.0 / 3.0);
                        p.visual_send_interval = 3;
                    }
                } else {
                    const int q_mul = p.high_quality ? 2 : 1;
                    if (c.width == protocol::ViewWidth::Narrow) {
                        p.visible_angle = base_ang * 0.5;
                        p.visual_send_interval = 1 * q_mul;
                    } else if (c.width == protocol::ViewWidth::Normal) {
                        p.visible_angle = base_ang;
                        p.visual_send_interval = 2 * q_mul;
                    } else {
                        p.visible_angle = base_ang * 2.0;
                        p.visual_send_interval = 4 * q_mul;
                    }
                }
                // Clamp focus_dir to new visible angle
                p.focus_dir = std::clamp(p.focus_dir, -p.visible_angle * 0.5, +p.visible_angle * 0.5);
                ++p.change_view_count;
            } else if constexpr (std::is_same_v<T, protocol::CmdSay>) {
                if (static_cast<int>(c.message.size()) > sp.say_msg_size) {
                    return;
                }
                const std::string& msg = c.message;
                // Matches Stadium::sendPlayerAudio(): shuffle M_listeners
                rng_.shuffle(listener_order_.begin(), listener_order_.end());

                // Queue for players (self + non-self) via AudioRouter, send immediately to online coaches
                audio_.queue_player_audio(*this, p.canonical_index, msg);

                for (int lidx : listener_order_) {
                    if (lidx < static_cast<int>(protocol::kNumPlayers)) continue;
                    const std::size_t ci = static_cast<std::size_t>(lidx - static_cast<int>(protocol::kNumPlayers));
                    const auto& oc = olcoaches_[ci];
                    if (oc.assigned && oc.connected) {
                        protocol::ObsHear ch;
                        ch.time = time_;
                        ch.sender_kind = protocol::HearSenderKind::CoachPlayerAudio;
                        std::string sname = "(p \"" + team(p.side).name + "\" " + std::to_string(p.unum);
                        if (p.goalie) sname += " goalie";
                        sname += ")";
                        ch.sender_name = std::move(sname);
                        ch.message = msg;
                        const auto cid = protocol::AgentId{to_proto_side(oc.side), 0, protocol::AgentRole::OnlineCoach};
                        emit_obs(cid, protocol::Phase::Audio, std::move(ch));
                    }
                }
                ++p.say_count;
            } else if constexpr (std::is_same_v<T, protocol::CmdPointto>) {
                if (c.mode == 0) {
                    p.arm.stop_pointing();
                } else if (c.target) {
                    p.arm.point_to(
                        p.pos,
                        p.angle_body_committed + p.angle_neck_committed,
                        Vec2::from_polar(c.target->dist, deg2rad(c.target->dir))
                    );
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdAttentionto>) {
                if (c.mode == protocol::AttentionMode::Off) {
                    p.focus_target_idx = -1;
                    ++p.attentionto_count;
                } else if (c.unum && *c.unum >= 1 && *c.unum <= 11) {
                    const SimSide target_side = (c.mode == protocol::AttentionMode::Our)
                        ? p.side
                        : (p.side == SimSide::Left ? SimSide::Right : SimSide::Left);
                    const int target_idx = (target_side == SimSide::Left ? 0 : 11) + (*c.unum - 1);
                    if (target_idx != p.canonical_index) {
                        p.focus_target_idx = target_idx;
                        ++p.attentionto_count;
                    }
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdSynchSee>) {
                const double base_ang = deg2rad(sp.visible_angle);
                p.synch_see = true;
                p.high_quality = true;
                if (p.view_width == protocol::ViewWidth::Narrow) {
                    p.visible_angle = base_ang * (2.0 / 3.0);
                    p.visual_send_interval = 1;
                } else if (p.view_width == protocol::ViewWidth::Normal) {
                    p.visible_angle = base_ang * (4.0 / 3.0);
                    p.visual_send_interval = 2;
                } else {
                    p.visible_angle = base_ang * (6.0 / 3.0);
                    p.visual_send_interval = 3;
                }
                emit_obs(id, protocol::Phase::ParamSetup, protocol::ObsOk{"synch_see", {}});
            } else if constexpr (std::is_same_v<T, protocol::CmdClang>) {
                p.clang_min_ver = c.min_ver;
                p.clang_max_ver = c.max_ver;
                emit_obs(id, protocol::Phase::ParamSetup, protocol::ObsOk{
                    "clang",
                    {"(ver " + std::to_string(c.min_ver) + " " + std::to_string(c.max_ver) + ")"}
                });
                // Notify online coaches if already connected
                for (std::size_t ci = 0; ci < 2; ++ci) {
                    const auto& oc = olcoaches_[ci];
                    if (oc.assigned && oc.connected) {
                        std::string pname = "(p \"" + team(p.side).name + "\" " + std::to_string(p.unum);
                        if (p.goalie) pname += " goalie";
                        pname += ")";
                        const auto cid = protocol::AgentId{to_proto_side(oc.side), 0, protocol::AgentRole::OnlineCoach};
                        emit_obs(cid, protocol::Phase::Control, protocol::ObsClangVer{pname, c.min_ver, c.max_ver});
                    }
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdEar>) {
                const bool on = (c.mode == 1);
                const bool do_complete = !c.kind || (*c.kind == 0);
                const bool do_partial = !c.kind || (*c.kind == 1);
                const bool target_left = !c.team ||
                    ((*c.team == 0) ? (p.side == SimSide::Left) : (p.side == SimSide::Right));
                const bool target_right = !c.team ||
                    ((*c.team == 0) ? (p.side == SimSide::Right) : (p.side == SimSide::Left));
                if (target_left) {
                    if (do_complete) p.ear_left_complete = on;
                    if (do_partial) p.ear_left_partial = on;
                }
                if (target_right) {
                    if (do_complete) p.ear_right_complete = on;
                    if (do_partial) p.ear_right_partial = on;
                }
            } else if constexpr (std::is_same_v<T, protocol::CmdDone>) {
                p.done_received = true;
            } else if constexpr (std::is_same_v<T, protocol::CmdBye>) {
                disable_player(p);
            }
        },
        cmd.payload
    );
}

// =========================================================================
// Online Coach command execution
// =========================================================================

void MatchEngine::apply_coach_command(OnlineCoachState& c, const protocol::CmdEvent& cmd) {
    const auto id = protocol::AgentId{to_proto_side(c.side), 0, protocol::AgentRole::OnlineCoach};
    const protocol::Phase ok_phase = (cmd.phase == protocol::Phase::ParamSetup)
        ? protocol::Phase::ParamSetup
        : protocol::Phase::Control;

    std::visit(
        [&](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, protocol::CmdEye>) {
                c.eye_on = (payload.mode == 1);
                emit_obs(id, ok_phase, protocol::ObsOk{"eye", {c.eye_on ? "on" : "off"}});
            } else if constexpr (std::is_same_v<T, protocol::CmdEar>) {
                c.ear_on = (payload.mode == 1);
                emit_obs(id, ok_phase, protocol::ObsOk{"ear", {c.ear_on ? "on" : "off"}});
            } else if constexpr (std::is_same_v<T, protocol::CmdTeamNames>) {
                std::vector<std::string> args;
                if (!teams_[0].name.empty()) {
                    args.push_back("(team l " + teams_[0].name + ")");
                }
                if (!teams_[1].name.empty()) {
                    args.push_back("(team r " + teams_[1].name + ")");
                }
                emit_obs(id, ok_phase, protocol::ObsOk{"team_names", std::move(args)});
            } else if constexpr (std::is_same_v<T, protocol::CmdChangePlayerType>) {
                handle_coach_change_player_type(c, payload);
            } else if constexpr (std::is_same_v<T, protocol::CmdCoachSay>) {
                handle_coach_say(c, payload);
            } else if constexpr (std::is_same_v<T, protocol::CmdDone>) {
                c.done_received = true;
            } else if constexpr (std::is_same_v<T, protocol::CmdBye>) {
                c.connected = false;
                c.assigned = false;
            }
        },
        cmd.payload
    );
}

void MatchEngine::handle_coach_change_player_type(OnlineCoachState& c, const protocol::CmdChangePlayerType& cmd) {
    const auto id = protocol::AgentId{to_proto_side(c.side), 0, protocol::AgentRole::OnlineCoach};
    if (playmode_ == PlayMode::PlayOn) {
        emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"cannot_sub_while_playon"});
        return;
    }
    if (cmd.is_goalie_swap) {
        emit_obs(id, protocol::Phase::Control, protocol::ObsOk{"change_player_type", {std::to_string(cmd.unum), "goalie"}});
        return;
    }

    const int type = cmd.player_type.value_or(0);
    auto& t = team(c.side);
    if (t.subs_count >= config_.player.subs_max) {
        emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"no_subs_left"});
        return;
    }

    const int idx = (c.side == SimSide::Left ? 0 : 11) + (cmd.unum - 1);
    auto& p = players_[static_cast<std::size_t>(idx)];
    substitute_player(p, type);
    emit_obs(id, protocol::Phase::Control, protocol::ObsOk{
        "change_player_type",
        {std::to_string(cmd.unum), std::to_string(type)}
    });
}

void MatchEngine::handle_coach_say(OnlineCoachState& c, const protocol::CmdCoachSay& cmd) {
    const auto id = protocol::AgentId{to_proto_side(c.side), 0, protocol::AgentRole::OnlineCoach};
    const auto& msg = cmd.canonical_message;
    const bool is_freeform = msg.rfind("(freeform ", 0) == 0;

    if (is_freeform) {
        bool can_send = (playmode_ != PlayMode::PlayOn);
        if (!can_send) {
            int period = time_ - last_playon_start_;
            if (period > config_.server.freeform_wait_period) {
                period %= config_.server.freeform_wait_period;
                can_send = (period < config_.server.freeform_send_period);
            }
        }
        if (!can_send) {
            emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"cannot_say_freeform_while_playon"});
            return;
        }
        if (c.freeform_messages_allowed >= 0 && c.freeform_messages_said >= c.freeform_messages_allowed) {
            emit_obs(id, protocol::Phase::Control, protocol::ObsWarning{"said_too_many_freeform_messages"});
            return;
        }
        ++c.freeform_messages_said;
    }

    c.message_queue.push_back(OnlineCoachState::QueuedCoachMsg{time_, msg, true});
    emit_obs(id, protocol::Phase::Control, protocol::ObsOk{"say", {}});
}

void MatchEngine::check_coach_message_queue(OnlineCoachState& c) {
    if (c.message_queue.empty()) return;
    if (config_.server.clang_mess_per_cycle <= 0) return;

    while (!c.message_queue.empty()) {
        const auto& front = c.message_queue.front();
        if (playmode_ != PlayMode::PlayOn || time_ - front.send_time >= config_.server.clang_mess_delay) {
            send_coach_audio(c, front.canonical_msg, front.is_clang);
            c.message_queue.pop_front();
        } else {
            break;
        }
    }
}

void MatchEngine::update_coach_messages_left(OnlineCoachState& c) {
    if (c.last_window_reset_time >= 0 && time_ - c.last_window_reset_time < config_.server.clang_win_size) {
        return;
    }
    c.define_messages_left = config_.server.clang_define_win;
    c.meta_messages_left = config_.server.clang_meta_win;
    c.advice_messages_left = config_.server.clang_advice_win;
    c.info_messages_left = config_.server.clang_info_win;
    c.del_messages_left = config_.server.clang_del_win;
    c.rule_messages_left = config_.server.clang_rule_win;
    c.last_window_reset_time = time_;
}

} // namespace lisan_al_gaib::sim
