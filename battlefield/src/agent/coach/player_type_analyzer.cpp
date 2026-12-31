#include "lisan_al_gaib/agent/coach_context.hpp"

#include <algorithm>
#include <cmath>

namespace lisan_al_gaib::agent {

void CoachPlayerTypeAnalyzer::Data::set_default_type(int player_types) {
    invalid_flags.assign(static_cast<std::size_t>(std::max(0, player_types)), 0);
    type = kHeteroDefault;
}

void CoachPlayerTypeAnalyzer::Data::set_unknown_type(int player_types) {
    invalid_flags.assign(static_cast<std::size_t>(std::max(0, player_types)), 0);
    type = kHeteroUnknown;
}

void CoachPlayerTypeAnalyzer::reset_all(int player_types) {
    updated_time_.assign(-1, 0);
    playmode_id_ = 1; // PM_BeforeKickOff
    prev_ball_ = CoachBallObject{};
    for (int i = 0; i < 11; ++i) {
        teammate_data_[static_cast<std::size_t>(i)] = Data{};
        teammate_data_[static_cast<std::size_t>(i)].set_default_type(player_types);
        opponent_data_[static_cast<std::size_t>(i)] = Data{};
        opponent_data_[static_cast<std::size_t>(i)].set_default_type(player_types);
    }
    opponent_type_used_count_.assign(static_cast<std::size_t>(std::max(0, player_types)), 0);
    max_kickable_area2_ = -1.0;
}

void CoachPlayerTypeAnalyzer::reset_opponent(int unum, int player_types) {
    if (unum < 1 || 11 < unum) return;
    opponent_data_[static_cast<std::size_t>(unum - 1)].set_unknown_type(player_types);
}

void CoachPlayerTypeAnalyzer::update(
    const CoachWorldState& state,
    const AgentGameMode& game_mode,
    SideId our_side,
    int client_version,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    if (updated_time_ == state.time) {
        return;
    }

    const std::size_t max_types = static_cast<std::size_t>(pp.player_types);
    for (int i = 0; i < 11; ++i) {
        if (teammate_data_[static_cast<std::size_t>(i)].invalid_flags.size() != max_types) {
            teammate_data_[static_cast<std::size_t>(i)].invalid_flags.resize(max_types, 0);
        }
        if (opponent_data_[static_cast<std::size_t>(i)].invalid_flags.size() != max_types) {
            opponent_data_[static_cast<std::size_t>(i)].invalid_flags.resize(max_types, 0);
        }
    }

    if (opponent_type_used_count_.size() != max_types) {
        opponent_type_used_count_.resize(max_types, 0);
    }

    if (updated_time_.cycle != state.time.cycle - 1
        && updated_time_.stopped != state.time.stopped - 1) {
        updated_time_ = state.time;
        update_last_data(state);
        return;
    }

    updated_time_ = state.time;

    const int pm = game_mode.server_play_mode_id();
    if (playmode_id_ != pm) {
        playmode_id_ = pm;
        update_last_data(state);
        return;
    }

    switch (game_mode.type()) {
        case AgentGameMode::Type::PlayOn:
        case AgentGameMode::Type::KickIn_:
        case AgentGameMode::Type::FreeKick_:
        case AgentGameMode::Type::CornerKick_:
        case AgentGameMode::Type::GoalKick_:
            break;
        default:
            update_last_data(state);
            return;
    }

    analyze(state, game_mode, our_side, client_version, sp, pp, pts);
    update_last_data(state);
}

void CoachPlayerTypeAnalyzer::update_last_data(const CoachWorldState& state) {
    prev_ball_ = state.ball;

    for (const CoachPlayerObject* p : state.teammates) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = teammate_data_[static_cast<std::size_t>(p->unum - 1)];
        data.pos = p->pos;
        data.vel = p->vel;
        data.body = p->body.degree();
    }

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];
        data.pos = p->pos;
        data.vel = p->vel;
        data.body = p->body.degree();
    }
}

