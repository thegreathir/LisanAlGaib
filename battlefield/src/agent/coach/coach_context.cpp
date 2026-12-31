#include "lisan_al_gaib/agent/coach_context.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace lisan_al_gaib::agent {

void CoachPlayerObject::init_default(const AgentServerParams& sp, const AgentPlayerTypeSet& pts) {
    side = SideId::Neutral;
    unum = kUnumUnknown;
    goalie = false;
    type = kHeteroUnknown;
    player_type = nullptr;
    pos = rcsc::Vector2D::INVALIDATED;
    vel.assign(0.0, 0.0);
    body = 0.0;
    face = 0.0;
    stamina.init(pts.default_type(), sp);
    pointto_cycle = 0;
    pointto_angle = 0.0;
    kicking = false;
    tackle_cycle = 0;
    charged_cycle = 0;
    card = CardType::NoCard;
    ball_reach_step = 1000;
}

void CoachPlayerObject::set_player_type(
    int new_type,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    if (type == new_type && player_type != nullptr) {
        return;
    }
    if (type != kHeteroUnknown) {
        change_player_type(new_type, sp, pts);
    } else {
        type = new_type;
        player_type = pts.get(new_type);
        if (player_type) {
            stamina.effort = player_type->effort_max;
        }
    }
}

void CoachPlayerObject::change_player_type(
    int new_type,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    type = new_type;
    player_type = pts.get(new_type);
    card = CardType::NoCard;
    if (player_type) {
        stamina.init(*player_type, sp);
    }
}

void CoachPlayerObject::update_from_seen(
    const CoachPlayerObject& p,
    const AgentServerParams& sp
) {
    side = p.side;
    unum = p.unum;
    goalie = p.goalie;
    pos = p.pos;
    vel = p.vel;
    body = p.body;
    face = p.face;

    if (p.is_pointing()) {
        ++pointto_cycle;
        pointto_angle = p.pointto_angle;
    } else {
        pointto_cycle = 0;
    }

    kicking = p.kicking;

    if (p.is_tackling()) {
        ++tackle_cycle;
        if (tackle_cycle > sp.tackle_cycles) {
            tackle_cycle = 1;
        }
    } else {
        tackle_cycle = 0;
    }

    if (p.charged_cycle > 0) {
        ++charged_cycle;
        if (charged_cycle > sp.foul_cycles) {
            charged_cycle = 1;
        }
    } else {
        charged_cycle = 0;
    }

    card = p.card;
}

void CoachPlayerObject::recover_stamina(const AgentServerParams& sp) {
    const double effort = player_type ? player_type->effort_max : sp.effort_init;
    stamina.set_values(sp.stamina_max, effort, sp.recover_init, sp.stamina_capacity);
}

void CoachAudioMemory::set_stamina(int sender, double rate, const GameTime& current) {
    if (stamina_time != current) {
        stamina.clear();
    }
    stamina_time = current;
    stamina.push_back(StaminaEntry{sender, rate});
}

void CoachAudioMemory::set_recovery(int sender, double rate, const GameTime& current) {
    if (recovery_time != current) {
        recovery.clear();
    }
    recovery_time = current;
    recovery.push_back(RecoveryEntry{sender, rate});
}

void CoachAudioMemory::set_stamina_capacity(int sender, double rate, const GameTime& current) {
    if (stamina_capacity_time != current) {
        stamina_capacity.clear();
    }
    stamina_capacity_time = current;
    stamina_capacity.push_back(StaminaCapacityEntry{sender, rate});
}

