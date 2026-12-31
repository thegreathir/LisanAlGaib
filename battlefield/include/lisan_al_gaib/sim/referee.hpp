#pragma once

#include "lisan_al_gaib/sim/entities.hpp"

#include <vector>

namespace lisan_al_gaib::sim {

class MatchEngine;

class RefereeSuite {
public:
    void reset();

    void on_kick_taken(MatchEngine& engine, int kicker_idx, double accel_r);
    void on_failed_kick_taken(MatchEngine& engine, int kicker_idx);
    void on_tackle_taken(MatchEngine& engine, int tackler_idx, double accel_r, bool foul);
    void on_failed_tackle_taken(MatchEngine& engine, int tackler_idx, bool foul);
    void on_ball_caught(MatchEngine& engine, int catcher_idx);
    void on_ball_punched(MatchEngine& engine, int catcher_idx);
    void on_ball_touched(MatchEngine& engine, int player_idx);
    void on_play_mode_change(MatchEngine& engine, PlayMode pm);
    void analyse(MatchEngine& engine);

    // Static geometry helpers
    [[nodiscard]] static Vec2 truncate_to_pitch(Vec2 pos);
    [[nodiscard]] static Vec2 move_out_of_penalty(SimSide side, Vec2 pos);
    [[nodiscard]] static Vec2 move_out_of_goal_area(SimSide side, Vec2 pos);
    [[nodiscard]] static bool in_penalty_area(SimSide side, const Vec2& pos, double ball_size);
    [[nodiscard]] static bool is_penalty_shootout(PlayMode pm) noexcept;

private:
    static constexpr int kClearPlayerTime = 5;
    static constexpr int kAfterOffsideWait = 30;
    static constexpr int kAfterFreeKickFaultWait = 30;
    static constexpr int kAfterGoalWait = 50;
    static constexpr int kAfterBackpassWait = 30;
    static constexpr int kAfterCatchFaultWait = 30;
    static constexpr int kAfterFoulWait = 30;

    // Shared referee helpers
    void award_free_kick(MatchEngine& engine, SimSide side, Vec2 pos);
    void award_goal_kick(MatchEngine& engine, SimSide side, Vec2 pos);
    void award_drop_ball(MatchEngine& engine, Vec2 pos);
    void award_kick_in(MatchEngine& engine, SimSide side, Vec2 pos);
    void award_corner_kick(MatchEngine& engine, SimSide side, Vec2 pos);
    void place_players_in_their_field(MatchEngine& engine);
    void clear_players_from_ball(MatchEngine& engine, SimSide side);
    void check_foul(
        MatchEngine& engine,
        int tackler_idx,
        bool foul,
        bool& detect_charge,
        bool& detect_yellow,
        bool& detect_red
    );
    [[nodiscard]] bool cross_goal_line(const MatchEngine& engine, SimSide side, const Vec2& prev_ball_pos) const;

    // 1. TimeRef (instance-owned half_time_count_)
    int half_time_count_ = 0;
    void analyse_time(MatchEngine& engine);

    // 2. BallStuckRef
    Vec2 stuck_last_ball_pos_;
    int stuck_counter_ = 0;
    void analyse_ball_stuck(MatchEngine& engine);

    // 3. OffsideRef
    struct OffsideCandidate {
        int player_idx = -1;
        Vec2 pos;
    };
    int offside_last_kick_time_ = -1;
    int offside_last_kick_stoppage_ = 0;
    double offside_last_kick_accel_r_ = 0.0;
    SimSide offside_last_kicker_side_ = SimSide::Neutral;
    std::vector<OffsideCandidate> offside_candidates_;
    Vec2 offside_pos_;
    int after_offside_time_ = 0;
    void set_offside_mark(MatchEngine& engine, int kicker_idx, double accel_r);
    void check_intentional_offside(MatchEngine& engine, int kicker_idx);
    void call_offside(MatchEngine& engine);
    void check_player_after_offside(MatchEngine& engine);
    void analyse_offside(MatchEngine& engine);

    // 4. FreeKickRef
    int fk_timer_ = -1;
    bool fk_kick_taken_ = false;
    int fk_kick_taker_idx_ = -1;
    std::uint32_t fk_kick_taker_dashes_ = 0;
    int fk_goal_kick_count_ = 0;
    int after_fk_fault_time_ = 0;
    [[nodiscard]] static bool is_goal_kick(PlayMode pm) noexcept;
    [[nodiscard]] static bool is_free_kick(PlayMode pm) noexcept;
    void call_free_kick_fault(MatchEngine& engine, SimSide side, Vec2 pos);
    void place_players_for_goalkick(MatchEngine& engine);
    void analyse_free_kick(MatchEngine& engine);

    // 5. TouchRef
    int touch_last_touched_idx_ = -1;
    int touch_last_touched_time_ = -1;
    double touch_last_touched_accel_r_ = 0.0;
    int touch_last_indirect_kicker_idx_ = -1;
    bool touch_indirect_mode_ = false;
    int after_goal_time_ = 0;
    Vec2 touch_prev_ball_pos_;
    [[nodiscard]] static bool is_indirect_free_kick(PlayMode pm) noexcept;
    bool check_goal(MatchEngine& engine);
    void analyse_touch(MatchEngine& engine);

    // 6. CatchRef
    int catch_last_back_passer_idx_ = -1;
    int catch_last_back_passer_time_ = 0;
    int catch_before_last_back_passer_idx_ = -1;
    bool catch_team_l_touched_ = false;
    bool catch_team_r_touched_ = false;
    int after_back_pass_time_ = 0;
    int after_catch_fault_time_ = 0;
    void call_back_pass(MatchEngine& engine, SimSide side);
    void call_catch_fault(MatchEngine& engine, SimSide side, Vec2 pos);
    void analyse_catch(MatchEngine& engine);

    // 7. FoulRef
    int after_foul_time_ = 0;
    void call_foul(MatchEngine& engine, int tackler_idx);
    void call_yellow_card(MatchEngine& engine, int tackler_idx);
    void call_red_card(MatchEngine& engine, int tackler_idx);
    void analyse_foul(MatchEngine& engine);
};

} // namespace lisan_al_gaib::sim
