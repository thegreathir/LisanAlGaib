#include "lisan_al_gaib/sim/referee.hpp"

#include "lisan_al_gaib/sim/match_engine.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

namespace lisan_al_gaib::sim {

void RefereeSuite::reset() {
    half_time_count_ = 0;

    stuck_last_ball_pos_ = Vec2{};
    stuck_counter_ = 0;

    offside_last_kick_time_ = -1;
    offside_last_kick_stoppage_ = 0;
    offside_last_kick_accel_r_ = 0.0;
    offside_last_kicker_side_ = SimSide::Neutral;
    offside_candidates_.clear();
    offside_pos_ = Vec2{};
    after_offside_time_ = 0;

    fk_timer_ = -1;
    fk_kick_taken_ = false;
    fk_kick_taker_idx_ = -1;
    fk_kick_taker_dashes_ = 0;
    fk_goal_kick_count_ = 0;
    after_fk_fault_time_ = 0;

    touch_last_touched_idx_ = -1;
    touch_last_touched_time_ = -1;
    touch_last_touched_accel_r_ = 0.0;
    touch_last_indirect_kicker_idx_ = -1;
    touch_indirect_mode_ = false;
    after_goal_time_ = 0;
    touch_prev_ball_pos_ = Vec2{};

    catch_last_back_passer_idx_ = -1;
    catch_last_back_passer_time_ = 0;
    catch_before_last_back_passer_idx_ = -1;
    catch_team_l_touched_ = false;
    catch_team_r_touched_ = false;
    after_back_pass_time_ = 0;
    after_catch_fault_time_ = 0;

    after_foul_time_ = 0;
}

Vec2 RefereeSuite::truncate_to_pitch(Vec2 pos) {
    pos.x = std::min(pos.x, +kPitchLength * 0.5);
    pos.x = std::max(pos.x, -kPitchLength * 0.5);
    pos.y = std::min(pos.y, +kPitchWidth * 0.5);
    pos.y = std::max(pos.y, -kPitchWidth * 0.5);
    return pos;
}

Vec2 RefereeSuite::move_out_of_penalty(SimSide side, Vec2 pos) {
    if (side != SimSide::Right) {
        if (pos.x <= (-kPitchLength * 0.5 + kPenaltyAreaLength) &&
            std::fabs(pos.y) <= kPenaltyAreaWidth * 0.5) {
            pos.x = -kPitchLength * 0.5 + kPenaltyAreaLength + kEps;
            pos.y = (pos.y > 0.0) ? (+kPenaltyAreaWidth * 0.5 + kEps)
                                  : (-kPenaltyAreaWidth * 0.5 - kEps);
        }
    }
    if (side != SimSide::Left) {
        if (pos.x >= (kPitchLength * 0.5 - kPenaltyAreaLength) &&
            std::fabs(pos.y) <= kPenaltyAreaWidth * 0.5) {
            pos.x = kPitchLength * 0.5 - kPenaltyAreaLength - kEps;
            pos.y = (pos.y > 0.0) ? (+kPenaltyAreaWidth * 0.5 + kEps)
                                  : (-kPenaltyAreaWidth * 0.5 - kEps);
        }
    }
    return pos;
}

Vec2 RefereeSuite::move_out_of_goal_area(SimSide side, Vec2 pos) {
    if (side != SimSide::Right) {
        if (pos.x <= (-kPitchLength * 0.5 + kGoalAreaLength) &&
            std::fabs(pos.y) <= kGoalAreaWidth * 0.5) {
            pos.x = -kPitchLength * 0.5 + kGoalAreaLength + kEps;
        }
    }
    if (side != SimSide::Left) {
        if (pos.x >= (kPitchLength * 0.5 - kGoalAreaLength) &&
            std::fabs(pos.y) <= kGoalAreaWidth * 0.5) {
            pos.x = kPitchLength * 0.5 - kGoalAreaLength - kEps;
        }
    }
    return pos;
}

bool RefereeSuite::in_penalty_area(SimSide side, const Vec2& pos, double ball_size) {
    if (side != SimSide::Right) {
        const RectArea pen_l = RectArea::from_center_size(
            Vec2{-kPitchLength * 0.5 + kPenaltyAreaLength * 0.5, 0.0},
            Vec2{kPenaltyAreaLength + ball_size * 2.0, kPenaltyAreaWidth + ball_size * 2.0}
        );
        if (pen_l.in_area(pos)) return true;
    }
    if (side != SimSide::Left) {
        const RectArea pen_r = RectArea::from_center_size(
            Vec2{+kPitchLength * 0.5 - kPenaltyAreaLength * 0.5, 0.0},
            Vec2{kPenaltyAreaLength + ball_size * 2.0, kPenaltyAreaWidth + ball_size * 2.0}
        );
        if (pen_r.in_area(pos)) return true;
    }
    return false;
}

bool RefereeSuite::is_penalty_shootout(PlayMode pm) noexcept {
    switch (pm) {
        case PlayMode::PenaltySetupLeft:
        case PlayMode::PenaltyReadyLeft:
        case PlayMode::PenaltyTakenLeft:
        case PlayMode::PenaltyMissLeft:
        case PlayMode::PenaltyScoreLeft:
        case PlayMode::PenaltySetupRight:
        case PlayMode::PenaltyReadyRight:
        case PlayMode::PenaltyTakenRight:
        case PlayMode::PenaltyMissRight:
        case PlayMode::PenaltyScoreRight:
            return true;
        default:
            return false;
    }
}

void RefereeSuite::award_free_kick(MatchEngine& engine, SimSide side, Vec2 pos) {
    pos = truncate_to_pitch(pos);
    const SimSide opp = (side == SimSide::Left) ? SimSide::Right : SimSide::Left;
    pos = move_out_of_penalty(opp, pos);
    if (side == SimSide::Left) {
        engine.place_ball(PlayMode::FreeKickLeft, SimSide::Left, pos);
    } else if (side == SimSide::Right) {
        engine.place_ball(PlayMode::FreeKickRight, SimSide::Right, pos);
    }
}

void RefereeSuite::award_goal_kick(MatchEngine& engine, SimSide side, Vec2 pos) {
    pos.y = (pos.y > 0.0) ? (kGoalAreaWidth * 0.5) : (-kGoalAreaWidth * 0.5);
    engine.clear_ball_catcher();
    if (side == SimSide::Left) {
        pos.x = -kPitchLength * 0.5 + kGoalAreaLength;
        engine.place_ball(PlayMode::GoalKickLeft, SimSide::Left, pos);
    } else {
        pos.x = kPitchLength * 0.5 - kGoalAreaLength;
        engine.place_ball(PlayMode::GoalKickRight, SimSide::Right, pos);
    }
}

void RefereeSuite::award_drop_ball(MatchEngine& engine, Vec2 pos) {
    engine.clear_ball_catcher();
    pos = truncate_to_pitch(pos);
    pos = move_out_of_penalty(SimSide::Neutral, pos);
    engine.place_ball(PlayMode::DropBall, SimSide::Neutral, pos);
    engine.place_players_in_field();
    if (!is_penalty_shootout(engine.playmode())) {
        engine.change_play_mode(PlayMode::PlayOn);
    }
}

void RefereeSuite::award_kick_in(MatchEngine& engine, SimSide side, Vec2 pos) {
    engine.clear_ball_catcher();
    pos = truncate_to_pitch(pos);
    if (side == SimSide::Left) {
        engine.place_ball(PlayMode::KickInLeft, SimSide::Left, pos);
    } else {
        engine.place_ball(PlayMode::KickInRight, SimSide::Right, pos);
    }
}

void RefereeSuite::award_corner_kick(MatchEngine& engine, SimSide side, Vec2 pos) {
    engine.clear_ball_catcher();
    const double margin = engine.server_params().ckick_margin;
    pos.y = (pos.y > 0.0) ? (kPitchWidth * 0.5 - margin) : (-kPitchWidth * 0.5 + margin);
    if (side == SimSide::Left) {
        pos.x = kPitchLength * 0.5 - margin;
        engine.place_ball(PlayMode::CornerKickLeft, SimSide::Left, pos);
    } else {
        pos.x = -kPitchLength * 0.5 + margin;
        engine.place_ball(PlayMode::CornerKickRight, SimSide::Right, pos);
    }
}

void RefereeSuite::place_players_in_their_field(MatchEngine& engine) {
    const RectArea fld_l = RectArea::from_center_size(
        Vec2{-kPitchLength / 4.0, 0.0}, Vec2{kPitchLength / 2.0, kPitchWidth}
    );
    const RectArea fld_r = RectArea::from_center_size(
        Vec2{+kPitchLength / 4.0, 0.0}, Vec2{kPitchLength / 2.0, kPitchWidth}
    );
    const bool kick_off_offside = engine.server_params().forbid_kick_off_offside &&
        (engine.playmode() == PlayMode::KickOffLeft || engine.playmode() == PlayMode::KickOffRight);

    // Matches upstream: iterates remotePlayers()
    for (int idx : engine.remote_player_order()) {
        auto& p = engine.players()[static_cast<std::size_t>(idx)];
        if (!p.enabled) continue;
        if (p.side == SimSide::Left) {
            if (p.pos.x > 0.0) {
                if (kick_off_offside) {
                    p.pos = Vec2{-p.size, p.pos.y};
                } else {
                    // RArea::randomize(): PVector(drand(left, right), drand(bottom, top)) — right-to-left on GCC x86-64
                    const double ry = engine.rng().drand(fld_l.bottom, fld_l.top);
                    const double rx = engine.rng().drand(fld_l.left, fld_l.right);
                    p.pos = Vec2{rx, ry};
                }
            }
        } else if (p.side == SimSide::Right) {
            if (p.pos.x < 0.0) {
                if (kick_off_offside) {
                    p.pos = Vec2{p.size, p.pos.y};
                } else {
                    const double ry = engine.rng().drand(fld_r.bottom, fld_r.top);
                    const double rx = engine.rng().drand(fld_r.left, fld_r.right);
                    p.pos = Vec2{rx, ry};
                }
            }
        }

        if (p.side != engine.kick_off_side()) {
            const CircleArea expand_c{Vec2{0.0, 0.0}, kKickOffClearDistance + p.size};
            if (expand_c.in_area(p.pos)) {
                p.pos = expand_c.nearest_edge(p.pos);
            }
        }
    }
}

void RefereeSuite::clear_players_from_ball(MatchEngine& engine, SimSide side) {
    const PlayMode pm = engine.playmode();
    const double bs = engine.server_params().ball_size;
    const double clear_dist =
        (pm == PlayMode::IllegalDefenseLeft || pm == PlayMode::IllegalDefenseRight ||
         pm == PlayMode::BackPassLeft || pm == PlayMode::BackPassRight ||
         ((pm == PlayMode::FoulChargeLeft || pm == PlayMode::FoulPushLeft) &&
          in_penalty_area(SimSide::Left, engine.ball().pos, bs)) ||
         ((pm == PlayMode::FoulChargeRight || pm == PlayMode::FoulPushRight) &&
          in_penalty_area(SimSide::Right, engine.ball().pos, bs)))
        ? kGoalAreaLength
        : kKickOffClearDistance;

    const bool indirect =
        pm == PlayMode::BackPassLeft || pm == PlayMode::BackPassRight ||
        pm == PlayMode::FoulChargeLeft || pm == PlayMode::FoulChargeRight ||
        pm == PlayMode::FoulPushLeft || pm == PlayMode::FoulPushRight ||
        pm == PlayMode::IndFreeKickLeft || pm == PlayMode::IndFreeKickRight;

    const double max_x = kPitchLength * 0.5 + kPitchMargin;
    const double max_y = kPitchWidth * 0.5 + kPitchMargin;
    const Vec2& bpos = engine.ball().pos;

    const bool ball_at_corner =
        (std::fabs(bpos.x) > max_x - clear_dist && std::fabs(bpos.y) > max_y - clear_dist);

    for (int loop = 0; loop < 10; ++loop) {
        bool exist = false;
        for (auto& p : engine.players()) {
            if (!p.enabled) continue;
            if (side != SimSide::Neutral && p.side != side) continue;
            if (indirect && std::fabs(p.pos.x) >= kPitchLength * 0.5) continue;

            const CircleArea clear_area{bpos, clear_dist + p.size};
            if (!clear_area.in_area(p.pos)) continue;

            const CircleArea expand_clear_area{bpos, clear_dist + p.size + 1.0e-5};
            Vec2 new_pos = expand_clear_area.nearest_edge(p.pos);
            if (ball_at_corner &&
                std::fabs(new_pos.x) > kPitchLength * 0.5 &&
                std::fabs(new_pos.y) > kPitchWidth * 0.5) {
                new_pos -= bpos;
                new_pos.rotate(kPi);
                new_pos += bpos;
            }
            if (indirect && std::fabs(new_pos.x) > kPitchLength * 0.5) {
                const double tangent = (new_pos.y - bpos.y) / (new_pos.x - bpos.x);
                new_pos.x = kPitchLength * 0.5 * (new_pos.x > 0.0 ? 1.0 : -1.0);
                new_pos.y = bpos.y + tangent * (new_pos.x - bpos.x);
            }
            if (std::fabs(new_pos.x) > max_x) {
                const double r = clear_dist + p.size;
                const double theta = std::acos((max_x - std::fabs(bpos.x)) / r);
                const double tmp_y = std::fabs(r * std::sin(theta));
                new_pos.x = (new_pos.x < 0.0) ? -max_x : +max_x;
                new_pos.y = bpos.y + ((new_pos.y < bpos.y) ? (-tmp_y - 1.0e-5) : (+tmp_y + 1.0e-5));
            }
            if (std::fabs(new_pos.y) > max_y) {
                const double r = clear_dist + p.size;
                const double theta = std::acos((max_y - std::fabs(bpos.y)) / r);
                const double tmp_x = std::fabs(r * std::sin(theta));
                new_pos.x = bpos.x + ((new_pos.x < bpos.x) ? (-tmp_x - 1.0e-5) : (+tmp_x + 1.0e-5));
                new_pos.y = (new_pos.y < 0.0) ? -max_y : +max_y;
            }
            if (std::fabs(new_pos.x) > max_x || std::fabs(new_pos.y) > max_y) {
                new_pos -= bpos;
                new_pos.rotate(kPi);
                new_pos += bpos;
            }
            p.pos = new_pos;
            p.vel = Vec2{};
            p.accel = Vec2{};
            exist = true;
        }
        if (exist) {
            engine.collisions();
        } else {
            break;
        }
    }
}

void RefereeSuite::check_foul(
    MatchEngine& engine,
    int tackler_idx,
    bool foul,
    bool& detect_charge,
    bool& detect_yellow,
    bool& detect_red
) {
    bool foul_charge = false;
    bool yellow_card = false;
    bool red_card = false;

    const auto& tackler = engine.players()[static_cast<std::size_t>(tackler_idx)];
    const double bs = engine.server_params().ball_size;
    std::bernoulli_distribution dst(tackler.player_type->foul_detect_probability);
    std::bernoulli_distribution red_dst(engine.server_params().red_card_probability);

    const double ball_dist2 = tackler.pos.distance2(engine.ball().pos);
    const double ball_angle = (engine.ball().pos - tackler.pos).th();

    for (auto& p : engine.players()) {
        if (!p.enabled) continue;
        if (p.side == tackler.side) continue;
        if (p.pos.distance2(engine.ball().pos) > std::pow(p.kickable_area(bs), 2)) continue;

        bool pre_check = false;
        if (foul) {
            p.foul_cycles = engine.server_params().foul_cycles;
            p.command_done = true;
            p.state |= player_state::kFoulCharged;
            if (dst(engine.rng().engine())) {
                pre_check = true;
                foul_charge = true;
            }
        }

        if (p.dash_cycles < 0) continue;

        Vec2 player_rel = p.pos - tackler.pos;
        if (player_rel.r2() > ball_dist2) continue;

        player_rel.rotate(-ball_angle);
        if (player_rel.x < 0.0 || std::fabs(player_rel.y) > p.size + tackler.size) continue;

        const double body_diff = std::fabs(normalize_angle(p.angle_body_committed - ball_angle));
        if (body_diff > kPi * 0.5) continue;

        if (foul) {
            if (pre_check) {
                yellow_card = true;
                if (red_dst(engine.rng().engine())) {
                    yellow_card = false;
                    red_card = true;
                }
            }
        } else {
            if (dst(engine.rng().engine())) {
                foul_charge = true;
                if (red_dst(engine.rng().engine())) {
                    yellow_card = true;
                }
            }
        }
    }

    detect_charge = foul_charge;
    detect_yellow = yellow_card;
    detect_red = red_card;
}

bool RefereeSuite::cross_goal_line(const MatchEngine& engine, SimSide side, const Vec2& prev_ball_pos) const {
    const Vec2& bpos = engine.ball().pos;
    const auto& sp = engine.server_params();
    if (prev_ball_pos.x == bpos.x) return false;
    if (std::fabs(bpos.x) <= kPitchLength * 0.5 + sp.ball_size) return false;
    if (std::fabs(prev_ball_pos.x) > kPitchLength * 0.5 + sp.ball_size) return false;
    if (static_cast<int>(side) * bpos.x >= 0.0) return false;
    if (std::fabs(prev_ball_pos.y) > (sp.goal_width * 0.5 + kGoalPostRadius) &&
        std::fabs(prev_ball_pos.x) > kPitchLength * 0.5) {
        return false;
    }

    const double dx = bpos.x - prev_ball_pos.x;
    const double dy = bpos.y - prev_ball_pos.y;
    const double gradient = dy / dx;
    const double offset = prev_ball_pos.y - gradient * prev_ball_pos.x;
    const double x = (kPitchLength * 0.5 + sp.ball_size) * (-static_cast<int>(side));
    const double y_intercept = gradient * x + offset;
    return std::fabs(y_intercept) <= (sp.goal_width * 0.5 + kGoalPostRadius);
}

// =========================================================================
// Event dispatchers in exact rcssserver registration order:
// TimeRef -> BallStuckRef -> OffsideRef -> FreeKickRef -> TouchRef -> CatchRef -> FoulRef
// =========================================================================

void RefereeSuite::on_kick_taken(MatchEngine& engine, int kicker_idx, double accel_r) {
    // 3. OffsideRef
    set_offside_mark(engine, kicker_idx, accel_r);

    // 4. FreeKickRef
    if (!is_penalty_shootout(engine.playmode())) {
        const auto& kicker = engine.players()[static_cast<std::size_t>(kicker_idx)];
        const PlayMode pm = engine.playmode();
        if (is_goal_kick(pm)) {
            if ((pm == PlayMode::GoalKickLeft && kicker.side != SimSide::Left) ||
                (pm == PlayMode::GoalKickRight && kicker.side != SimSide::Right)) {
                const SimSide opp = (kicker.side == SimSide::Left) ? SimSide::Right : SimSide::Left;
                award_goal_kick(engine, opp, engine.ball().pos);
                fk_goal_kick_count_ = -1;
                fk_kick_taken_ = false;
            } else {
                if (fk_kick_taken_) {
                    const auto& taker = engine.players()[static_cast<std::size_t>(fk_kick_taker_idx_)];
                    if (kicker_idx != fk_kick_taker_idx_) {
                        if (engine.server_params().proper_goal_kicks) {
                            award_goal_kick(engine, taker.side, engine.ball().pos);
                        }
                    } else if (fk_kick_taker_dashes_ != taker.dash_count) {
                        if (engine.server_params().free_kick_faults) {
                            engine.set_player_state(taker.side, taker.unum, player_state::kFreeKickFault);
                            call_free_kick_fault(engine, kicker.side, engine.ball().pos);
                        } else if (engine.server_params().proper_goal_kicks) {
                            award_goal_kick(engine, taker.side, engine.ball().pos);
                        }
                    }
                }
                fk_kick_taken_ = true;
                fk_kick_taker_idx_ = kicker_idx;
                fk_kick_taker_dashes_ = kicker.dash_count;
            }
        } else if (pm == PlayMode::OffSideLeft || pm == PlayMode::OffSideRight) {
            // do nothing
        } else if (pm != PlayMode::PlayOn) {
            fk_kick_taken_ = true;
            fk_kick_taker_idx_ = kicker_idx;
            fk_kick_taker_dashes_ = kicker.dash_count;
            engine.change_play_mode(PlayMode::PlayOn);
        } else {
            if (fk_kick_taken_) {
                if (fk_kick_taker_idx_ == kicker_idx && engine.server_params().free_kick_faults) {
                    const auto& taker = engine.players()[static_cast<std::size_t>(fk_kick_taker_idx_)];
                    if (taker.dash_count > fk_kick_taker_dashes_) {
                        engine.set_player_state(taker.side, taker.unum, player_state::kFreeKickFault);
                        call_free_kick_fault(engine, taker.side, engine.ball().pos);
                    }
                } else {
                    fk_kick_taken_ = false;
                }
            }
        }
    }

    // 5. TouchRef
    if (std::fabs(engine.ball().pos.x) <= kPitchLength * 0.5 + engine.server_params().ball_size) {
        if (engine.playmode() == PlayMode::PlayOn &&
            touch_last_indirect_kicker_idx_ >= 0 &&
            touch_last_indirect_kicker_idx_ != kicker_idx) {
            touch_last_indirect_kicker_idx_ = -1;
            touch_indirect_mode_ = false;
        }
        if (touch_indirect_mode_) {
            touch_last_indirect_kicker_idx_ = kicker_idx;
        }
        if (touch_last_touched_time_ == engine.time() && touch_last_touched_accel_r_ <= accel_r) {
            touch_last_touched_idx_ = kicker_idx;
            touch_last_touched_accel_r_ = accel_r;
        } else if (touch_last_touched_time_ < engine.time()) {
            touch_last_touched_idx_ = kicker_idx;
            touch_last_touched_time_ = engine.time();
            touch_last_touched_accel_r_ = accel_r;
        }
    }

    // 6. CatchRef
    {
        const auto& kicker = engine.players()[static_cast<std::size_t>(kicker_idx)];
        if (kicker.side == SimSide::Left) catch_team_l_touched_ = true;
        else if (kicker.side == SimSide::Right) catch_team_r_touched_ = true;

        if (catch_team_l_touched_ && catch_team_r_touched_) {
            catch_last_back_passer_idx_ = -1;
            catch_before_last_back_passer_idx_ = -1;
        } else if (catch_last_back_passer_idx_ != kicker_idx) {
            catch_before_last_back_passer_idx_ = catch_last_back_passer_idx_;
            catch_last_back_passer_idx_ = kicker_idx;
            catch_last_back_passer_time_ = engine.time();
        } else {
            catch_last_back_passer_time_ = engine.time();
        }
    }
}

void RefereeSuite::on_failed_kick_taken(MatchEngine& engine, int kicker_idx) {
    check_intentional_offside(engine, kicker_idx);
}

void RefereeSuite::on_tackle_taken(MatchEngine& engine, int tackler_idx, double accel_r, bool foul) {
    // OffsideRef, FreeKickRef, TouchRef, CatchRef all delegate to kickTaken
    on_kick_taken(engine, tackler_idx, accel_r);

    // 7. FoulRef
    if (!is_penalty_shootout(engine.playmode()) && !engine.server_params().keepaway) {
        bool detect_charge = false;
        bool detect_yellow = false;
        bool detect_red = false;
        check_foul(engine, tackler_idx, foul, detect_charge, detect_yellow, detect_red);
        if (detect_red) {
            call_red_card(engine, tackler_idx);
        } else if (detect_yellow) {
            call_yellow_card(engine, tackler_idx);
        } else if (detect_charge) {
            call_foul(engine, tackler_idx);
        }
    }
}

void RefereeSuite::on_failed_tackle_taken(MatchEngine& engine, int tackler_idx, bool /*foul*/) {
    check_intentional_offside(engine, tackler_idx);
}

void RefereeSuite::on_ball_caught(MatchEngine& engine, int catcher_idx) {
    if (is_penalty_shootout(engine.playmode())) return;
    const auto& catcher = engine.players()[static_cast<std::size_t>(catcher_idx)];
    const PlayMode pm = engine.playmode();
    const double bs = engine.server_params().ball_size;

    if (pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight && pm != PlayMode::TimeOver &&
        !in_penalty_area(catcher.side, engine.ball().pos, bs)) {
        call_catch_fault(engine, catcher.side, engine.ball().pos);
        return;
    }

    if (engine.server_params().back_passes &&
        pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight && pm != PlayMode::TimeOver &&
        catch_last_back_passer_idx_ >= 0) {
        const auto& passer = engine.players()[static_cast<std::size_t>(catch_last_back_passer_idx_)];
        if (passer.team_index == catcher.team_index) {
            const bool self_after_opp =
                (catch_last_back_passer_idx_ == catcher_idx) &&
                (catch_before_last_back_passer_idx_ >= 0) &&
                (engine.players()[static_cast<std::size_t>(catch_before_last_back_passer_idx_)].team_index != catcher.team_index);
            const bool simultaneous =
                (engine.time() == catch_last_back_passer_time_) &&
                (catch_before_last_back_passer_idx_ < 0 ||
                 engine.players()[static_cast<std::size_t>(catch_before_last_back_passer_idx_)].team_index != catcher.team_index);
            if (!self_after_opp && !simultaneous) {
                engine.set_player_state(passer.side, passer.unum, player_state::kBackPass);
                call_back_pass(engine, catcher.side);
                return;
            }
        }
    }

    catch_last_back_passer_idx_ = -1;
    catch_before_last_back_passer_idx_ = -1;
    award_free_kick(engine, catcher.side, engine.ball().pos);
}

void RefereeSuite::on_ball_punched(MatchEngine& engine, int catcher_idx) {
    if (is_penalty_shootout(engine.playmode())) return;
    const auto& catcher = engine.players()[static_cast<std::size_t>(catcher_idx)];
    const PlayMode pm = engine.playmode();
    const double bs = engine.server_params().ball_size;

    if (pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight && pm != PlayMode::TimeOver &&
        !in_penalty_area(catcher.side, engine.ball().pos, bs)) {
        call_catch_fault(engine, catcher.side, engine.ball().pos);
        return;
    }

    if (pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight && pm != PlayMode::TimeOver &&
        engine.time() != catch_last_back_passer_time_ &&
        catch_last_back_passer_idx_ >= 0 &&
        engine.server_params().back_passes) {
        const auto& passer = engine.players()[static_cast<std::size_t>(catch_last_back_passer_idx_)];
        if (passer.team_index == catcher.team_index) {
            const bool self_after_opp =
                (catch_last_back_passer_idx_ == catcher_idx) &&
                (catch_before_last_back_passer_idx_ >= 0) &&
                (engine.players()[static_cast<std::size_t>(catch_before_last_back_passer_idx_)].team_index != catcher.team_index);
            if (!self_after_opp) {
                engine.set_player_state(passer.side, passer.unum, player_state::kBackPass);
                call_back_pass(engine, catcher.side);
            }
            return;
        }
    }

    catch_last_back_passer_idx_ = -1;
    catch_before_last_back_passer_idx_ = -1;
}

void RefereeSuite::on_ball_touched(MatchEngine& engine, int player_idx) {
    const auto& player = engine.players()[static_cast<std::size_t>(player_idx)];

    // 3. OffsideRef
    set_offside_mark(engine, player_idx, 0.0);

    // 4. FreeKickRef
    {
        const PlayMode pm = engine.playmode();
        if ((pm == PlayMode::GoalKickLeft && player.side != SimSide::Left) ||
            (pm == PlayMode::GoalKickRight && player.side != SimSide::Right)) {
            const SimSide opp = (player.side == SimSide::Left) ? SimSide::Right : SimSide::Left;
            award_goal_kick(engine, opp, engine.ball().pos);
            fk_goal_kick_count_ = -1;
            fk_kick_taken_ = false;
        } else if (fk_kick_taken_) {
            if (fk_kick_taker_idx_ == player_idx && engine.server_params().free_kick_faults) {
                const auto& taker = engine.players()[static_cast<std::size_t>(fk_kick_taker_idx_)];
                if (taker.dash_count > fk_kick_taker_dashes_) {
                    engine.set_player_state(taker.side, taker.unum, player_state::kFreeKickFault);
                    call_free_kick_fault(engine, taker.side, engine.ball().pos);
                }
            } else {
                fk_kick_taken_ = false;
            }
        }
    }

    // 5. TouchRef
    if (std::fabs(engine.ball().pos.x) <= kPitchLength * 0.5 + engine.server_params().ball_size) {
        if (engine.playmode() == PlayMode::PlayOn &&
            touch_last_indirect_kicker_idx_ >= 0 &&
            touch_last_indirect_kicker_idx_ != player_idx) {
            touch_last_indirect_kicker_idx_ = -1;
            touch_indirect_mode_ = false;
        }
        if (touch_indirect_mode_) {
            touch_last_indirect_kicker_idx_ = player_idx;
        }
        if (touch_last_touched_time_ == engine.time() && touch_last_touched_accel_r_ <= 0.0) {
            touch_last_touched_idx_ = player_idx;
            touch_last_touched_accel_r_ = 0.0;
        } else if (touch_last_touched_time_ < engine.time()) {
            touch_last_touched_idx_ = player_idx;
            touch_last_touched_time_ = engine.time();
            touch_last_touched_accel_r_ = 0.0;
        }
    }

    // 6. CatchRef
    if (player.side == SimSide::Left) catch_team_l_touched_ = true;
    else if (player.side == SimSide::Right) catch_team_r_touched_ = true;
    if (catch_team_l_touched_ && catch_team_r_touched_) {
        catch_before_last_back_passer_idx_ = -1;
        catch_last_back_passer_idx_ = -1;
    }
}

void RefereeSuite::on_play_mode_change(MatchEngine& engine, PlayMode pm) {
    // 3. OffsideRef
    if (pm != PlayMode::PlayOn) {
        offside_candidates_.clear();
    }

    // 4. FreeKickRef
    if (pm != PlayMode::PlayOn) {
        fk_kick_taken_ = false;
    }
    if (pm == PlayMode::KickOffLeft || pm == PlayMode::KickInLeft ||
        pm == PlayMode::FreeKickLeft || pm == PlayMode::IndFreeKickLeft ||
        pm == PlayMode::CornerKickLeft || pm == PlayMode::GoalKickLeft) {
        clear_players_from_ball(engine, SimSide::Right);
    } else if (pm == PlayMode::KickOffRight || pm == PlayMode::KickInRight ||
               pm == PlayMode::FreeKickRight || pm == PlayMode::IndFreeKickRight ||
               pm == PlayMode::CornerKickRight || pm == PlayMode::GoalKickRight) {
        clear_players_from_ball(engine, SimSide::Left);
    } else if (pm == PlayMode::DropBall) {
        clear_players_from_ball(engine, SimSide::Neutral);
    }

    if (is_goal_kick(pm)) {
        fk_timer_ = engine.server_params().drop_ball_time;
        // Note: in rcssserver Stadium::changePlayMode sets M_playmode = pm BEFORE calling
        // ref->playModeChange(pm), so goalKick(M_stadium.playmode()) is ALWAYS true here!
        fk_goal_kick_count_++;
    } else {
        fk_goal_kick_count_ = 0;
    }
    if (is_free_kick(pm)) {
        fk_timer_ = engine.server_params().drop_ball_time;
    }
    if (!is_free_kick(pm) && !is_goal_kick(pm)) {
        fk_timer_ = -1;
    }
    if (pm == PlayMode::FreeKickFaultLeft || pm == PlayMode::FreeKickFaultRight) {
        engine.clear_ball_catcher();
        after_fk_fault_time_ = 0;
    }

    // 5. TouchRef
    if (pm != PlayMode::PlayOn) {
        touch_last_touched_idx_ = -1;
        touch_last_indirect_kicker_idx_ = -1;
    }
    if (is_indirect_free_kick(pm)) {
        touch_indirect_mode_ = true;
    } else if (pm != PlayMode::PlayOn) {
        touch_indirect_mode_ = false;
    }

    // 6. CatchRef
    if (pm != PlayMode::PlayOn) {
        catch_last_back_passer_idx_ = -1;
        catch_before_last_back_passer_idx_ = -1;
    }
    if (pm == PlayMode::BackPassRight || pm == PlayMode::BackPassLeft) {
        engine.clear_ball_catcher();
        after_back_pass_time_ = 0;
    } else if (pm == PlayMode::CatchFaultLeft) {
        // Note: upstream typo checks PM_CatchFault_Left || PM_CatchFault_Left
        engine.clear_ball_catcher();
        after_catch_fault_time_ = 0;
    }

    // 7. FoulRef
    if (pm == PlayMode::FoulChargeLeft || pm == PlayMode::FoulChargeRight ||
        pm == PlayMode::FoulPushLeft || pm == PlayMode::FoulPushRight) {
        after_foul_time_ = 0;
    }
}

void RefereeSuite::analyse(MatchEngine& engine) {
    analyse_time(engine);
    analyse_ball_stuck(engine);
    analyse_offside(engine);
    analyse_free_kick(engine);
    analyse_touch(engine);
    analyse_catch(engine);
    analyse_foul(engine);
    // IllegalDefenseRef is disabled when illegal_defense_number == 0 (Profile E1)
}

// =========================================================================
// Individual referee analyse() implementations
// =========================================================================

void RefereeSuite::analyse_time(MatchEngine& engine) {
    const PlayMode pm = engine.playmode();
    if (pm == PlayMode::BeforeKickOff || pm == PlayMode::TimeOver || is_stoppage_playmode(pm)) {
        return;
    }
    const auto& sp = engine.server_params();
    const int ht = sp.half_time_cycles();
    if (ht > 0) {
        const int normal_time = ht * sp.nr_normal_halfs;
        const int maximum_time = normal_time + sp.extra_half_time_cycles() * sp.nr_extra_halfs;

        if (engine.time() >= maximum_time) {
            if (sp.penalty_shoot_outs && engine.team_left().point == engine.team_right().point) {
                return;
            }
            engine.send_referee_audio("time_up");
            engine.change_play_mode(PlayMode::TimeOver);
            return;
        }
        if (engine.time() >= normal_time) {
            const int extra_count = (half_time_count_ + 1) - sp.nr_normal_halfs;
            if (!engine.team_left().enabled || !engine.team_right().enabled) {
                engine.send_referee_audio("time_up_without_a_team");
                engine.change_play_mode(PlayMode::TimeOver);
                return;
            }
            if (sp.golden_goal && engine.team_left().point != engine.team_right().point) {
                engine.send_referee_audio("time_up");
                engine.change_play_mode(PlayMode::TimeOver);
                return;
            }
            if (engine.time() >= normal_time + sp.extra_half_time_cycles() * extra_count) {
                if (extra_count == 0 && engine.team_left().point != engine.team_right().point) {
                    engine.send_referee_audio("time_up");
                    engine.change_play_mode(PlayMode::TimeOver);
                } else {
                    ++half_time_count_;
                    engine.send_referee_audio("time_extended");
                    const SimSide ks = (half_time_count_ % 2 == 0) ? SimSide::Left : SimSide::Right;
                    engine.call_half_time(ks, half_time_count_);
                    place_players_in_their_field(engine);
                }
                return;
            }
        } else if (engine.time() >= ht * (half_time_count_ + 1)) {
            ++half_time_count_;
            const SimSide ks = (half_time_count_ % 2 == 0) ? SimSide::Left : SimSide::Right;
            engine.send_referee_audio("half_time");
            engine.call_half_time(ks, half_time_count_);
            place_players_in_their_field(engine);
            return;
        }
    }
}

void RefereeSuite::analyse_ball_stuck(MatchEngine& engine) {
    const auto& sp = engine.server_params();
    if (sp.ball_stuck_area <= 0.0 || sp.drop_ball_time <= 0) return;
    if (engine.playmode() != PlayMode::PlayOn) {
        stuck_last_ball_pos_ = engine.ball().pos;
        stuck_counter_ = 0;
        return;
    }
    if (engine.ball().pos.distance2(stuck_last_ball_pos_) <= std::pow(sp.ball_stuck_area, 2)) {
        ++stuck_counter_;
        if (stuck_counter_ >= sp.drop_ball_time) {
            stuck_last_ball_pos_ = engine.ball().pos;
            stuck_counter_ = 0;
            award_drop_ball(engine, engine.ball().pos);
        }
    } else {
        stuck_last_ball_pos_ = engine.ball().pos;
        stuck_counter_ = 0;
    }
}

void RefereeSuite::set_offside_mark(MatchEngine& engine, int kicker_idx, double accel_r) {
    if (!engine.server_params().use_offside) return;
    if (offside_last_kick_time_ == engine.time() &&
        offside_last_kick_stoppage_ == engine.stoppage_time()) {
        offside_last_kicker_side_ = SimSide::Neutral;
        offside_candidates_.clear();
        return;
    }
    if (offside_last_kick_time_ != engine.time()) {
        offside_last_kick_accel_r_ = 0.0;
    }
    offside_last_kick_time_ = engine.time();
    offside_last_kick_stoppage_ = engine.stoppage_time();

    const auto& kicker = engine.players()[static_cast<std::size_t>(kicker_idx)];
    if (offside_last_kick_accel_r_ < accel_r) {
        offside_last_kicker_side_ = kicker.side;
        offside_last_kick_accel_r_ = accel_r;
    }

    for (const auto& c : offside_candidates_) {
        if (c.player_idx == kicker_idx) {
            offside_pos_ = c.pos;
            call_offside(engine);
            return;
        }
    }

    offside_candidates_.clear();
    const PlayMode pm = engine.playmode();
    if (pm == PlayMode::GoalKickLeft || pm == PlayMode::GoalKickRight ||
        pm == PlayMode::KickInLeft || pm == PlayMode::KickInRight ||
        pm == PlayMode::CornerKickLeft || pm == PlayMode::CornerKickRight) {
        return;
    }

    double first = 0.0;
    double second = 0.0;
    double offside_line = 0.0;

    if (kicker.side == SimSide::Left) {
        for (const auto& p : engine.players()) {
            if (!p.enabled || p.side != SimSide::Right) continue;
            if (p.pos.x > second) {
                second = p.pos.x;
                if (second > first) std::swap(first, second);
            }
        }
        offside_line = (second > engine.ball().pos.x) ? second : engine.ball().pos.x;
        for (std::size_t i = 0; i < engine.players().size(); ++i) {
            const auto& p = engine.players()[i];
            if (!p.enabled) continue;
            if (p.side == SimSide::Left && p.pos.x > offside_line && p.unum != kicker.unum) {
                offside_candidates_.push_back(OffsideCandidate{static_cast<int>(i), Vec2{offside_line, p.pos.y}});
            }
        }
    } else if (kicker.side == SimSide::Right) {
        for (const auto& p : engine.players()) {
            if (!p.enabled || p.side != SimSide::Left) continue;
            if (p.pos.x < second) {
                second = p.pos.x;
                if (second < first) std::swap(first, second);
            }
        }
        offside_line = (second < engine.ball().pos.x) ? second : engine.ball().pos.x;
        for (std::size_t i = 0; i < engine.players().size(); ++i) {
            const auto& p = engine.players()[i];
            if (!p.enabled) continue;
            if (p.side == SimSide::Right && p.pos.x < offside_line && p.unum != kicker.unum) {
                offside_candidates_.push_back(OffsideCandidate{static_cast<int>(i), Vec2{offside_line, p.pos.y}});
            }
        }
    }
}

void RefereeSuite::check_intentional_offside(MatchEngine& engine, int kicker_idx) {
    if (!engine.server_params().use_offside) return;
    const double area2 = std::pow(engine.server_params().offside_active_area_size, 2);
    // Note: iterate by index because call_offside clears offside_candidates_
    for (std::size_t i = 0; i < offside_candidates_.size(); ++i) {
        const auto c = offside_candidates_[i];
        if (c.player_idx == kicker_idx &&
            engine.players()[static_cast<std::size_t>(kicker_idx)].pos.distance2(engine.ball().pos) < area2) {
            offside_pos_ = c.pos;
            call_offside(engine);
            break;
        }
    }
}

void RefereeSuite::call_offside(MatchEngine& engine) {
    if (is_penalty_shootout(engine.playmode())) return;
    if (offside_last_kicker_side_ == SimSide::Neutral) return;

    const double margin = engine.server_params().ckick_margin;
    const RectArea pt = RectArea::from_center_size(
        Vec2{0.0, 0.0}, Vec2{kPitchLength - 2.0 * margin, kPitchWidth - 2.0 * margin}
    );
    const RectArea g_l = RectArea::from_center_size(
        Vec2{-kPitchLength / 2.0 + kGoalAreaLength / 2.0, 0.0},
        Vec2{kGoalAreaLength, kGoalAreaWidth}
    );
    const RectArea g_r = RectArea::from_center_size(
        Vec2{+kPitchLength / 2.0 - kGoalAreaLength / 2.0, 0.0},
        Vec2{kGoalAreaLength, kGoalAreaWidth}
    );

    Vec2 pos;
    if (offside_pos_.x > kPitchLength / 2.0 || g_r.in_area(offside_pos_)) {
        pos.x = +kPitchLength / 2.0 - kGoalAreaLength;
        pos.y = (offside_pos_.y > 0.0 ? 1.0 : -1.0) * kGoalAreaWidth / 2.0;
    } else if (offside_pos_.x < -kPitchLength / 2.0 || g_l.in_area(offside_pos_)) {
        pos.x = -kPitchLength / 2.0 + kGoalAreaLength;
        pos.y = (offside_pos_.y > 0.0 ? 1.0 : -1.0) * kGoalAreaWidth / 2.0;
    } else if (!pt.in_area(offside_pos_)) {
        pos = pt.nearest_edge(offside_pos_);
    } else {
        pos = offside_pos_;
    }

    if (offside_last_kicker_side_ == SimSide::Left) {
        engine.place_ball(PlayMode::OffSideLeft, SimSide::Right, pos);
    } else {
        engine.place_ball(PlayMode::OffSideRight, SimSide::Left, pos);
    }
    engine.clear_ball_catcher();
    offside_candidates_.clear();
    engine.place_players_in_field();
    after_offside_time_ = 0;
}

void RefereeSuite::check_player_after_offside(MatchEngine& engine) {
    SimSide offsideside = SimSide::Neutral;
    Vec2 center;
    Vec2 size;
    if (engine.playmode() == PlayMode::OffSideRight) {
        center = Vec2{+kPitchLength / 4.0 + offside_pos_.x / 2.0, 0.0};
        size = Vec2{kPitchLength / 2.0 - offside_pos_.x, kPitchWidth};
        offsideside = SimSide::Right;
    } else if (engine.playmode() == PlayMode::OffSideLeft) {
        center = Vec2{-kPitchLength / 4.0 + offside_pos_.x / 2.0, 0.0};
        size = Vec2{kPitchLength / 2.0 + offside_pos_.x, kPitchWidth};
        offsideside = SimSide::Left;
    } else {
        return;
    }

    const CircleArea c{offside_pos_, 2.5};
    const RectArea fld = RectArea::from_center_size(center, size);
    const double margin = engine.server_params().offside_kick_margin;

    for (auto& p : engine.players()) {
        if (!p.enabled || p.side != offsideside) continue;
        if (c.in_area(p.pos)) {
            p.pos = c.nearest_edge(p.pos);
        }
        if (!fld.in_area(p.pos)) {
            if (engine.playmode() == PlayMode::OffSideRight) {
                p.pos = fld.nearest_v_edge(p.pos) + Vec2{margin, 0.0};
            } else {
                p.pos = fld.nearest_v_edge(p.pos) - Vec2{margin, 0.0};
            }
        }
    }
}

void RefereeSuite::analyse_offside(MatchEngine& engine) {
    if (!engine.server_params().use_offside) return;
    if (is_penalty_shootout(engine.playmode())) return;

    const PlayMode pm = engine.playmode();
    if (pm == PlayMode::BeforeKickOff || pm == PlayMode::KickOffLeft || pm == PlayMode::KickOffRight) {
        if (engine.server_params().forbid_kick_off_offside) {
            place_players_in_their_field(engine);
        }
        return;
    }
    if (pm == PlayMode::OffSideLeft) {
        ++after_offside_time_;
        if (after_offside_time_ > kAfterOffsideWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Left);
        }
        check_player_after_offside(engine);
        if (after_offside_time_ > kAfterOffsideWait) {
            engine.change_play_mode(PlayMode::FreeKickRight);
        }
        return;
    }
    if (pm == PlayMode::OffSideRight) {
        ++after_offside_time_;
        if (after_offside_time_ > kAfterOffsideWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Right);
        }
        check_player_after_offside(engine);
        if (after_offside_time_ > kAfterOffsideWait) {
            engine.change_play_mode(PlayMode::FreeKickLeft);
        }
        return;
    }
    if (pm != PlayMode::PlayOn) {
        offside_candidates_.clear();
    }
}