void CoachAudioMemory::parse_teammate_say(
    int sender,
    std::string_view message,
    const GameTime& current,
    const AgentAudioCodec& codec
) {
    if (message.empty()) return;

    std::size_t idx = 0;
    while (idx < message.size()) {
        const char hdr = message[idx];
        const std::size_t rem = message.size() - idx;

        auto check_int64 = [&](std::size_t len) -> bool {
            if (rem < len) return false;
            std::int64_t ival = 0;
            return codec.decode_str_to_int64(message.substr(idx + 1, len - 1), &ival);
        };

        std::size_t advance = 0;
        switch (hdr) {
            case 'b': { // BallMessageParser: 6
                rcsc::Vector2D bp, bv;
                if (rem < 6 || !codec.decode_str5_to_pos_vel(message.substr(idx + 1, 5), &bp, &bv)) return;
                advance = 6;
                break;
            }
            case 'p': { // PassMessageParser: 10
                int recv = 0;
                rcsc::Vector2D rp, bp, bv;
                if (rem < 10
                    || !codec.decode_str4_to_unum_pos(message.substr(idx + 1, 4), &recv, &rp)
                    || !codec.decode_str5_to_pos_vel(message.substr(idx + 5, 5), &bp, &bv)) {
                    return;
                }
                advance = 10;
                break;
            }
            case 'i': { // InterceptMessageParser: 3
                if (rem < 3) return;
                const auto& m = codec.char_to_int_map();
                const auto u_it = m.find(message[idx + 1]);
                const auto c_it = m.find(message[idx + 2]);
                if (u_it == m.end() || u_it->second <= 0 || u_it->second > kMaxPlayer * 2 || c_it == m.end()) {
                    return;
                }
                advance = 3;
                break;
            }
            case 'g': { // GoalieMessageParser: 5
                if (!check_int64(5)) return;
                advance = 5;
                break;
            }
            case 'e': { // GoalieAndPlayerMessageParser: 8
                if (!check_int64(8)) return;
                advance = 8;
                break;
            }
            case 'o': // OffsideLineMessageParser: 2
            case 'd': { // DefenseLineMessageParser: 2
                if (rem < 2 || codec.decode_char_to_percentage(message[idx + 1]) == AgentAudioCodec::kErrorValue) {
                    return;
                }
                advance = 2;
                break;
            }
            case 'w': { // WaitRequestMessageParser: 1
                advance = 1;
                break;
            }
            case 'h': // PassRequestMessageParser: 4
            case 'D': // DribbleMessageParser: 4
            case 'P': { // OnePlayerMessageParser: 4
                if (!check_int64(4)) return;
                advance = 4;
                break;
            }
            case 'G': { // BallGoalieMessageParser: 10
                if (!check_int64(10)) return;
                advance = 10;
                break;
            }
            case 'Q': { // TwoPlayerMessageParser: 7
                if (!check_int64(7)) return;
                advance = 7;
                break;
            }
            case 'R': { // ThreePlayerMessageParser: 10
                if (!check_int64(10)) return;
                advance = 10;
                break;
            }
            case 'S': // SelfMessageParser: 5
            case 'T': // TeammateMessageParser: 5
            case 'O': { // OpponentMessageParser: 5
                if (!check_int64(5)) return;
                advance = 5;
                break;
            }
            case 'B': { // BallPlayerMessageParser: 10
                rcsc::Vector2D bp, bv;
                std::int64_t ival = 0;
                if (rem < 10
                    || !codec.decode_str5_to_pos_vel(message.substr(idx + 1, 5), &bp, &bv)
                    || !codec.decode_str_to_int64(message.substr(idx + 6, 4), &ival)) {
                    return;
                }
                advance = 10;
                break;
            }
            case 's': { // StaminaMessageParser: 2
                if (rem < 2) return;
                const double rate = codec.decode_char_to_percentage(message[idx + 1]);
                if (rate == AgentAudioCodec::kErrorValue) return;
                set_stamina(sender, rate, current);
                advance = 2;
                break;
            }
            case 'r': { // RecoveryMessageParser: 2
                if (rem < 2) return;
                const double rate = codec.decode_char_to_percentage(message[idx + 1]);
                if (rate == AgentAudioCodec::kErrorValue) return;
                set_recovery(sender, rate, current);
                advance = 2;
                break;
            }
            default:
                // Unregistered header stops parsing (matches CoachAudioSensor::parseTeammateMessage)
                return;
        }
        idx += advance;
    }
}

