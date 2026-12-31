#include "lisan_al_gaib/sim/sensors.hpp"

#include "lisan_al_gaib/sim/match_engine.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace lisan_al_gaib::sim {

namespace {

bool decide(MatchRng& rng, double prob) {
    if (prob >= 1.0) return true;
    if (prob <= 0.0) return false;
    std::bernoulli_distribution dist(prob);
    return dist(rng.engine());
}

double calc_quant_dist_impl(double actual_dist, double focus_dist, double qstep) {
    const double quant_dist = std::exp(quantize(std::log(actual_dist + kEps), qstep));
    const double quant_focus_dist = std::exp(quantize(std::log(focus_dist + kEps), qstep));
    const double observed_dist = std::max(
        0.0,
        actual_dist - ((focus_dist - quant_focus_dist) + (actual_dist - quant_dist)) / 2.0
    );
    return quantize(observed_dist, 0.1);
}

void calc_quant_vel(
    const PlayerState& self,
    const Vec2& obj_vel,
    const Vec2& obj_pos,
    double actual_dist,
    double noisy_dist,
    double& dist_chg,
    double& dir_chg
) {
    if (actual_dist != 0.0) {
        const Vec2 vtmp = obj_vel - self.vel;
        const Vec2 etmp = (obj_pos - self.pos) / actual_dist;

        dist_chg = vtmp.x * etmp.x + vtmp.y * etmp.y;
        dir_chg = vtmp.y * etmp.x - vtmp.x * etmp.y;
        dir_chg /= actual_dist;
        dir_chg *= kRad2Deg;

        dir_chg = (dir_chg == 0.0) ? 0.0 : quantize(dir_chg, self.dir_qstep);
        dist_chg = noisy_dist * quantize(dist_chg / actual_dist, 0.02);
    } else {
        dir_chg = 0.0;
        dist_chg = 0.0;
    }
}

double calc_rad_dir(const PlayerState& self, const Vec2& target) {
    return normalize_angle(self.angle_from_body(target) - self.angle_neck_committed);
}

int calc_deg_dir(double rad_dir) {
    return rad2ideg_round(rad_dir);
}

double calc_line_rad_dir(const PlayerState& self, double line_normal) {
    return normalize_angle(line_normal - self.angle_body_committed - self.angle_neck_committed);
}

int calc_line_dir(double sight_2_line_ang) {
    if (sight_2_line_ang > 0.0) {
        return calc_deg_dir(sight_2_line_ang - kPi * 0.5);
    }
    return calc_deg_dir(sight_2_line_ang + kPi * 0.5);
}

double calc_line_dist(double sight_2_line_ang, double player_2_line, double qstep) {
    return quantize(
        std::exp(quantize(std::log(std::fabs(player_2_line / std::cos(sight_2_line_ang)) + kEps), qstep)),
        0.1
    );
}

int calc_body_dir(const PlayerState& self, const PlayerState& target) {
    return rad2ideg_round(normalize_angle(
        target.angle_body_committed - self.angle_body_committed - self.angle_neck_committed
    ));
}

int calc_head_dir(const PlayerState& self, const PlayerState& target) {
    return rad2ideg_round(normalize_angle(
        target.angle_neck_committed + target.angle_body_committed -
        self.angle_body_committed - self.angle_neck_committed
    ));
}

int calc_point_dir_player(const PlayerState& self, const PlayerState& target) {
    const auto [dist, dir_rad] = target.arm.get_rel_target(target.pos, 0.0);
    (void)dist;
    return rad2ideg_round(normalize_angle(
        dir_rad - self.angle_body_committed - self.angle_neck_committed
    ));
}

int calc_point_dir_coach(const PlayerState& target) {
    const auto [dist, dir_rad] = target.arm.get_rel_target(target.pos, 0.0);
    (void)dist;
    return rad2ideg_round(normalize_angle(dir_rad));
}

} // namespace