bool RefereeSuite::is_goal_kick(PlayMode pm) noexcept {
    return pm == PlayMode::GoalKickRight || pm == PlayMode::GoalKickLeft;
}

bool RefereeSuite::is_free_kick(PlayMode pm) noexcept {
    switch (pm) {
        case PlayMode::KickOffRight:
        case PlayMode::KickInRight:
        case PlayMode::FreeKickRight:
        case PlayMode::CornerKickRight:
        case PlayMode::IndFreeKickRight:
        case PlayMode::KickOffLeft:
        case PlayMode::KickInLeft:
        case PlayMode::FreeKickLeft:
        case PlayMode::CornerKickLeft:
        case PlayMode::IndFreeKickLeft:
            return true;
        default:
            return false;
    }
}

void RefereeSuite::call_free_kick_fault(MatchEngine& engine, SimSide side, Vec2 pos) {
    pos = truncate_to_pitch(pos);
    pos = move_out_of_penalty(side, pos);
    engine.clear_ball_catcher();
    if (side == SimSide::Left) {
        engine.place_ball(PlayMode::FreeKickFaultLeft, SimSide::Right, pos);
    } else if (side == SimSide::Right) {
        engine.place_ball(PlayMode::FreeKickFaultRight, SimSide::Left, pos);
    }
    after_fk_fault_time_ = 0;
}