void CoachVisualData::parse_from_obs(
    const protocol::ObsSeeGlobal& obs,
    const GameTime& current,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    time = current;
    team_name_left.clear();
    team_name_right.clear();
    players.clear();
    players.reserve(22);

    for (const auto& obj : obs.objects) {
        if (obj.obj_class == protocol::SeeGlobalObjClass::Ball) {
            const double x = obj.pos ? obj.pos->x : 0.0;
            const double y = obj.pos ? obj.pos->y : 0.0;
            const double vx = obj.vel ? obj.vel->vx : 0.0;
            const double vy = obj.vel ? obj.vel->vy : 0.0;
            ball.set_value(x, y, vx, vy);
        } else if (obj.obj_class == protocol::SeeGlobalObjClass::Player) {
            if (!obj.name || !obj.unum || !obj.pos || !obj.vel || !obj.angles) {
                continue;
            }
            const std::string& teamname = *obj.name;
            SideId side = SideId::Neutral;
            if (team_name_left == teamname) {
                side = SideId::Left;
            } else if (team_name_right == teamname) {
                side = SideId::Right;
            } else if (team_name_left.empty()) {
                team_name_left = teamname;
                side = SideId::Left;
            } else if (team_name_right.empty()) {
                team_name_right = teamname;
                side = SideId::Right;
            } else {
                continue;
            }

            CoachPlayerObject p;
            p.init_default(sp, pts);
            p.side = side;
            p.unum = static_cast<int>(*obj.unum);
            p.goalie = (obj.obj_flags & 0x01U) != 0;
            p.pos.assign(obj.pos->x, obj.pos->y);
            p.vel.assign(obj.vel->vx, obj.vel->vy);
            p.body = obj.angles->body;
            p.face = obj.angles->body + obj.angles->neck;

            if (obj.point_dir) {
                p.pointto_cycle = 1;
                p.pointto_angle = *obj.point_dir;
            }
            if ((obj.obj_flags & 0x02U) != 0) p.tackle_cycle = 1;
            if ((obj.obj_flags & 0x04U) != 0) p.kicking = true;
            if ((obj.obj_flags & 0x08U) != 0) p.charged_cycle = 1;
            if ((obj.obj_flags & 0x10U) != 0) p.card = CardType::Yellow;
            if ((obj.obj_flags & 0x20U) != 0) p.card = CardType::Red;

            players.push_back(p);
        }
    }
}

void CoachWorldState::build_from_visual(
    const CoachVisualData& visual,
    SideId side,
    const GameTime& current_time,
    const AgentGameMode& current_mode,
    const CoachWorldState* prev_state,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    our_side = side;
    time = current_time;
    game_mode = current_mode;
    ball = visual.ball;

    player_storage.clear();
    player_storage.reserve(visual.players.size());
    all_players.clear();
    all_players.reserve(22);
    teammates.clear();
    teammates.reserve(11);
    opponents.clear();
    opponents.reserve(11);
    teammate_array.fill(nullptr);
    opponent_array.fill(nullptr);

    for (const auto& vp : visual.players) {
        const CoachPlayerObject* pp = prev_state ? prev_state->get_player(vp.side, vp.unum) : nullptr;
        if (pp) {
            player_storage.push_back(*pp);
        } else {
            player_storage.emplace_back();
            player_storage.back().init_default(sp, pts);
        }
        CoachPlayerObject* p = &player_storage.back();
        p->update_from_seen(vp, sp);
        all_players.push_back(p);

        if (p->unum < 1 || 11 < p->unum || p->side == SideId::Neutral) {
            continue;
        }

        if (our_side == SideId::Neutral) {
            if (p->side == SideId::Left) {
                teammates.push_back(p);
                teammate_array[static_cast<std::size_t>(p->unum - 1)] = p;
            } else {
                opponents.push_back(p);
                opponent_array[static_cast<std::size_t>(p->unum - 1)] = p;
            }
        } else {
            if (p->side != our_side) {
                opponents.push_back(p);
                opponent_array[static_cast<std::size_t>(p->unum - 1)] = p;
            } else {
                teammates.push_back(p);
                teammate_array[static_cast<std::size_t>(p->unum - 1)] = p;
            }
        }
    }

    if (our_side == SideId::Right) {
        ball.reverse_side();
        for (int i = 0; i < 11; ++i) {
            if (teammate_array[static_cast<std::size_t>(i)]) {
                teammate_array[static_cast<std::size_t>(i)]->reverse_side();
            }
            if (opponent_array[static_cast<std::size_t>(i)]) {
                opponent_array[static_cast<std::size_t>(i)]->reverse_side();
            }
        }
    }

    update_intercept_table(sp, pts);
}

