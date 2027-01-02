#pragma once

#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/commit_diag.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"
#include "lisan_al_gaib/protocol/types.hpp"
#include "lisan_al_gaib/sim/config.hpp"
#include "lisan_al_gaib/sim/entities.hpp"
#include "lisan_al_gaib/sim/hetero_player.hpp"
#include "lisan_al_gaib/sim/referee.hpp"
#include "lisan_al_gaib/sim/rng.hpp"
#include "lisan_al_gaib/sim/sensors.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lisan_al_gaib::sim {

struct SimCallbacks {
    // Delivered for every observation emitted to an agent (0..23)
    std::function<void(protocol::AgentId, const protocol::ObsEvent&)> on_obs;
    // Delivered after every Profile E1 decision round commit
    std::function<void(const protocol::CommitDiagRecord&)> on_commit_diag;
    // Delivered for optional ULG6 game log output
    std::function<void(const MatchEngine&)> on_game_log_open;
    std::function<void(const MatchEngine&)> on_game_log_step;
    std::function<void(const MatchEngine&, int time, int board, const std::string& msg)> on_game_log_msg;
    std::function<void(const MatchEngine&)> on_game_log_close;
};

class MatchEngine {
public:
    MatchEngine() = default;

    void reset(const MatchConfig& config, SimCallbacks callbacks = {});
    void detach_callbacks() noexcept { callbacks_ = {}; }

    // Phase 1: Registration in canonical order (L01..L11, R01..R11, LC, RC)
    protocol::AgentId register_player(const protocol::CmdInit& init);
    protocol::AgentId register_online_coach(const protocol::CmdInit& init);

    // Pre-tick setup commands (synch_see, clang, ear, eye, team_names, etc.)
    void apply_setup_command(protocol::AgentId agent, const protocol::CmdEvent& cmd);

    // Finalizes 24-agent roster & enters SyncTimer loop
    void finalize_roster_and_start();

    // Advances SyncTimer until the next (think) decision round is ready, or returns false when match ends
    [[nodiscard]] bool advance_to_next_decision_round();

    // Commits active agents' commands for the current decision round using Profile E1 single canonical shuffle
    void commit_decision_round(
        const std::array<std::vector<protocol::CmdEvent>, protocol::kNumAgents>& round_cmds,
        const std::array<std::uint32_t, protocol::kNumAgents>& round_dgram_counts
    );

    // Cleanly drains post-time_over (bye) commands and finalizes match & game log
    void finalize_match();

    // Read-only state accessors (used by RefereeSuite, sensors, and Ulg6Writer)
    [[nodiscard]] const MatchConfig& config() const noexcept { return config_; }
    [[nodiscard]] const ServerParams& server_params() const noexcept { return config_.server; }
    [[nodiscard]] const PlayerParams& player_params() const noexcept { return config_.player; }
    [[nodiscard]] const std::vector<HeteroPlayer>& player_types() const noexcept { return player_types_; }
    [[nodiscard]] const Field& field() const noexcept { return field_; }
    [[nodiscard]] const Weather& weather() const noexcept { return weather_; }
    [[nodiscard]] const BallState& ball() const noexcept { return ball_; }
    [[nodiscard]] BallState& ball() noexcept { return ball_; }
    [[nodiscard]] const std::array<PlayerState, protocol::kNumPlayers>& players() const noexcept { return players_; }
    [[nodiscard]] std::array<PlayerState, protocol::kNumPlayers>& players() noexcept { return players_; }
    [[nodiscard]] const std::array<OnlineCoachState, protocol::kNumOnlineCoaches>& online_coaches() const noexcept { return olcoaches_; }
    [[nodiscard]] std::array<OnlineCoachState, protocol::kNumOnlineCoaches>& online_coaches() noexcept { return olcoaches_; }
    [[nodiscard]] const TeamState& team(SimSide side) const noexcept { return teams_[side == SimSide::Left ? 0 : 1]; }
    [[nodiscard]] TeamState& team(SimSide side) noexcept { return teams_[side == SimSide::Left ? 0 : 1]; }
    [[nodiscard]] const TeamState& team_left() const noexcept { return teams_[0]; }
    [[nodiscard]] const TeamState& team_right() const noexcept { return teams_[1]; }
    [[nodiscard]] const std::vector<int>& remote_player_order() const noexcept { return remote_player_order_; }

    [[nodiscard]] PlayMode playmode() const noexcept { return playmode_; }
    [[nodiscard]] int time() const noexcept { return time_; }
    [[nodiscard]] int stoppage_time() const noexcept { return stoppage_time_; }
    [[nodiscard]] SimSide kick_off_side() const noexcept { return kick_off_side_; }
    [[nodiscard]] int last_playon_start() const noexcept { return last_playon_start_; }
    [[nodiscard]] int ball_catcher_idx() const noexcept { return ball_catcher_idx_; }
    [[nodiscard]] bool alive() const noexcept { return alive_; }
    [[nodiscard]] std::uint64_t round_ordinal() const noexcept { return round_ordinal_; }

    [[nodiscard]] MatchRng& rng() noexcept { return rng_; }
    [[nodiscard]] const MatchRng& rng() const noexcept { return rng_; }