void RefereeSuite::place_players_for_goalkick(MatchEngine& engine) {
    const RectArea p_l = RectArea::from_center_size(
        Vec2{-kPitchLength / 2.0 + kPenaltyAreaLength / 2.0, 0.0},
        Vec2{kPenaltyAreaLength, kPenaltyAreaWidth}
    );
    const RectArea p_r = RectArea::from_center_size(
        Vec2{+kPitchLength / 2.0 - kPenaltyAreaLength / 2.0, 0.0},
        Vec2{kPenaltyAreaLength, kPenaltyAreaWidth}
    );
    const bool is_left = (engine.playmode() == PlayMode::GoalKickLeft);
    const SimSide oppside = is_left ? SimSide::Right : SimSide::Left;
    const RectArea& p_area = is_left ? p_l : p_r;

    for (auto& p : engine.players()) {
        if (!p.enabled || p.side != oppside) continue;
        const double sz = p.size;
        const RectArea expand{p_area.left - sz, p_area.right + sz, p_area.top - sz, p_area.bottom + sz};
        if (expand.in_area(p.pos)) {
            Vec2 new_pos = expand.nearest_edge(p.pos);
            if (new_pos.x * static_cast<int>(oppside) >= kPitchLength / 2.0) {
                new_pos.x = (kPitchLength / 2.0 - kPenaltyAreaLength - sz) * static_cast<int>(oppside);
            }
            p.pos = new_pos;
        }
    }
}