void CoachPlayerTypeAnalyzer::analyze(
    const CoachWorldState& state,
    const AgentGameMode& game_mode,
    SideId our_side,
    int client_version,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    check_turn(state);
    check_tackle(state);
    check_referee(state, game_mode, our_side, sp);
    check_collisions(state, sp);
    check_kick(state, client_version, sp, pp, pts);
    check_player_decay(state, sp, pp, pts);
    check_player_speed_max(state, sp, pp, pts);
    check_turn_moment(state, sp, pp, pts);

    const int max_types = pp.player_types;

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;

        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];
        if (data.type == kHeteroDefault) continue;
        if (data.type != kHeteroUnknown) continue;
        if (data.maybe_referee) continue;

        int invalid_count = 0;
        for (int t = 0; t < max_types; ++t) {
            if (data.invalid_flags[static_cast<std::size_t>(t)] != 0) {
                ++invalid_count;
            }
        }

        if (invalid_count == max_types) {
            data.set_unknown_type(max_types);
        } else if (invalid_count == max_types - 1) {
            for (int t = 0; t < max_types; ++t) {
                if (data.invalid_flags[static_cast<std::size_t>(t)] == 0) {
                    data.type = t;
                    opponent_type_used_count_[static_cast<std::size_t>(t)] += 1;
                    if (opponent_type_used_count_[static_cast<std::size_t>(t)] >= pp.pt_max) {
                        for (int i = 0; i < 11; ++i) {
                            if (opponent_data_[static_cast<std::size_t>(i)].type == kHeteroUnknown) {
                                opponent_data_[static_cast<std::size_t>(i)].invalid_flags[static_cast<std::size_t>(t)] = 1;
                            }
                        }
                    }
                    break;
                }
            }
        }
    }
}

void CoachPlayerTypeAnalyzer::check_turn(const CoachWorldState& state) {
    for (int i = 0; i < 11; ++i) {
        teammate_data_[static_cast<std::size_t>(i)].turned = false;
        teammate_data_[static_cast<std::size_t>(i)].rotation = 0.0;
        opponent_data_[static_cast<std::size_t>(i)].turned = false;
        opponent_data_[static_cast<std::size_t>(i)].rotation = 0.0;
    }

    for (const CoachPlayerObject* t : state.teammates) {
        if (!t || t->unum < 1 || 11 < t->unum) continue;
        Data& data = teammate_data_[static_cast<std::size_t>(t->unum - 1)];
        if (data.body != -360.0) {
            data.rotation = rcsc::AngleDeg::normalize_angle(data.body - t->body.degree());
            if (std::fabs(data.rotation) > 0.5) {
                data.turned = true;
            }
        }
    }

    for (const CoachPlayerObject* o : state.opponents) {
        if (!o || o->unum < 1 || 11 < o->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(o->unum - 1)];
        if (data.body != -360.0) {
            data.rotation = rcsc::AngleDeg::normalize_angle(data.body - o->body.degree());
            if (std::fabs(data.rotation) > 0.5) {
                data.turned = true;
            }
        }
    }
}

void CoachPlayerTypeAnalyzer::check_tackle(const CoachWorldState& state) {
    for (int i = 0; i < 11; ++i) {
        teammate_data_[static_cast<std::size_t>(i)].tackling = false;
        opponent_data_[static_cast<std::size_t>(i)].tackling = false;
    }
    for (const CoachPlayerObject* p : state.teammates) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        teammate_data_[static_cast<std::size_t>(p->unum - 1)].tackling = p->is_tackling();
    }
    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        opponent_data_[static_cast<std::size_t>(p->unum - 1)].tackling = p->is_tackling();
    }
}

void CoachPlayerTypeAnalyzer::check_referee(
    const CoachWorldState& state,
    const AgentGameMode& game_mode,
    SideId our_side,
    const AgentServerParams& sp
) {
    for (int i = 0; i < 11; ++i) {
        opponent_data_[static_cast<std::size_t>(i)].maybe_referee = false;
    }

    const double penalty_x = sp.pitch_half_length() - sp.penalty_area_length() - 2.0;
    const double penalty_y = sp.penalty_area_width() * 0.5 + 2.0;
    const bool our_set_play = game_mode.is_our_set_play(our_side);

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];

        if (our_set_play) {
            if (p->pos.dist2(state.ball.pos) < 12.0 * 12.0
                || (game_mode.type() == AgentGameMode::Type::GoalKick_
                    && p->pos.absX() > penalty_x
                    && p->pos.absY() < penalty_y)) {
                data.maybe_referee = true;
            }
        }

        if (p->pos.absX() > sp.pitch_half_length() + 3.0
            || p->pos.absY() > sp.pitch_half_width() + 3.0) {
            data.maybe_referee = true;
        }
    }
}