void CoachWorldState::update_intercept_table(
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    // Exact port of rcsc::CoachInterceptPredictor
    const double max_x = sp.pitch_half_length() + 5.0;
    const double max_y = sp.pitch_half_width() + 5.0;
    const double bdecay = sp.ball_decay;

    std::vector<rcsc::Vector2D> ball_cache;
    ball_cache.reserve(100);
    rcsc::Vector2D bpos = ball.pos;
    rcsc::Vector2D bvel = ball.vel;
    double bspeed = bvel.r();
    for (int i = 0; i < 100; ++i) {
        ball_cache.push_back(bpos);
        if (bspeed < 0.005) break;
        bpos += bvel;
        bvel *= bdecay;
        bspeed *= bdecay;
        if (max_x < bpos.absX() || max_y < bpos.absY()) break;
    }

    auto predict_turn_cycle = [&](int total_step, int penalty_step, const CoachPlayerObject& player,
                                  const AgentPlayerType& ptype, double control_area,
                                  const rcsc::Vector2D& target_ball_pos) -> int {
        const rcsc::Vector2D inertia_pos = ptype.inertia_point(player.pos, player.vel, total_step);
        const rcsc::Vector2D target_rel = target_ball_pos - inertia_pos;
        const double target_dist = target_rel.r();
        double angle_diff = (target_rel.th() - player.body).abs();

        double turn_margin = 180.0;
        if (control_area < target_dist) {
            turn_margin = std::max(15.0, rcsc::AngleDeg::asin_deg(control_area / target_dist));
        }
        if (target_dist < 10.0 && angle_diff > 90.0) {
            angle_diff = 180.0 - angle_diff;
        }

        int n_turn = 0;
        if (angle_diff > turn_margin) {
            double speed = player.vel.r();
            speed *= std::pow(ptype.player_decay, penalty_step);
            while (angle_diff > turn_margin) {
                const double max_turn = ptype.effective_turn(sp.max_moment, speed);
                angle_diff -= max_turn;
                speed *= ptype.player_decay;
                ++n_turn;
            }
        }
        return n_turn;
    };

    auto can_reach_after_dash = [&](int penalty_step, int n_turn, int n_dash,
                                    const CoachPlayerObject& player, const AgentPlayerType& ptype,
                                    double control_area, const rcsc::Vector2D& target_ball_pos) -> bool {
        const rcsc::Vector2D inertia_pos = ptype.inertia_point(player.pos, player.vel, penalty_step + n_turn + n_dash);
        const double dash_dist = inertia_pos.dist(target_ball_pos) - control_area;
        if (dash_dist < 0.0) return true;
        return ptype.cycles_to_reach_distance(dash_dist) <= n_dash;
    };

    auto predict_reach_step = [&](const CoachPlayerObject& player, bool goalie) -> int {
        const AgentPlayerType* ptype = player.player_type ? player.player_type : pts.get(kHeteroDefault);
        if (!ptype) ptype = &pts.default_type();
        // Matches librcsc CoachInterceptPredictor::predictReachStep verbatim (including pen_area_x = 0)
        const double pen_area_x = sp.pitch_half_length() - sp.pitch_half_length();
        const double pen_area_y = sp.penalty_area_width() * 0.5;
        const double control_area = goalie ? sp.catchable_area() : ptype->kickable_area;
        const int penalty_step = player.is_tackling()
            ? std::max(0, sp.tackle_cycles - player.tackle_cycle)
            : (player.charged_cycle > 0 ? std::max(0, sp.foul_cycles - player.charged_cycle) : 0);

        rcsc::Vector2D rel = player.pos - ball_cache.front();
        const rcsc::AngleDeg move_angle = (ball_cache.back() - ball_cache.front()).th();
        rel.rotate(-move_angle);
        const double move_dist = rel.absY() - control_area;
        const int min_step = static_cast<int>(std::floor(move_dist / ptype->real_speed_max));
        const int max_step = static_cast<int>(ball_cache.size()) - 1;

        for (int total_step = std::max(0, min_step); total_step < max_step; ++total_step) {
            const rcsc::Vector2D& bp = ball_cache[static_cast<std::size_t>(total_step)];
            if (control_area + ptype->real_speed_max * (total_step - penalty_step) < player.pos.dist(bp)) {
                continue;
            }
            if (goalie && (pen_area_y < bp.absY() || bp.absX() < pen_area_x)) {
                continue;
            }
            const int n_turn = predict_turn_cycle(total_step, penalty_step, player, *ptype, control_area, bp);
            const int max_dash = total_step - n_turn - penalty_step;
            if (max_dash >= 0 && can_reach_after_dash(penalty_step, n_turn, max_dash, player, *ptype, control_area, bp)) {
                return total_step;
            }
        }

        if (goalie && (pen_area_y < ball_cache.back().absY() || ball_cache.back().absX() < pen_area_x)) {
            return -1;
        }
        const rcsc::Vector2D inertia_pos = ptype->inertia_point(player.pos, player.vel, 100);
        const double dash_dist = inertia_pos.dist(ball_cache.back()) - control_area;
        const int n_turn = predict_turn_cycle(100, penalty_step, player, *ptype, control_area, ball_cache.back());
        const int n_dash = ptype->cycles_to_reach_distance(dash_dist);
        return penalty_step + n_turn + n_dash;
    };

    auto predict_player = [&](CoachPlayerObject* p) {
        if (!p || p->side == SideId::Neutral) return;
        int step = predict_reach_step(*p, false);
        if (p->goalie) {
            const int gstep = predict_reach_step(*p, true);
            step = std::min(step, gstep);
        }
        if (step >= 0) {
            p->ball_reach_step = step;
        }
    };

    for (int i = 0; i < 11; ++i) {
        predict_player(teammate_array[static_cast<std::size_t>(i)]);
        predict_player(opponent_array[static_cast<std::size_t>(i)]);
    }

    auto sorter = [](const CoachPlayerObject* lhs, const CoachPlayerObject* rhs) noexcept {
        return lhs->ball_reach_step < rhs->ball_reach_step;
    };
    std::sort(all_players.begin(), all_players.end(), sorter);
    std::sort(teammates.begin(), teammates.end(), sorter);
    std::sort(opponents.begin(), opponents.end(), sorter);
}