void RefereeSuite::analyse_free_kick(MatchEngine& engine) {
    const PlayMode pm = engine.playmode();
    if (is_penalty_shootout(pm)) return;

    if (pm == PlayMode::FreeKickFaultLeft) {
        ++after_fk_fault_time_;
        if (after_fk_fault_time_ > kAfterFreeKickFaultWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Left);
        }
        if (after_fk_fault_time_ > kAfterFreeKickFaultWait) {
            engine.change_play_mode(PlayMode::FreeKickRight);
        }
        return;
    }
    if (pm == PlayMode::FreeKickFaultRight) {
        ++after_fk_fault_time_;
        if (after_fk_fault_time_ > kAfterFreeKickFaultWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Right);
        }
        if (after_fk_fault_time_ > kAfterFreeKickFaultWait) {
            engine.change_play_mode(PlayMode::FreeKickLeft);
        }
        return;
    }
    if (pm == PlayMode::BackPassLeft || pm == PlayMode::BackPassRight ||
        pm == PlayMode::CatchFaultLeft || pm == PlayMode::CatchFaultRight) {
        return;
    }

    if (is_goal_kick(pm)) {
        place_players_for_goalkick(engine);
        engine.place_players_in_field();
        if (!in_penalty_area(SimSide::Neutral, engine.ball().pos, engine.server_params().ball_size)) {
            engine.change_play_mode(PlayMode::PlayOn);
        } else {
            if (fk_kick_taken_ && engine.server_params().proper_goal_kicks) {
                if (engine.ball().vel.r() < engine.server_params().stopped_ball_vel) {
                    const auto& taker = engine.players()[static_cast<std::size_t>(fk_kick_taker_idx_)];
                    if (fk_goal_kick_count_ >= engine.server_params().max_goal_kicks) {
                        const SimSide opp = (taker.side == SimSide::Left) ? SimSide::Right : SimSide::Left;
                        award_free_kick(engine, opp, engine.ball().pos);
                    } else {
                        award_goal_kick(engine, taker.side, engine.ball().pos);
                    }
                }
            } else {
                if (fk_timer_ > -1) --fk_timer_;
                if (fk_timer_ == 0) award_drop_ball(engine, engine.ball().pos);
            }
        }
        return;
    }

    if (pm != PlayMode::PlayOn && pm != PlayMode::BeforeKickOff && pm != PlayMode::TimeOver &&
        !is_stoppage_playmode(pm)) {
        if (engine.ball().vel.x != 0.0 || engine.ball().vel.y != 0.0) {
            engine.change_play_mode(PlayMode::PlayOn);
        }
    }

    engine.place_players_in_field();

    // Matches upstream FreeKickRef::analyse() verbatim: note AfterGoalLeft/Right and BeforeKickOff
    // are NOT excluded, so clear_players_from_ball(-kick_off_side) runs during AfterGoal too!
    if (pm != PlayMode::PlayOn && pm != PlayMode::TimeOver && !is_goal_kick(pm) &&
        pm != PlayMode::OffSideLeft && pm != PlayMode::OffSideRight &&
        pm != PlayMode::IllegalDefenseLeft && pm != PlayMode::IllegalDefenseRight &&
        pm != PlayMode::FoulChargeLeft && pm != PlayMode::FoulChargeRight &&
        pm != PlayMode::FoulPushLeft && pm != PlayMode::FoulPushRight &&
        pm != PlayMode::BackPassLeft && pm != PlayMode::BackPassRight &&
        pm != PlayMode::FreeKickFaultLeft && pm != PlayMode::FreeKickFaultRight &&
        pm != PlayMode::CatchFaultLeft && pm != PlayMode::CatchFaultRight) {
        const SimSide opp = (engine.kick_off_side() == SimSide::Left)
            ? SimSide::Right
            : (engine.kick_off_side() == SimSide::Right ? SimSide::Left : SimSide::Neutral);
        clear_players_from_ball(engine, opp);
    }

    if (is_free_kick(pm)) {
        if (fk_timer_ > -1) --fk_timer_;
        if (fk_timer_ == 0) award_drop_ball(engine, engine.ball().pos);
    }
}