void CoachPlayerTypeAnalyzer::check_collisions(
    const CoachWorldState& state,
    const AgentServerParams& sp
) {
    for (int i = 0; i < 11; ++i) {
        opponent_data_[static_cast<std::size_t>(i)].maybe_collide = false;
    }

    const double ball_collide_dist2 = std::pow(sp.player_size + sp.ball_size + 0.001, 2);
    const double player_collide_dist2 = std::pow(sp.player_size * 2.0 + 0.001, 2);
    const rcsc::Vector2D pole_pos(
        sp.pitch_half_length() - sp.goal_post_radius(),
        sp.goal_half_width() + sp.goal_post_radius()
    );
    const double pole_collide_dist2 = std::pow(sp.player_size + sp.goal_post_radius() + 2.0, 2);

    const auto& opponents = state.opponents;
    for (const CoachPlayerObject* p : opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        if (p->pos.dist2(state.ball.pos) < ball_collide_dist2) {
            opponent_data_[static_cast<std::size_t>(p->unum - 1)].maybe_collide = true;
        }
    }

    for (auto p = opponents.begin(), o_end = opponents.end(); p != o_end; ++p) {
        if (!*p || (*p)->unum < 1 || 11 < (*p)->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>((*p)->unum - 1)];
        for (auto pp = p + 1; pp != o_end; ++pp) {
            if (!*pp || (*pp)->unum == (*p)->unum) continue;
            if ((*pp)->pos.dist2((*p)->pos) < player_collide_dist2) {
                data.maybe_collide = true;
                if (1 <= (*pp)->unum && (*pp)->unum <= 11) {
                    opponent_data_[static_cast<std::size_t>((*pp)->unum - 1)].maybe_collide = true;
                }
            }
        }
    }

    for (const CoachPlayerObject* o : opponents) {
        if (!o || o->unum < 1 || 11 < o->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(o->unum - 1)];
        if (data.maybe_collide) continue;
        for (const CoachPlayerObject* t : state.teammates) {
            if (t && t->pos.dist2(o->pos) < player_collide_dist2) {
                data.maybe_collide = true;
                break;
            }
        }
    }

    for (const CoachPlayerObject* o : opponents) {
        if (!o || o->unum < 1 || 11 < o->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(o->unum - 1)];
        if (data.maybe_collide) continue;
        const rcsc::Vector2D abs_pos(o->pos.absX(), o->pos.absY());
        if (abs_pos.dist2(pole_pos) < pole_collide_dist2) {
            data.maybe_collide = true;
        }
    }
}

void CoachPlayerTypeAnalyzer::check_kick(
    const CoachWorldState& state,
    int client_version,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    for (int i = 0; i < 11; ++i) {
        opponent_data_[static_cast<std::size_t>(i)].kicked = false;
        teammate_data_[static_cast<std::size_t>(i)].kicked = false;
        opponent_data_[static_cast<std::size_t>(i)].maybe_kick = false;
        teammate_data_[static_cast<std::size_t>(i)].maybe_kick = false;
    }

    const int max_types = pp.player_types;
    if (max_kickable_area2_ < 0.0) {
        for (int t = 0; t < max_types; ++t) {
            const AgentPlayerType* pt = pts.get(t);
            if (!pt) continue;
            const double k2 = std::pow(pt->kickable_area, 2);
            if (k2 > max_kickable_area2_) {
                max_kickable_area2_ = k2;
            }
        }
    }

    bool ball_kicked = false;
    const rcsc::Vector2D new_ball_pos = prev_ball_.pos + prev_ball_.vel;
    const rcsc::Vector2D new_ball_vel = prev_ball_.vel * sp.ball_decay;
    const double rand_max = prev_ball_.vel.r() * sp.ball_rand;

    if (std::fabs(state.ball.pos.x - new_ball_pos.x) > rand_max
        || std::fabs(state.ball.pos.y - new_ball_pos.y) > rand_max) {
        ball_kicked = true;
    }
    if (std::fabs(state.ball.vel.x - new_ball_vel.x) > sp.ball_decay * rand_max
        || std::fabs(state.ball.vel.y - new_ball_vel.y) > sp.ball_decay * rand_max) {
        ball_kicked = true;
    }

    int count = 0;
    int kicker_idx = -1;

    if (client_version >= 13) {
        for (const CoachPlayerObject* p : state.teammates) {
            if (!p || p->unum < 1 || 11 < p->unum) continue;
            Data& data = teammate_data_[static_cast<std::size_t>(p->unum - 1)];
            data.kicked = data.maybe_kick = p->kicking;
            if (p->kicking) ++count;
        }
        for (const CoachPlayerObject* p : state.opponents) {
            if (!p || p->unum < 1 || 11 < p->unum) continue;
            Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];
            data.kicked = data.maybe_kick = p->kicking;
            if (p->kicking) {
                ++count;
                kicker_idx = p->unum - 1;
            }
        }
    } else {
        for (int i = 0; i < 11; ++i) {
            auto& td = teammate_data_[static_cast<std::size_t>(i)];
            if (!td.turned && !td.tackling && td.pos.isValid()) {
                if (prev_ball_.pos.dist2(td.pos) < max_kickable_area2_) {
                    td.maybe_kick = true;
                    ++count;
                }
            }
            auto& od = opponent_data_[static_cast<std::size_t>(i)];
            if (!od.turned && !od.tackling && od.pos.isValid()) {
                if (prev_ball_.pos.dist2(od.pos) < max_kickable_area2_) {
                    od.maybe_kick = true;
                    ++count;
                    kicker_idx = i;
                }
            }
        }
    }

    if (!ball_kicked) return;

    if (count == 1 && kicker_idx != -1) {
        Data& data = opponent_data_[static_cast<std::size_t>(kicker_idx)];
        if (!data.maybe_collide) {
            const double ball_dist = prev_ball_.pos.dist(data.pos);
            for (int t = 0; t < max_types; ++t) {
                if (data.invalid_flags[static_cast<std::size_t>(t)] != 0) continue;
                const AgentPlayerType* pt = pts.get(t);
                if (!pt) continue;
                if (ball_dist > pt->kickable_area + 0.001) {
                    data.invalid_flags[static_cast<std::size_t>(t)] = 1;
                }
            }
        }
    }
}