const CoachPlayerObject* CoachWorldState::get_player(SideId side, int unum) const noexcept {
    for (const CoachPlayerObject* p : all_players) {
        if (p && p->side == side && p->unum == unum) {
            return p;
        }
    }
    return nullptr;
}

void CoachWorldState::set_teammate_player_type(
    int unum,
    int type,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    if (unum < 1 || 11 < unum) return;
    if (auto* p = teammate_array[static_cast<std::size_t>(unum - 1)]) {
        p->set_player_type(type, sp, pts);
    }
}

void CoachWorldState::set_opponent_player_type(
    int unum,
    int type,
    const AgentServerParams& sp,
    const AgentPlayerTypeSet& pts
) {
    if (unum < 1 || 11 < unum) return;
    if (auto* p = opponent_array[static_cast<std::size_t>(unum - 1)]) {
        p->set_player_type(type, sp, pts);
    }
}

void CoachWorldState::set_card(SideId side, int unum, CardType card) {
    if (side == SideId::Neutral || unum < 1 || 11 < unum) return;
    if (our_side == side || (our_side == SideId::Neutral && side == SideId::Left)) {
        if (auto* p = teammate_array[static_cast<std::size_t>(unum - 1)]) p->card = card;
    } else {
        if (auto* p = opponent_array[static_cast<std::size_t>(unum - 1)]) p->card = card;
    }
}