    // Internal simulation mutation hooks invoked by RefereeSuite & AudioRouter
    void emit_obs(protocol::AgentId agent, protocol::Phase phase, protocol::ObsPayload payload);
    void change_play_mode(PlayMode pm);
    void place_ball(SimSide kick_off_side, const Vec2& pos);
    void place_ball(PlayMode pm, SimSide kick_off_side, const Vec2& pos);
    void move_ball(const Vec2& pos, const Vec2& vel);
    void clear_ball_catcher() noexcept { ball_catcher_idx_ = -1; }
    void place_players_in_field();
    void collisions();
    void kick_off();
    void call_half_time(SimSide kick_off_side, int half_time_count);
    void score(SimSide side);
    void set_player_state(SimSide side, int unum, std::uint32_t flag);
    void punish_foul_play(SimSide side, int unum);
    void yellow_card(SimSide side, int unum);
    void red_card(SimSide side, int unum);
    void send_referee_audio(std::string_view msg);
    void send_coach_audio(const OnlineCoachState& coach, const std::string& msg, bool is_structured_clang);

private:
    // SyncTimer state
    double lcmt_ = 0.0;
    int c_simt_ = 1;
    int c_sent_ = 1;
    int c_sbt_ = 1;
    int c_svt_ = 1;
    int c_synch_ = 1;
    int c_synch_see_ = 1;
    int q_simt_ = 1;
    int q_sent_ = 1;
    int q_sbt_ = 1;
    int q_svt_ = 1;
    bool sent_synch_see_ = false;
    bool waiting_for_commit_ = false;
    bool time_over_drained_ = false;

    // Match state
    MatchConfig config_;
    SimCallbacks callbacks_;
    MatchRng rng_;
    std::vector<HeteroPlayer> player_types_;
    Field field_;
    Weather weather_;
    BallState ball_;
    std::array<TeamState, 2> teams_;
    std::array<PlayerState, protocol::kNumPlayers> players_;
    std::array<OnlineCoachState, protocol::kNumOnlineCoaches> olcoaches_;
    RefereeSuite referees_;
    AudioRouter audio_;

    // Shuffled containers matching rcssserver Stadium
    // movable_order_: 0 = ball, 1..22 = players_[0..21]
    std::vector<int> movable_order_;
    // remote_player_order_: 0..21 indices into players_
    std::vector<int> remote_player_order_;
    // listener_order_: 0..21 = players_[0..21], 22 = LC, 23 = RC
    std::vector<int> listener_order_;
    // shuffle_players_: 0..21 = players_[0..21] (for applyDelayedLongKicks)
    std::vector<int> shuffle_players_;
    int long_kick_last_time_ = 0;
    int long_kick_last_stoppage_ = 0;

    PlayMode playmode_ = PlayMode::BeforeKickOff;
    int time_ = 0;
    int stoppage_time_ = 0;
    SimSide kick_off_side_ = SimSide::Left;
    int last_playon_start_ = 0;
    int ball_catcher_idx_ = -1;
    int kick_off_wait_ = 100;
    int connect_wait_ = 300;
    int game_over_wait_ = 100;
    bool alive_ = true;
    std::uint64_t round_ordinal_ = 0;

    // Trace v1 per-agent stream indexing & (cycle, stopped, phase) message ordinal tracking
    struct AgentTraceCursor {
        std::uint64_t stream_index = 0;
        std::int32_t cycle = protocol::kPreInitCycle;
        std::uint32_t stopped_count = 0;
        bool has_primary = false;
        std::int32_t last_primary_cycle = protocol::kPreInitCycle;
        std::uint64_t primary_count = 0;
        std::int32_t ord_cycle = protocol::kPreInitCycle;
        std::uint32_t ord_stopped = 0;
        std::array<std::uint16_t, 16> phase_ordinals{};
    };
    std::array<AgentTraceCursor, protocol::kNumAgents> obs_cursors_;

    // Core simulation steps
    void do_new_simulator_step();
    void check_auto_mode();
    void step();
    void turn_movable_objects();
    void inc_movable_objects();
    void inc_object(MovableObject& obj, bool is_ball, PlayerState* player_or_null);
    void calc_ball_collision_pos(PlayerState& p);
    void calc_collision_pos(MovableObject& a, MovableObject& b);
    void recovery_players();
    void assign_player_types();

    // Sensor dispatch hooks (SyncTimer order)
    void do_send_sense_body();
    void do_send_visuals();
    void do_send_synch_visuals();
    void do_send_coach_messages();

    // Command execution
    void apply_player_command(PlayerState& p, const protocol::CmdEvent& cmd);
    void apply_coach_command(OnlineCoachState& c, const protocol::CmdEvent& cmd);
    void apply_dash_effect(PlayerState& p);
    void update_player_stamina(PlayerState& p);
    void update_player_capacity(PlayerState& p);
    void reset_player_command_flags(PlayerState& p);
    void reset_player_state(PlayerState& p);
    PlayerState* card_recipient(SimSide side, int unum);
    void disable_player(PlayerState& p);
    void substitute_player(PlayerState& p, int new_type_id);
    void broadcast_substitution(SimSide side, int unum, int player_type);
    void handle_coach_change_player_type(OnlineCoachState& c, const protocol::CmdChangePlayerType& cmd);
    void handle_coach_say(OnlineCoachState& c, const protocol::CmdCoachSay& cmd);
    void check_coach_message_queue(OnlineCoachState& c);
    void update_coach_messages_left(OnlineCoachState& c);
};

} // namespace lisan_al_gaib::sim