bool RefereeSuite::is_indirect_free_kick(PlayMode pm) noexcept {
    return pm == PlayMode::IndFreeKickRight || pm == PlayMode::IndFreeKickLeft;
}

bool RefereeSuite::check_goal(MatchEngine& engine) {
    const PlayMode pm = engine.playmode();
    if (pm == PlayMode::AfterGoalLeft || pm == PlayMode::AfterGoalRight || pm == PlayMode::TimeOver) {
        return false;
    }
    if (touch_indirect_mode_) return false;

    const auto& sp = engine.server_params();
    const int catcher = engine.ball_catcher_idx();
    const SimSide catcher_side = (catcher >= 0) ? engine.players()[static_cast<std::size_t>(catcher)].side : SimSide::Neutral;

    if ((catcher < 0 || catcher_side == SimSide::Left) &&
        cross_goal_line(engine, SimSide::Left, touch_prev_ball_pos_) &&
        !is_penalty_shootout(pm)) {
        engine.score(SimSide::Right);
        engine.send_referee_audio("goal_r_" + std::to_string(engine.team_right().point));
        after_goal_time_ = 0;
        engine.place_ball(SimSide::Left, engine.ball().pos);
        if (sp.half_time_cycles() >= 0 && sp.golden_goal &&
            engine.time() >= sp.half_time_cycles() * sp.nr_normal_halfs) {
            engine.change_play_mode(PlayMode::TimeOver);
        } else {
            engine.change_play_mode(PlayMode::AfterGoalRight);
        }
        return true;
    }
    if ((catcher < 0 || catcher_side == SimSide::Right) &&
        cross_goal_line(engine, SimSide::Right, touch_prev_ball_pos_) &&
        !is_penalty_shootout(pm)) {
        engine.score(SimSide::Left);
        engine.send_referee_audio("goal_l_" + std::to_string(engine.team_left().point));
        after_goal_time_ = 0;
        engine.place_ball(SimSide::Right, engine.ball().pos);
        if (sp.half_time_cycles() >= 0 && sp.golden_goal &&
            engine.time() >= sp.half_time_cycles() * sp.nr_normal_halfs) {
            engine.change_play_mode(PlayMode::TimeOver);
        } else {
            engine.change_play_mode(PlayMode::AfterGoalLeft);
        }
        return true;
    }
    return false;
}