void CoachWorldState::update_player_stamina(
    const CoachAudioMemory& audio,
    const AgentServerParams& sp
) {
    const int half_time = sp.actual_half_time();
    const int normal_time = half_time * sp.nr_normal_halfs;

    if (time.cycle < normal_time && game_mode.type() == AgentGameMode::Type::BeforeKickOff) {
        for (int i = 0; i < 11; ++i) {
            if (auto* p = teammate_array[static_cast<std::size_t>(i)]) p->recover_stamina(sp);
            if (auto* p = opponent_array[static_cast<std::size_t>(i)]) p->recover_stamina(sp);
        }
        return;
    }

    if (our_side == SideId::Neutral) return;

    if (audio.stamina_time == time) {
        for (const auto& v : audio.stamina) {
            if (v.sender < 1 || 11 < v.sender) continue;
            if (auto* p = teammate_array[static_cast<std::size_t>(v.sender - 1)]) {
                p->stamina.stamina = v.rate * sp.stamina_max;
            }
        }
    }

    if (audio.recovery_time == time) {
        for (const auto& v : audio.recovery) {
            if (v.sender < 1 || 11 < v.sender) continue;
            if (auto* p = teammate_array[static_cast<std::size_t>(v.sender - 1)]) {
                p->stamina.recovery = v.rate * (sp.recover_init - sp.recover_min) + sp.recover_min;
            }
        }
    }

    if (audio.stamina_capacity_time == time) {
        for (const auto& v : audio.stamina_capacity) {
            if (v.sender < 1 || 11 < v.sender) continue;
            if (auto* p = teammate_array[static_cast<std::size_t>(v.sender - 1)]) {
                p->stamina.capacity = v.rate * sp.stamina_capacity;
            }
        }
    }
}

void CoachWorldModel::reset(const AgentServerParams& sp, const AgentPlayerParams& pp) {
    client_version = 0;
    time.assign(-1, 0);
    see_time.assign(-1, 0);
    our_side = SideId::Neutral;
    our_team_name.clear();
    their_team_name.clear();
    game_mode = AgentGameMode{};

    current_state = std::make_shared<CoachWorldState>();
    previous_state.reset();
    audio_memory = CoachAudioMemory{};
    analyzer.reset_all(pp.player_types);

    our_player_type_id.fill(kHeteroDefault);
    their_player_type_id.fill(kHeteroDefault);
    our_player_type_used_count.assign(1, 11);
    their_player_type_used_count.assign(1, 11);
    available_player_type_id.clear();
    our_card.fill(CardType::NoCard);
    their_card.fill(CardType::NoCard);

    our_substitute_count = 0;
    their_substitute_count = 0;
    last_playon_start = 0;
    clang_capacity_update_time = -1;
    freeform_allowed_count = sp.say_coach_cnt_max;
    freeform_send_count = 0;
}

void CoachWorldModel::init(const std::string& team_name, SideId side, int version) {
    our_team_name = team_name;
    our_side = side;
    client_version = version;
}

void CoachWorldModel::set_server_param(const AgentServerParams& sp) {
    freeform_allowed_count = sp.say_coach_cnt_max;
}