protocol::ObsSenseBody build_sense_body(const MatchEngine& engine, const PlayerState& self) {
    protocol::ObsSenseBody sb;
    sb.time = engine.time();
    sb.view_quality = self.high_quality ? protocol::ViewQuality::High : protocol::ViewQuality::Low;
    sb.view_width = self.view_width;

    sb.stamina = round_wire_f64(self.stamina);
    sb.effort = round_wire_f64(self.effort);
    sb.stamina_capacity = round_wire_f64(self.stamina_capacity);

    const double mag = quantize(self.vel.r(), 0.01);
    const int head = rad2ideg(normalize_angle(
        self.vel.th() - self.angle_body_committed - self.angle_neck_committed
    ));
    sb.speed_mag = round_wire_f64(mag);
    sb.speed_dir = static_cast<double>(head);
    sb.head_angle = static_cast<double>(rad2ideg(self.angle_neck_committed));

    sb.kick_count = self.kick_count;
    sb.dash_count = self.dash_count;
    sb.turn_count = self.turn_count;
    sb.say_count = self.say_count;
    sb.turn_neck_count = self.turn_neck_count;
    sb.catch_count = self.catch_count;
    sb.move_count = self.move_count;
    sb.change_view_count = self.change_view_count;

    sb.arm_movable = static_cast<std::uint32_t>(self.arm.cycles_till_movable());
    sb.arm_expires = static_cast<std::uint32_t>(self.arm.cycles_till_expiry());
    const auto [arm_dist, arm_dir_rad] = self.arm.get_rel_target(
        self.pos, self.angle_body_committed + self.angle_neck_committed
    );
    sb.arm_target_dist = round_wire_f64(quantize(arm_dist, 0.1));
    sb.arm_target_dir = static_cast<double>(rad2ideg_round(normalize_angle(arm_dir_rad)));
    sb.arm_count = self.arm.count;

    if (self.focus_target_idx < 0) {
        sb.focus_target_side = protocol::FocusSide::None;
        sb.focus_target_unum = 0;
    } else {
        const auto& ft = engine.players()[static_cast<std::size_t>(self.focus_target_idx)];
        sb.focus_target_side = (ft.side == SimSide::Left) ? protocol::FocusSide::Left : protocol::FocusSide::Right;
        sb.focus_target_unum = static_cast<std::uint8_t>(ft.unum);
    }
    sb.focus_count = self.attentionto_count;

    sb.tackle_expires = static_cast<std::uint32_t>(self.tackle_cycles);
    sb.tackle_count = self.tackle_count;

    std::uint8_t cmask = 0;
    if (self.ball_collide) cmask |= (1U << 0);
    if (self.player_collide) cmask |= (1U << 1);
    if (self.post_collide) cmask |= (1U << 2);
    sb.collision_mask = cmask;

    sb.foul_charged = static_cast<std::uint32_t>(self.foul_cycles);
    if (self.has_red_card()) sb.foul_card = protocol::FoulCard::Red;
    else if (self.has_yellow_card()) sb.foul_card = protocol::FoulCard::Yellow;
    else sb.foul_card = protocol::FoulCard::None;

    sb.focus_point = protocol::ObsSenseBody::FocusPoint{
        round_wire_f64(self.focus_dist),
        round_wire_f64(rad2deg(self.focus_dir))
    };
    sb.change_focus_count = self.change_focus_count;

    return sb;
}

protocol::ObsSee build_visual_see(MatchEngine& engine, PlayerState& self) {
    // VisualSenderPlayerV18::updateCache()
    self.cached_focus_point = self.focus_point();

    protocol::ObsSee see;
    see.time = engine.time();
    const HeteroPlayer& pt = *self.player_type;
    const double half_view = self.visible_angle * 0.5;