void RefereeSuite::analyse_touch(MatchEngine& engine) {
    if (!is_penalty_shootout(engine.playmode())) {
        const PlayMode pm = engine.playmode();
        if (pm == PlayMode::AfterGoalLeft) {
            if (++after_goal_time_ > kAfterGoalWait) {
                engine.place_ball(PlayMode::KickOffRight, SimSide::Right, Vec2{0.0, 0.0});
                place_players_in_their_field(engine);
            }
        } else if (pm == PlayMode::AfterGoalRight) {
            if (++after_goal_time_ > kAfterGoalWait) {
                engine.place_ball(PlayMode::KickOffLeft, SimSide::Left, Vec2{0.0, 0.0});
                place_players_in_their_field(engine);
            }
        } else if (!check_goal(engine)) {
            const PlayMode pm2 = engine.playmode();
            if (pm2 != PlayMode::AfterGoalLeft && pm2 != PlayMode::AfterGoalRight && pm2 != PlayMode::TimeOver) {
                const double bs = engine.server_params().ball_size;
                const Vec2& bpos = engine.ball().pos;
                if (std::fabs(bpos.x) > kPitchLength * 0.5 + bs) {
                    const SimSide side = (touch_last_touched_idx_ >= 0)
                        ? engine.players()[static_cast<std::size_t>(touch_last_touched_idx_)].side
                        : SimSide::Neutral;
                    if (bpos.x > kPitchLength * 0.5 + bs) {
                        if (side == SimSide::Right) {
                            award_corner_kick(engine, SimSide::Left, bpos);
                        } else if (engine.ball_catcher_idx() < 0) {
                            award_goal_kick(engine, SimSide::Right, bpos);
                        }
                    } else if (bpos.x < kPitchLength * 0.5 - bs) {
                        if (side == SimSide::Left) {
                            award_corner_kick(engine, SimSide::Right, bpos);
                        } else if (engine.ball_catcher_idx() < 0) {
                            award_goal_kick(engine, SimSide::Left, bpos);
                        }
                    }
                } else if (std::fabs(bpos.y) > kPitchWidth * 0.5 + bs) {
                    const SimSide side = (touch_last_touched_idx_ >= 0)
                        ? engine.players()[static_cast<std::size_t>(touch_last_touched_idx_)].side
                        : SimSide::Neutral;
                    if (side == SimSide::Neutral) {
                        award_drop_ball(engine, bpos);
                    } else {
                        const SimSide opp = (side == SimSide::Left) ? SimSide::Right : SimSide::Left;
                        award_kick_in(engine, opp, bpos);
                    }
                }
            }
        }
    }
    touch_prev_ball_pos_ = engine.ball().pos;
}