void CoachWorldModel::set_player_param(const AgentPlayerParams& pp) {
    available_player_type_id.clear();
    if (!pp.allow_mult_default_type) {
        for (int i = 0; i < pp.pt_max; ++i) {
            available_player_type_id.push_back(kHeteroDefault);
        }
    } else {
        available_player_type_id.push_back(kHeteroDefault);
    }

    for (int id = 1; id < pp.player_types; ++id) {
        for (int i = 0; i < pp.pt_max; ++i) {
            available_player_type_id.push_back(id);
        }
    }
}

void CoachWorldModel::set_team_name(SideId side, const std::string& name) {
    if (side == our_side || (our_side == SideId::Neutral && side == SideId::Left)) {
        our_team_name = name;
    } else if (side != our_side) {
        their_team_name = name;
    }
}

void CoachWorldModel::change_player_type(
    SideId side,
    int unum,
    int type,
    const AgentPlayerParams& pp
) {
    if (side == SideId::Neutral || unum < 1 || 11 < unum) return;
    if (type != kHeteroUnknown && (type < kHeteroDefault || pp.player_types <= type)) return;

    if (our_side == side || (our_side == SideId::Neutral && side == SideId::Left)) {
        our_player_type_id[static_cast<std::size_t>(unum - 1)] = type;
        if (time.cycle > 0) {
            ++our_substitute_count;
        }
        our_player_type_used_count.assign(static_cast<std::size_t>(pp.player_types), 0);
        for (int i = 0; i < 11; ++i) {
            const int t = our_player_type_id[static_cast<std::size_t>(i)];
            if (t != kHeteroUnknown) {
                our_player_type_used_count[static_cast<std::size_t>(t)] += 1;
            }
        }
        our_card[static_cast<std::size_t>(unum - 1)] = CardType::NoCard;
    } else {
        their_player_type_id[static_cast<std::size_t>(unum - 1)] = type;
        if (time.cycle > 0) {
            ++their_substitute_count;
        }
        their_player_type_used_count.assign(static_cast<std::size_t>(pp.player_types), 0);
        for (int i = 0; i < 11; ++i) {
            const int t = their_player_type_id[static_cast<std::size_t>(i)];
            if (t != kHeteroUnknown) {
                their_player_type_used_count[static_cast<std::size_t>(t)] += 1;
            }
        }
        their_card[static_cast<std::size_t>(unum - 1)] = CardType::NoCard;
    }

    if (our_side == side) {
        if (!(type == kHeteroDefault && pp.allow_mult_default_type)) {
            const auto it = std::find(
                available_player_type_id.begin(),
                available_player_type_id.end(),
                type
            );
            if (it != available_player_type_id.end()) {
                available_player_type_id.erase(it);
            }
        }
    }

    if (side != our_side && type == kHeteroUnknown) {
        analyzer.reset_opponent(unum, pp.player_types);
    }
}

void CoachWorldModel::set_card(SideId side, int unum, CardType card) {
    if (side == SideId::Neutral || unum < 1 || 11 < unum) return;
    if (current_state) {
        current_state->set_card(side, unum, card);
    }
    if (our_side == side || (our_side == SideId::Neutral && side == SideId::Left)) {
        our_card[static_cast<std::size_t>(unum - 1)] = card;
    } else {
        their_card[static_cast<std::size_t>(unum - 1)] = card;
    }
}

void CoachWorldModel::update_game_mode(const AgentGameMode& gm, const GameTime& current) {
    if (game_mode.type() != AgentGameMode::Type::PlayOn
        && gm.type() == AgentGameMode::Type::PlayOn) {
        last_playon_start = current.cycle;
    }
    time = current;
    game_mode = gm;
}

void CoachWorldModel::update_after_see_global(
    const CoachVisualData& visual,
    const GameTime& current,
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    time = current;
    if (see_time == current) {
        return;
    }
    see_time = current;

    update_team_names(visual);

    if (current_state) {
        current_state->update_player_stamina(audio_memory, sp);
    }

    previous_state = current_state;
    current_state = std::make_shared<CoachWorldState>();
    current_state->build_from_visual(
        visual,
        our_side,
        current,
        game_mode,
        previous_state.get(),
        sp,
        pts
    );

    update_player_type(sp, pp, pts);
}