    // 1. Flags & Goals (exact 55 landmarks in Field::landmarks order)
    for (const auto& lm : engine.field().landmarks) {
        if (lm.version > self.version) continue;
        const double ang = calc_rad_dir(self, lm.pos);
        const double actual_dist = self.pos.distance(lm.pos);
        const double focus_dist = lm.pos.distance(self.cached_focus_point);
        const protocol::SeeObjClass cls = lm.is_goal ? protocol::SeeObjClass::Goal : protocol::SeeObjClass::Flag;

        if (self.high_quality) {
            const double noisy_dist = calc_quant_dist_impl(actual_dist, focus_dist, self.land_dist_qstep);
            if (std::fabs(ang) < half_view && actual_dist < pt.flag_max_observation_length) {
                const double prob = (noisy_dist - pt.land_vel_far_length) /
                                    (pt.land_vel_too_far_length - pt.land_vel_far_length);
                protocol::SeeObject obj;
                obj.obj_class = cls;
                obj.name = lm.name;
                obj.dist = round_wire_f64(noisy_dist);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                if (!decide(engine.rng(), prob)) {
                    double dc = 0.0, dirc = 0.0;
                    calc_quant_vel(self, Vec2{}, lm.pos, actual_dist, noisy_dist, dc, dirc);
                    obj.vel_chg = protocol::SeeObject::VelChange{round_wire_f64(dc), round_wire_f64(dirc)};
                }
                see.objects.push_back(std::move(obj));
            } else if (actual_dist <= self.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = cls;
                obj.obj_flags = (1U << 0); // behind/uppercase (F / G)
                obj.dist = round_wire_f64(noisy_dist);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        } else {
            if (std::fabs(ang) < half_view && actual_dist < pt.flag_max_observation_length) {
                protocol::SeeObject obj;
                obj.obj_class = cls;
                obj.name = lm.name;
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            } else if (actual_dist <= self.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = cls;
                obj.obj_flags = (1U << 0);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        }
    }

    // 2. Ball
    {
        const auto& ball = engine.ball();
        const double ang = calc_rad_dir(self, ball.pos);
        const double actual_dist = self.pos.distance(ball.pos);
        const double focus_dist = ball.pos.distance(self.cached_focus_point);

        if (self.high_quality) {
            const double noisy_dist = calc_quant_dist_impl(actual_dist, focus_dist, self.dist_qstep);
            if (std::fabs(ang) < half_view && actual_dist < pt.ball_max_observation_length) {
                const double prob = (noisy_dist - pt.ball_vel_far_length) /
                                    (pt.ball_vel_too_far_length - pt.ball_vel_far_length);
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Ball;
                obj.dist = round_wire_f64(noisy_dist);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                if (!decide(engine.rng(), prob)) {
                    double dc = 0.0, dirc = 0.0;
                    calc_quant_vel(self, ball.vel, ball.pos, actual_dist, noisy_dist, dc, dirc);
                    obj.vel_chg = protocol::SeeObject::VelChange{round_wire_f64(dc), round_wire_f64(dirc)};
                }
                see.objects.push_back(std::move(obj));
            } else if (actual_dist <= self.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Ball;
                obj.obj_flags = (1U << 0); // uppercase (B)
                obj.dist = round_wire_f64(noisy_dist);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        } else {
            if (std::fabs(ang) < half_view && actual_dist < pt.ball_max_observation_length) {
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Ball;
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            } else if (actual_dist <= self.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Ball;
                obj.obj_flags = (1U << 0);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        }
    }

    // 3. Players (canonical order L01..L11, R01..R11, skipping self)
    for (const auto& other : engine.players()) {
        if (&other == &self || !other.enabled) continue;
        const double ang = calc_rad_dir(self, other.pos);
        const double actual_dist = self.pos.distance(other.pos);
        const double focus_dist = other.pos.distance(self.cached_focus_point);
        const std::string& team_name = engine.team(other.side).name;

        if (self.high_quality) {
            const double noisy_dist = calc_quant_dist_impl(actual_dist, focus_dist, self.dist_qstep);
            if (std::fabs(ang) < half_view && actual_dist < pt.player_max_observation_length) {
                const double no_team_prob = (noisy_dist - pt.team_far_length) /
                                            (pt.team_too_far_length - pt.team_far_length);
                if (decide(engine.rng(), no_team_prob)) {
                    // (p) dist dir — no team, no unum, no tackle/kick/pointto
                    protocol::SeeObject obj;
                    obj.obj_class = protocol::SeeObjClass::Player;
                    obj.dist = round_wire_f64(noisy_dist);
                    obj.dir = static_cast<double>(calc_deg_dir(ang));
                    see.objects.push_back(std::move(obj));
                } else {
                    const double no_unum_prob = (noisy_dist - pt.unum_far_length) /
                                                (pt.unum_too_far_length - pt.unum_far_length);
                    if (decide(engine.rng(), no_unum_prob)) {
                        // (p "team") dist dir [point_dir] [t|k] (no goalie flag when unum hidden!)
                        protocol::SeeObject obj;
                        obj.obj_class = protocol::SeeObjClass::Player;
                        std::uint8_t flags = 0;
                        if (other.is_tackling()) flags |= (1U << 2);
                        else if (other.is_kicking()) flags |= (1U << 3);
                        obj.obj_flags = flags;
                        obj.name = team_name;
                        obj.dist = round_wire_f64(noisy_dist);
                        obj.dir = static_cast<double>(calc_deg_dir(ang));
                        if (other.arm.is_pointing()) {
                            obj.point_dir = static_cast<double>(calc_point_dir_player(self, other));
                        }
                        see.objects.push_back(std::move(obj));
                    } else {
                        // Full player info: (p "team" unum [goalie]) dist dir dist_chg dir_chg body head [point_dir] [t|k]
                        double dc = 0.0, dirc = 0.0;
                        calc_quant_vel(self, other.vel, other.pos, actual_dist, noisy_dist, dc, dirc);
                        protocol::SeeObject obj;
                        obj.obj_class = protocol::SeeObjClass::Player;
                        // In SerializerPlayerStdv13: if tackling -> 't', else if kicking -> 'k'
                        std::uint8_t flags = 0;
                        if (other.goalie) flags |= (1U << 1);
                        if (other.is_tackling()) flags |= (1U << 2);
                        else if (other.is_kicking()) flags |= (1U << 3);
                        obj.obj_flags = flags;
                        obj.name = team_name;
                        obj.unum = static_cast<std::uint8_t>(other.unum);
                        obj.dist = round_wire_f64(noisy_dist);
                        obj.dir = static_cast<double>(calc_deg_dir(ang));
                        obj.vel_chg = protocol::SeeObject::VelChange{round_wire_f64(dc), round_wire_f64(dirc)};
                        obj.facing = protocol::SeeObject::Facing{
                            static_cast<double>(calc_body_dir(self, other)),
                            static_cast<double>(calc_head_dir(self, other))
                        };
                        if (other.arm.is_pointing()) {
                            obj.point_dir = static_cast<double>(calc_point_dir_player(self, other));
                        }
                        see.objects.push_back(std::move(obj));
                    }
                }
            } else if (actual_dist <= other.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Player;
                obj.obj_flags = (1U << 0); // uppercase (P)
                obj.dist = round_wire_f64(noisy_dist);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        } else {
            if (std::fabs(ang) < half_view && actual_dist < pt.player_max_observation_length) {
                const double no_team_prob = (actual_dist - pt.team_far_length) /
                                            (pt.team_too_far_length - pt.team_far_length);
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Player;
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                if (!decide(engine.rng(), no_team_prob)) {
                    obj.name = team_name;
                    const double no_unum_prob = (actual_dist - pt.unum_far_length) /
                                                (pt.unum_too_far_length - pt.unum_far_length);
                    if (!decide(engine.rng(), no_unum_prob)) {
                        obj.unum = static_cast<std::uint8_t>(other.unum);
                        if (other.goalie) obj.obj_flags |= (1U << 1);
                    }
                }
                see.objects.push_back(std::move(obj));
            } else if (actual_dist <= self.visible_distance) {
                protocol::SeeObject obj;
                obj.obj_class = protocol::SeeObjClass::Player;
                obj.obj_flags = (1U << 0);
                obj.dir = static_cast<double>(calc_deg_dir(ang));
                see.objects.push_back(std::move(obj));
            }
        }
    }

    // 4. Lines (l, r, t, b)
    {
        int line_count = 0;
        const int max_lines = (std::fabs(self.pos.x) < kPitchLength * 0.5 &&
                               std::fabs(self.pos.y) < kPitchWidth * 0.5) ? 1 : 2;
        for (const auto& line : engine.field().lines) {
            if (line_count >= max_lines) break;

            double line_normal = 0.0;
            double player_2_line = 0.0;
            double line_start = 0.0;
            double line_stop = 0.0;
            bool vert = false;

            if (line.coord == -kPitchLength * 0.5) {
                line_normal = (self.pos.x < line.coord) ? 0.0 : kPi;
                player_2_line = line.coord - self.pos.x;
                line_start = -kPitchWidth * 0.5;
                line_stop = kPitchWidth * 0.5;
                vert = true;
            } else if (line.coord == kPitchLength * 0.5) {
                line_normal = (self.pos.x > line.coord) ? kPi : 0.0;
                player_2_line = line.coord - self.pos.x;
                line_start = -kPitchWidth * 0.5;
                line_stop = kPitchWidth * 0.5;
                vert = true;
            } else if (line.coord == -kPitchWidth * 0.5) {
                line_normal = (self.pos.y < line.coord) ? (kPi * 0.5) : (-kPi * 0.5);
                player_2_line = line.coord - self.pos.y;
                line_start = -kPitchLength * 0.5;
                line_stop = kPitchLength * 0.5;
                vert = false;
            } else {
                line_normal = (self.pos.y > line.coord) ? (-kPi * 0.5) : (kPi * 0.5);
                player_2_line = line.coord - self.pos.y;
                line_start = -kPitchLength * 0.5;
                line_stop = kPitchLength * 0.5;
                vert = false;
            }

            const double sight_2_line = calc_line_rad_dir(self, line_normal);
            if (std::fabs(sight_2_line) >= kPi * 0.5) continue;

            double intersect = player_2_line * std::tan(sight_2_line);
            intersect = vert ? (self.pos.y - intersect) : (self.pos.x + intersect);
            if (intersect < line_start || intersect > line_stop) continue;

            protocol::SeeObject obj;
            obj.obj_class = protocol::SeeObjClass::Line;
            obj.name = line.name;
            obj.dir = static_cast<double>(calc_line_dir(sight_2_line));
            if (self.high_quality) {
                obj.dist = round_wire_f64(calc_line_dist(sight_2_line, player_2_line, self.land_dist_qstep));
            }
            see.objects.push_back(std::move(obj));
            ++line_count;
        }
    }

    return see;
}

protocol::ObsSeeGlobal build_coach_see_global(const MatchEngine& engine, const OnlineCoachState& /*coach*/) {
    protocol::ObsSeeGlobal sg;
    sg.time = engine.time();

    // 1. Goals in Field::goal_indices order (r, then l)
    for (std::size_t idx : engine.field().goal_indices) {
        const auto& g = engine.field().landmarks[idx];
        protocol::SeeGlobalObject obj;
        obj.obj_class = protocol::SeeGlobalObjClass::Goal;
        obj.name = g.name;
        obj.pos = protocol::SeeGlobalObject::Pos{round_wire_f64(g.pos.x), round_wire_f64(g.pos.y)};
        sg.objects.push_back(std::move(obj));
    }

    // 2. Ball
    {
        const auto& b = engine.ball();
        protocol::SeeGlobalObject obj;
        obj.obj_class = protocol::SeeGlobalObjClass::Ball;
        obj.pos = protocol::SeeGlobalObject::Pos{round_wire_f64(b.pos.x), round_wire_f64(b.pos.y)};
        obj.vel = protocol::SeeGlobalObject::Vel{round_wire_f64(b.vel.x), round_wire_f64(b.vel.y)};
        sg.objects.push_back(std::move(obj));
    }

    // 3. Enabled players in canonical order (L01..L11, R01..R11)
    for (const auto& p : engine.players()) {
        if (!p.enabled) continue;
        protocol::SeeGlobalObject obj;
        obj.obj_class = protocol::SeeGlobalObjClass::Player;
        // Matches SerializerCoachStdv14 verbatim (including pointing overload omitting 'f')
        std::uint8_t flags = 0;
        if (p.goalie) flags |= (1U << 0);
        if (p.is_tackling()) flags |= (1U << 1);
        else if (p.is_kicking()) flags |= (1U << 2);
        else if (!p.arm.is_pointing() && p.foul_cycles > 0) flags |= (1U << 3);
        if (p.has_red_card()) flags |= (1U << 5);
        else if (p.has_yellow_card()) flags |= (1U << 4);
        obj.obj_flags = flags;
        obj.name = engine.team(p.side).name;
        obj.unum = static_cast<std::uint8_t>(p.unum);
        obj.pos = protocol::SeeGlobalObject::Pos{round_wire_f64(p.pos.x), round_wire_f64(p.pos.y)};
        obj.vel = protocol::SeeGlobalObject::Vel{round_wire_f64(p.vel.x), round_wire_f64(p.vel.y)};
        obj.angles = protocol::SeeGlobalObject::Angles{
            static_cast<double>(rad2ideg_round(p.angle_body_committed)),
            static_cast<double>(rad2ideg_round(p.angle_neck_committed))
        };
        if (p.arm.is_pointing()) {
            obj.point_dir = static_cast<double>(calc_point_dir_coach(p));
        }
        sg.objects.push_back(std::move(obj));
    }

    return sg;
}

// =========================================================================
// AudioRouter (matches AudioSenderPlayerv8 + AudioSenderOnlineCoachv7)
// =========================================================================

void AudioRouter::reset() {
    for (auto& q : coach_queues_) q.clear();
    for (auto& q : self_queues_) q.clear();
    for (auto& q : player_queues_) q.clear();
}

void AudioRouter::queue_player_audio(
    const MatchEngine& engine,
    int sender_idx,
    const std::string& msg
) {
    const auto& sender = engine.players()[static_cast<std::size_t>(sender_idx)];
    const double cut_dist2 = std::pow(engine.server_params().audio_cut_dist, 2);
    const int skey = player_key(sender);

    for (std::size_t i = 0; i < protocol::kNumPlayers; ++i) {
        const auto& listener = engine.players()[i];
        if (!listener.enabled || !listener.connected) continue;
        if (static_cast<int>(i) == sender_idx) {
            self_queues_[i].push_back(msg);
            continue;
        }
        if (sender.pos.distance2(listener.pos) > cut_dist2) continue;
        if (sender.side == SimSide::Left && !listener.ear_left_complete && !listener.ear_left_partial) continue;
        if (sender.side == SimSide::Right && !listener.ear_right_complete && !listener.ear_right_partial) continue;
        player_queues_[i].emplace(skey, PendingPlayerMsg{sender_idx, msg});
    }
}

void AudioRouter::queue_coach_audio(
    int listener_idx,
    SimSide coach_side,
    const std::string& msg
) {
    coach_queues_[static_cast<std::size_t>(listener_idx)].push_back(PendingCoachMsg{coach_side, msg});
}

void AudioRouter::flush_listener_audio(MatchEngine& engine, int listener_idx) {
    if (listener_idx < 0 || listener_idx >= static_cast<int>(protocol::kNumPlayers)) {
        return; // online coaches have no cached newCycle() audio
    }
    const std::size_t i = static_cast<std::size_t>(listener_idx);
    auto& listener = engine.players()[i];
    auto& cq = coach_queues_[i];
    auto& sq = self_queues_[i];
    auto& q = player_queues_[i];

    if (!listener.enabled || !listener.connected) {
        cq.clear();
        sq.clear();
        q.clear();
        return;
    }

    const protocol::AgentId listener_id = protocol::AgentId::from_canonical_index(i);
    const auto& players = engine.players();

    // 1. Cached coach audio
    for (const auto& cm : cq) {
        protocol::ObsHear hear;
        hear.time = engine.time();
        hear.sender_kind = (cm.coach_side == SimSide::Left)
            ? protocol::HearSenderKind::OnlineCoachLeft
            : (cm.coach_side == SimSide::Right ? protocol::HearSenderKind::OnlineCoachRight
                                               : protocol::HearSenderKind::Referee);
        hear.message = cm.msg;
        engine.emit_obs(listener_id, protocol::Phase::Audio, std::move(hear));
    }
    cq.clear();

    // 2. Cached self audio
    for (const auto& sm : sq) {
        protocol::ObsHear hear;
        hear.time = engine.time();
        hear.sender_kind = protocol::HearSenderKind::Self;
        hear.message = sm;
        engine.emit_obs(listener_id, protocol::Phase::Audio, std::move(hear));
    }
    sq.clear();

    // 3. Cached non-self player audio (AudioSenderPlayerv8::newCycle)
    while (!q.empty()) {
        std::multimap<int, PendingPlayerMsg>::iterator picked = q.end();

        if (listener.focus_target_idx >= 0) {
            const int fkey = player_key(players[static_cast<std::size_t>(listener.focus_target_idx)]);
            auto range = q.equal_range(fkey);
            if (range.first != range.second) {
                int count = 0;
                for (auto it = range.first; it != range.second; ++it) ++count;
                if (count == 1) {
                    picked = range.first;
                } else {
                    const int idx = engine.rng().irand(count);
                    picked = range.first;
                    std::advance(picked, idx);
                }
            }
        }
        if (picked == q.end()) {
            if (q.size() == 1) {
                picked = q.begin();
            } else {
                const int idx = engine.rng().irand(static_cast<int>(q.size()));
                picked = q.begin();
                std::advance(picked, idx);
            }
        }

        const int sender_idx = picked->second.sender_idx;
        const std::string msg = std::move(picked->second.msg);
        q.erase(picked);

        const auto& sender = players[static_cast<std::size_t>(sender_idx)];
        const bool is_same_side = (sender.side == listener.side);
        const bool want_complete = (sender.side == SimSide::Left)
            ? listener.ear_left_complete
            : listener.ear_right_complete;
        const bool want_partial = (sender.side == SimSide::Left)
            ? listener.ear_left_partial
            : listener.ear_right_partial;

        const bool can_hear_full = is_same_side
            ? (listener.hear_capacity_from_teammate >= engine.server_params().hear_decay)
            : (listener.hear_capacity_from_opponent >= engine.server_params().hear_decay);

        if (can_hear_full) {
            if (want_complete) {
                if (is_same_side) {
                    listener.hear_capacity_from_teammate -= engine.server_params().hear_decay;
                } else {
                    listener.hear_capacity_from_opponent -= engine.server_params().hear_decay;
                }
                // Matches AudioSenderPlayerv8: Rad2IDeg(listener.angleFromBody(player))
                const double dir = static_cast<double>(rad2ideg(listener.angle_from_body(sender.pos)));
                protocol::ObsHear hear;
                hear.time = engine.time();
                hear.direction = dir;
                hear.message = msg;
                if (is_same_side) {
                    hear.sender_kind = protocol::HearSenderKind::OurFull;
                    hear.unum = static_cast<std::uint8_t>(sender.unum);
                } else {
                    hear.sender_kind = protocol::HearSenderKind::OppFull;
                }
                engine.emit_obs(listener_id, protocol::Phase::Audio, std::move(hear));
            }
        } else {
            if (want_partial) {
                protocol::ObsHear hear;
                hear.time = engine.time();
                if (is_same_side) {
                    hear.sender_kind = protocol::HearSenderKind::OurShort;
                    hear.unum = static_cast<std::uint8_t>(sender.unum);
                } else {
                    hear.sender_kind = protocol::HearSenderKind::OppShort;
                }
                engine.emit_obs(listener_id, protocol::Phase::Audio, std::move(hear));
            }
        }
    }
}

} // namespace lisan_al_gaib::sim