void RefereeSuite::call_back_pass(MatchEngine& engine, SimSide side) {
    Vec2 pos = truncate_to_pitch(engine.ball().pos);
    pos = move_out_of_goal_area(side, pos);
    engine.clear_ball_catcher();
    if (side == SimSide::Left) {
        engine.place_ball(PlayMode::BackPassLeft, SimSide::Right, pos);
    } else {
        engine.place_ball(PlayMode::BackPassRight, SimSide::Left, pos);
    }
    catch_last_back_passer_idx_ = -1;
    after_back_pass_time_ = 0;
}

void RefereeSuite::call_catch_fault(MatchEngine& engine, SimSide side, Vec2 pos) {
    pos = truncate_to_pitch(pos);
    pos = move_out_of_penalty(side, pos);
    engine.clear_ball_catcher();
    if (side == SimSide::Left) {
        engine.place_ball(PlayMode::CatchFaultLeft, SimSide::Right, pos);
    } else if (side == SimSide::Right) {
        engine.place_ball(PlayMode::CatchFaultRight, SimSide::Left, pos);
    }
    after_catch_fault_time_ = 0;
}

void RefereeSuite::analyse_catch(MatchEngine& engine) {
    const PlayMode pm = engine.playmode();
    catch_team_l_touched_ = false;
    catch_team_r_touched_ = false;
    if (is_penalty_shootout(pm)) return;

    if (pm == PlayMode::BackPassLeft) {
        ++after_back_pass_time_;
        if (after_back_pass_time_ > kAfterBackpassWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Left);
        }
        if (after_back_pass_time_ > kAfterBackpassWait) {
            engine.change_play_mode(PlayMode::IndFreeKickRight);
        }
        return;
    }
    if (pm == PlayMode::BackPassRight) {
        ++after_back_pass_time_;
        if (after_back_pass_time_ > kAfterBackpassWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Right);
        }
        if (after_back_pass_time_ > kAfterBackpassWait) {
            engine.change_play_mode(PlayMode::IndFreeKickLeft);
        }
        return;
    }
    if (pm == PlayMode::CatchFaultLeft) {
        ++after_catch_fault_time_;
        if (after_catch_fault_time_ > kAfterCatchFaultWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Left);
        }
        if (after_catch_fault_time_ > kAfterCatchFaultWait) {
            engine.change_play_mode(PlayMode::FreeKickRight);
        }
        return;
    }
    if (pm == PlayMode::CatchFaultRight) {
        ++after_catch_fault_time_;
        if (after_catch_fault_time_ > kAfterCatchFaultWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Right);
        }
        if (after_catch_fault_time_ > kAfterCatchFaultWait) {
            engine.change_play_mode(PlayMode::FreeKickLeft);
        }
        return;
    }

    const int catcher = engine.ball_catcher_idx();
    if (catcher >= 0 &&
        pm != PlayMode::AfterGoalLeft && pm != PlayMode::AfterGoalRight && pm != PlayMode::TimeOver) {
        const auto& c = engine.players()[static_cast<std::size_t>(catcher)];
        if (!in_penalty_area(c.side, engine.ball().pos, engine.server_params().ball_size)) {
            call_catch_fault(engine, c.side, engine.ball().pos);
        }
    }
}