void CoachWorldModel::update_just_before_decision(
    const GameTime& current,
    const AgentServerParams& sp
) {
    time = current;
    update_clang_and_freeform_capacity(sp);
    if (current_state) {
        current_state->update_player_stamina(audio_memory, sp);
    }
}

void CoachWorldModel::update_clang_and_freeform_capacity(const AgentServerParams& sp) {
    if (clang_capacity_update_time < 0
        || time.cycle - clang_capacity_update_time >= sp.clang_win_size) {
        clang_capacity_update_time = time.cycle;
        if (clang_capacity_update_time <= 1) {
            clang_capacity_update_time = 1;
        }
    }

    if (time.cycle > 0
        && time.stopped == 0
        && sp.half_time > 0
        && sp.nr_normal_halfs > 0
        && (time.cycle % (sp.actual_half_time() * sp.nr_normal_halfs)) == 0) {
        freeform_allowed_count += sp.say_coach_cnt_max;
    }
}

void CoachWorldModel::update_team_names(const CoachVisualData& visual) {
    if (!visual.team_name_left.empty()) {
        if (our_side == SideId::Right) {
            their_team_name = visual.team_name_left;
        } else {
            our_team_name = visual.team_name_left;
        }
    }
    if (!visual.team_name_right.empty()) {
        if (our_side == SideId::Right) {
            our_team_name = visual.team_name_right;
        } else {
            their_team_name = visual.team_name_right;
        }
    }
}

void CoachWorldModel::update_player_type(
    const AgentServerParams& sp,
    const AgentPlayerParams& pp,
    const AgentPlayerTypeSet& pts
) {
    if (our_side == SideId::Neutral || !current_state) return;

    analyzer.update(*current_state, game_mode, our_side, client_version, sp, pp, pts);

    for (int unum = 1; unum <= 11; ++unum) {
        const int id = analyzer.player_type_id(unum);
        if (id != kHeteroUnknown) {
            their_player_type_id[static_cast<std::size_t>(unum - 1)] = id;
        }
    }

    our_player_type_used_count.assign(static_cast<std::size_t>(pp.player_types), 0);
    for (int i = 0; i < 11; ++i) {
        const int id = our_player_type_id[static_cast<std::size_t>(i)];
        if (id != kHeteroUnknown) {
            our_player_type_used_count[static_cast<std::size_t>(id)] += 1;
        }
    }

    their_player_type_used_count.assign(static_cast<std::size_t>(pp.player_types), 0);
    for (int i = 0; i < 11; ++i) {
        const int id = their_player_type_id[static_cast<std::size_t>(i)];
        if (id != kHeteroUnknown) {
            their_player_type_used_count[static_cast<std::size_t>(id)] += 1;
        }
    }

    for (int i = 0; i < 11; ++i) {
        current_state->set_teammate_player_type(i + 1, our_player_type_id[static_cast<std::size_t>(i)], sp, pts);
        current_state->set_opponent_player_type(i + 1, their_player_type_id[static_cast<std::size_t>(i)], sp, pts);
    }
}

bool CoachWorldModel::can_send_freeform(const AgentServerParams& sp) const noexcept {
    if (freeform_allowed_count >= 0 && freeform_send_count >= freeform_allowed_count) {
        return false;
    }
    if (game_mode.type() != AgentGameMode::Type::PlayOn) {
        return true;
    }
    if (client_version < 7) {
        return false;
    }
    std::int64_t playon_period = time.cycle - last_playon_start;
    if (playon_period > sp.freeform_wait_period) {
        playon_period %= sp.freeform_wait_period;
        return playon_period < sp.freeform_send_period;
    }
    return false;
}

} // namespace lisan_al_gaib::agent