void CoachPlayerTypeAnalyzer::check_player_decay(
    const CoachWorldState& state,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    const int max_types = pp.player_types;

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];

        if (0.5 < std::fabs(data.rotation) && std::fabs(data.rotation) < 100.0) {
            continue;
        }
        if (data.maybe_collide) continue;
        if (data.maybe_referee) continue;
        if (!data.turned && !data.kicked && !data.tackling) continue;
        if (!data.pos.isValid()) continue;
        if (data.pos.dist2(p->pos) < 0.0001) continue;

        const double rand_max = data.vel.r() * sp.player_rand;
        if (rand_max < 0.00001) continue;

        for (int t = 0; t < max_types; ++t) {
            if (data.invalid_flags[static_cast<std::size_t>(t)] != 0) continue;
            const AgentPlayerType* pt = pts.get(t);
            if (!pt) continue;

            const rcsc::Vector2D noise_vec = (p->vel - data.vel * pt->player_decay) / pt->player_decay;
            const double noise_magnitude = noise_vec.r();
            if (noise_magnitude > rand_max + 1.0e-10) {
                data.invalid_flags[static_cast<std::size_t>(t)] = 1;
            }
        }
    }
}

void CoachPlayerTypeAnalyzer::check_player_speed_max(
    const CoachWorldState& state,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    const int max_types = pp.player_types;

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];

        if (data.turned) continue;
        if (data.kicked) continue;
        if (data.maybe_referee) continue;
        if (data.tackling) continue;
        if (data.maybe_collide) continue;
        if (!data.pos.isValid()) continue;

        const rcsc::Vector2D last_move(p->pos.x - data.pos.x, p->pos.y - data.pos.y);
        const double last_move_dist = last_move.r();
        const rcsc::Vector2D last_accel = last_move - data.vel;
        const double last_accel_r = last_accel.r();
        const double current_speed = p->vel.r();

        for (int t = 0; t < max_types; ++t) {
            if (data.invalid_flags[static_cast<std::size_t>(t)] != 0) continue;
            const AgentPlayerType* ptype = pts.get(t);
            if (!ptype) continue;

            const double max_accel = sp.max_dash_power * ptype->dash_rate(ptype->effort_max);
            const double last_max_noise = (current_speed / ptype->player_decay
                                           * sp.player_rand
                                           / (1.0 + sp.player_rand));

            if (last_accel_r > max_accel + last_max_noise + 1.0e-10) {
                data.invalid_flags[static_cast<std::size_t>(t)] = 1;
                continue;
            }

            double max_move = ptype->real_speed_max * (1.0 + sp.player_rand);
            max_move *= ptype->player_decay;
            max_move += sp.max_dash_power * ptype->dash_rate(ptype->effort_max);
            max_move *= (1.0 + sp.player_rand);

            if (last_move_dist > max_move) {
                data.invalid_flags[static_cast<std::size_t>(t)] = 1;
            }
        }
    }
}

void CoachPlayerTypeAnalyzer::check_turn_moment(
    const CoachWorldState& state,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    const int max_types = pp.player_types;
    const double max_moment = std::max(std::fabs(sp.min_moment), std::fabs(sp.max_moment));

    for (const CoachPlayerObject* p : state.opponents) {
        if (!p || p->unum < 1 || 11 < p->unum) continue;
        Data& data = opponent_data_[static_cast<std::size_t>(p->unum - 1)];
        if (!data.turned) continue;

        const double player_speed = data.vel.r();
        const double turn_angle = (p->body - data.body).abs();

        for (int t = 0; t < max_types; ++t) {
            if (data.invalid_flags[static_cast<std::size_t>(t)] != 0) continue;
            const AgentPlayerType* ptype = pts.get(t);
            if (!ptype) continue;

            const double max_turn = max_moment / (1.0 + ptype->inertia_moment * player_speed);
            if (turn_angle > max_turn * (1.0 + sp.player_rand) + 1.0001) {
                data.invalid_flags[static_cast<std::size_t>(t)] = 1;
            }
        }
    }
}

} // namespace lisan_al_gaib::agent