void RefereeSuite::call_foul(MatchEngine& engine, int tackler_idx) {
    const auto& tackler = engine.players()[static_cast<std::size_t>(tackler_idx)];
    Vec2 pos = truncate_to_pitch(tackler.pos);
    pos = move_out_of_goal_area(SimSide::Neutral, pos);
    engine.clear_ball_catcher();
    if (tackler.side == SimSide::Left) {
        pos = move_out_of_penalty(SimSide::Right, pos);
        engine.place_ball(PlayMode::FoulChargeLeft, SimSide::Right, pos);
    } else if (tackler.side == SimSide::Right) {
        pos = move_out_of_penalty(SimSide::Left, pos);
        engine.place_ball(PlayMode::FoulChargeRight, SimSide::Left, pos);
    }
    engine.punish_foul_play(tackler.side, tackler.unum);
    after_foul_time_ = 0;
}

void RefereeSuite::call_yellow_card(MatchEngine& engine, int tackler_idx) {
    call_foul(engine, tackler_idx);
    const auto& tackler = engine.players()[static_cast<std::size_t>(tackler_idx)];
    engine.yellow_card(tackler.side, tackler.unum);
}

void RefereeSuite::call_red_card(MatchEngine& engine, int tackler_idx) {
    call_foul(engine, tackler_idx);
    const auto& tackler = engine.players()[static_cast<std::size_t>(tackler_idx)];
    engine.red_card(tackler.side, tackler.unum);
}

void RefereeSuite::analyse_foul(MatchEngine& engine) {
    const PlayMode pm = engine.playmode();
    if (is_penalty_shootout(pm)) return;
    const double bs = engine.server_params().ball_size;

    if (pm == PlayMode::FoulChargeLeft || pm == PlayMode::FoulPushLeft) {
        ++after_foul_time_;
        if (after_foul_time_ > kAfterFoulWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Left);
        }
        if (after_foul_time_ > kAfterFoulWait) {
            if (in_penalty_area(SimSide::Left, engine.ball().pos, bs)) {
                engine.change_play_mode(PlayMode::IndFreeKickRight);
            } else {
                engine.change_play_mode(PlayMode::FreeKickRight);
            }
        }
        return;
    }
    if (pm == PlayMode::FoulChargeRight || pm == PlayMode::FoulPushRight) {
        ++after_foul_time_;
        if (after_foul_time_ > kAfterFoulWait - kClearPlayerTime) {
            clear_players_from_ball(engine, SimSide::Right);
        }
        if (after_foul_time_ > kAfterFoulWait) {
            if (in_penalty_area(SimSide::Right, engine.ball().pos, bs)) {
                engine.change_play_mode(PlayMode::IndFreeKickLeft);
            } else {
                engine.change_play_mode(PlayMode::FreeKickLeft);
            }
        }
        return;
    }
}

} // namespace lisan_al_gaib::sim
