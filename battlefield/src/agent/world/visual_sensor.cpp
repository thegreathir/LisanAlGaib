#include "visual_sensor.hpp"

namespace lisan_al_gaib::agent::iso {

namespace {

struct SeenDistCmp {
    bool operator()(const VisualSensor::PolarT& lhs, const VisualSensor::PolarT& rhs) const noexcept {
        return lhs.dist_ < rhs.dist_;
    }
};

LineID parse_line_id(std::string_view name) noexcept {
    if (name == "l l" || name == "l") return Line_Left;
    if (name == "l r" || name == "r") return Line_Right;
    if (name == "l t" || name == "t") return Line_Top;
    if (name == "l b" || name == "b") return Line_Bottom;
    return Line_Unknown;
}

} // namespace

VisualSensor::VisualSensor() {
    M_marker_map.emplace("c", Flag_C);
    M_marker_map.emplace("c t", Flag_CT);
    M_marker_map.emplace("c b", Flag_CB);
    M_marker_map.emplace("l t", Flag_LT);
    M_marker_map.emplace("l b", Flag_LB);
    M_marker_map.emplace("r t", Flag_RT);
    M_marker_map.emplace("r b", Flag_RB);

    M_marker_map.emplace("p l t", Flag_PLT);
    M_marker_map.emplace("p l c", Flag_PLC);
    M_marker_map.emplace("p l b", Flag_PLB);
    M_marker_map.emplace("p r t", Flag_PRT);
    M_marker_map.emplace("p r c", Flag_PRC);
    M_marker_map.emplace("p r b", Flag_PRB);

    M_marker_map.emplace("g l t", Flag_GLT);
    M_marker_map.emplace("g l b", Flag_GLB);
    M_marker_map.emplace("g r t", Flag_GRT);
    M_marker_map.emplace("g r b", Flag_GRB);

    M_marker_map.emplace("t l 50", Flag_TL50);
    M_marker_map.emplace("t l 40", Flag_TL40);
    M_marker_map.emplace("t l 30", Flag_TL30);
    M_marker_map.emplace("t l 20", Flag_TL20);
    M_marker_map.emplace("t l 10", Flag_TL10);
    M_marker_map.emplace("t 0", Flag_T0);
    M_marker_map.emplace("t r 10", Flag_TR10);
    M_marker_map.emplace("t r 20", Flag_TR20);
    M_marker_map.emplace("t r 30", Flag_TR30);
    M_marker_map.emplace("t r 40", Flag_TR40);
    M_marker_map.emplace("t r 50", Flag_TR50);

    M_marker_map.emplace("b l 50", Flag_BL50);
    M_marker_map.emplace("b l 40", Flag_BL40);
    M_marker_map.emplace("b l 30", Flag_BL30);
    M_marker_map.emplace("b l 20", Flag_BL20);
    M_marker_map.emplace("b l 10", Flag_BL10);
    M_marker_map.emplace("b 0", Flag_B0);
    M_marker_map.emplace("b r 10", Flag_BR10);
    M_marker_map.emplace("b r 20", Flag_BR20);
    M_marker_map.emplace("b r 30", Flag_BR30);
    M_marker_map.emplace("b r 40", Flag_BR40);
    M_marker_map.emplace("b r 50", Flag_BR50);

    M_marker_map.emplace("l t 30", Flag_LT30);
    M_marker_map.emplace("l t 20", Flag_LT20);
    M_marker_map.emplace("l t 10", Flag_LT10);
    M_marker_map.emplace("l 0", Flag_L0);
    M_marker_map.emplace("l b 10", Flag_LB10);
    M_marker_map.emplace("l b 20", Flag_LB20);
    M_marker_map.emplace("l b 30", Flag_LB30);

    M_marker_map.emplace("r t 30", Flag_RT30);
    M_marker_map.emplace("r t 20", Flag_RT20);
    M_marker_map.emplace("r t 10", Flag_RT10);
    M_marker_map.emplace("r 0", Flag_R0);
    M_marker_map.emplace("r b 10", Flag_RB10);
    M_marker_map.emplace("r b 20", Flag_RB20);
    M_marker_map.emplace("r b 30", Flag_RB30);
}

void VisualSensor::reset() {
    M_time.assign(-1, 0);
    M_their_team_name.clear();
    clearAll();
}

void VisualSensor::clearAll() {
    M_balls.clear();
    M_markers.clear();
    M_behind_markers.clear();
    M_lines.clear();
    M_teammates.clear();
    M_unknown_teammates.clear();
    M_opponents.clear();
    M_unknown_opponents.clear();
    M_unknown_players.clear();
}

void VisualSensor::from_obs(
    const protocol::ObsSee& obs,
    const std::string& team_name,
    const GameTime& current
) {
    if (M_time == current) {
        return;
    }
    M_time = current;
    clearAll();

    for (const auto& obj : obs.objects) {
        const bool is_behind = (obj.obj_flags & (1U << 0)) != 0;

        switch (obj.obj_class) {
            case protocol::SeeObjClass::Flag:
            case protocol::SeeObjClass::Goal: {
                if (!obj.dist.has_value() || !obj.dir.has_value()) {
                    // Low-quality mode (dir only) — librcsc parseMarker skips it
                    continue;
                }
                MarkerT m;
                m.dist_ = *obj.dist;
                m.dir_ = *obj.dir;
                if (is_behind) {
                    m.object_type_ = (obj.obj_class == protocol::SeeObjClass::Goal)
                                   ? Obj_Goal_Behind
                                   : Obj_Marker_Behind;
                    m.id_ = Marker_Unknown;
                    M_behind_markers.push_back(m);
                } else {
                    m.object_type_ = (obj.obj_class == protocol::SeeObjClass::Goal)
                                   ? Obj_Goal
                                   : Obj_Marker;
                    if (!obj.name.has_value()) continue;
                    if (obj.obj_class == protocol::SeeObjClass::Goal) {
                        if (*obj.name == "l") m.id_ = Goal_L;
                        else if (*obj.name == "r") m.id_ = Goal_R;
                        else continue;
                    } else {
                        const auto it = M_marker_map.find(*obj.name);
                        if (it == M_marker_map.end()) continue;
                        m.id_ = it->second;
                    }
                    M_markers.push_back(m);
                }
                break;
            }
            case protocol::SeeObjClass::Line: {
                if (!obj.dist.has_value() || !obj.dir.has_value() || !obj.name.has_value()) {
                    continue;
                }
                LineT l;
                l.id_ = parse_line_id(*obj.name);
                if (l.id_ == Line_Unknown) continue;
                l.dist_ = *obj.dist;
                l.dir_ = *obj.dir;
                M_lines.push_back(l);
                break;
            }
            case protocol::SeeObjClass::Ball: {
                if (!obj.dist.has_value() || !obj.dir.has_value()) {
                    continue;
                }
                BallT b;
                b.dist_ = *obj.dist;
                b.dir_ = *obj.dir;
                if (obj.vel_chg.has_value()) {
                    b.has_vel_ = true;
                    b.dist_chng_ = obj.vel_chg->dist_chg;
                    b.dir_chng_ = obj.vel_chg->dir_chg;
                }
                M_balls.push_back(b);
                break;
            }
            case protocol::SeeObjClass::Player: {
                if (!obj.dist.has_value() || !obj.dir.has_value()) {
                    // Low-quality mode (dir only) — librcsc returns Player_Low_Mode
                    continue;
                }
                PlayerT p;
                p.dist_ = *obj.dist;
                p.dir_ = *obj.dir;
                if (obj.vel_chg.has_value()) {
                    p.has_vel_ = true;
                    p.dist_chng_ = obj.vel_chg->dist_chg;
                    p.dir_chng_ = obj.vel_chg->dir_chg;
                }
                if (obj.facing.has_value()) {
                    p.body_ = obj.facing->body_dir;
                    p.face_ = obj.facing->head_dir;
                }
                if (obj.point_dir.has_value()) {
                    p.arm_ = *obj.point_dir;
                }
                p.goalie_ = (obj.obj_flags & (1U << 1)) != 0;
                p.tackle_ = (obj.obj_flags & (1U << 2)) != 0;
                p.kicking_ = (obj.obj_flags & (1U << 3)) != 0;

                if (is_behind || !obj.name.has_value() || obj.name->empty()) {
                    M_unknown_players.push_back(p);
                } else {
                    const std::string& tname = *obj.name;
                    const bool is_our = (tname == team_name);
                    if (!is_our && M_their_team_name.empty()) {
                        M_their_team_name = tname;
                    }
                    if (obj.unum.has_value()) {
                        p.unum_ = static_cast<int>(*obj.unum);
                        if (is_our) M_teammates.push_back(p);
                        else M_opponents.push_back(p);
                    } else {
                        if (is_our) M_unknown_teammates.push_back(p);
                        else M_unknown_opponents.push_back(p);
                    }
                }
                break;
            }
        }
    }

    M_teammates.sort(SeenDistCmp{});
    M_unknown_teammates.sort(SeenDistCmp{});
    M_opponents.sort(SeenDistCmp{});
    M_unknown_opponents.sort(SeenDistCmp{});
    M_unknown_players.sort(SeenDistCmp{});
    M_markers.sort(SeenDistCmp{});
    M_behind_markers.sort(SeenDistCmp{});
    M_lines.sort(SeenDistCmp{});
}

} // namespace lisan_al_gaib::agent::iso
