#include "lisan_al_gaib/agent/kick_table_data.hpp"

#include <rcsc/geom/circle_2d.h>
#include <rcsc/geom/ray_2d.h>
#include <rcsc/math_util.h>

#include <algorithm>
#include <cmath>

namespace lisan_al_gaib::agent {

namespace {

constexpr double kNearSideRate = 0.3;
constexpr double kMidRate = 0.5;
constexpr double kFarSideRate = 0.7;

double calc_ring_dist(
    const AgentPlayerType& pt,
    const AgentServerParams& sp,
    double kick_margin_delta,
    double rate
) {
    const double kmargin = std::min(pt.kickable_margin, pt.kickable_margin + kick_margin_delta);
    return rcsc::bound(
        pt.player_size + sp.ball_size + 0.1,
        pt.player_size + (kmargin * rate) + sp.ball_size,
        pt.kickable_area - 0.2
    );
}

struct PathSorter {
    bool operator()(const KickTableData::PathEntry& lhs, const KickTableData::PathEntry& rhs) const noexcept {
        if (std::fabs(lhs.max_speed - rhs.max_speed) < 1.0e-3) {
            return lhs.power < rhs.power;
        }
        return lhs.max_speed > rhs.max_speed;
    }
};

} // namespace

bool KickTableData::matches(
    const AgentServerParams& sp,
    const AgentPlayerParams& pp
) const noexcept {
    return std::fabs(player_size - sp.player_size) < rcsc::EPS
        && std::fabs(kickable_margin - sp.kickable_margin) < rcsc::EPS
        && std::fabs(ball_size - sp.ball_size) < rcsc::EPS
        && std::fabs(kickable_margin_delta_min - pp.kickable_margin_delta_min) < rcsc::EPS
        && std::fabs(ball_speed_max - sp.ball_speed_max) < rcsc::EPS
        && std::fabs(ball_accel_max - sp.ball_accel_max) < rcsc::EPS
        && std::fabs(max_power - sp.max_power) < rcsc::EPS
        && std::fabs(kick_power_rate - sp.kick_power_rate) < rcsc::EPS;
}

rcsc::Vector2D KickTableData::calc_max_velocity(
    const rcsc::AngleDeg& target_angle,
    double krate,
    const rcsc::Vector2D& ball_vel,
    const AgentServerParams& sp
) {
    const double ball_speed_max2 = std::pow(sp.ball_speed_max, 2);
    const double max_accel = std::min(sp.max_power * krate, sp.ball_accel_max);

    rcsc::Ray2D desired_ray(rcsc::Vector2D(0.0, 0.0), target_angle);
    rcsc::Circle2D next_reachable_circle(ball_vel, max_accel);

    rcsc::Vector2D vel1, vel2;
    const int num = next_reachable_circle.intersection(desired_ray, &vel1, &vel2);

    if (num == 0) {
        return rcsc::Vector2D(0.0, 0.0);
    }

    if (num == 1) {
        if (vel1.r2() > ball_speed_max2) {
            if (next_reachable_circle.contains(rcsc::Vector2D(0.0, 0.0))) {
                vel1.setLength(sp.ball_speed_max);
            } else {
                vel1.assign(0.0, 0.0);
            }
        }
        return vel1;
    }

    double length1 = vel1.r2();
    double length2 = vel2.r2();
    if (length1 < length2) {
        std::swap(vel1, vel2);
        std::swap(length1, length2);
    }

    if (length1 > ball_speed_max2) {
        if (length2 > ball_speed_max2) {
            vel1.assign(0.0, 0.0);
        } else {
            vel1.setLength(sp.ball_speed_max);
        }
    }

    return vel1;
}

std::shared_ptr<const KickTableData> KickTableData::create(
    const AgentServerParams& sp,
    const AgentPlayerParams& pp
) {
    auto data = std::make_shared<KickTableData>();

    AgentPlayerType default_pt;
    default_pt.set_default(sp);
    default_pt.init_additional_params(sp);

    data->player_size = default_pt.player_size;
    data->kickable_margin = default_pt.kickable_margin;
    data->ball_size = sp.ball_size;
    data->kickable_margin_delta_min = pp.kickable_margin_delta_min;
    data->ball_speed_max = sp.ball_speed_max;
    data->ball_accel_max = sp.ball_accel_max;
    data->max_power = sp.max_power;
    data->kick_power_rate = sp.kick_power_rate;

    const double near_dist = calc_ring_dist(default_pt, sp, pp.kickable_margin_delta_min, kNearSideRate);
    const double mid_dist = calc_ring_dist(default_pt, sp, pp.kickable_margin_delta_min, kMidRate);
    const double far_dist = calc_ring_dist(default_pt, sp, pp.kickable_margin_delta_min, kFarSideRate);

    const double near_angle_step = 360.0 / kStateDivsNear;
    const double mid_angle_step = 360.0 / kStateDivsMid;
    const double far_angle_step = 360.0 / kStateDivsFar;

    data->state_list.reserve(kNumState);
    int index = 0;

    for (int i = 0; i < kStateDivsNear; ++i) {
        const rcsc::AngleDeg angle = -180.0 + (near_angle_step * i);
        const rcsc::Vector2D pos = rcsc::Vector2D::polar2vector(near_dist, angle);
        const double krate = default_pt.kick_rate(near_dist, angle.degree(), sp);
        data->state_list.push_back(StateEntry{index++, near_dist, pos, krate});
    }
    for (int i = 0; i < kStateDivsMid; ++i) {
        const rcsc::AngleDeg angle = -180.0 + (mid_angle_step * i);
        const rcsc::Vector2D pos = rcsc::Vector2D::polar2vector(mid_dist, angle);
        const double krate = default_pt.kick_rate(mid_dist, angle.degree(), sp);
        data->state_list.push_back(StateEntry{index++, mid_dist, pos, krate});
    }
    for (int i = 0; i < kStateDivsFar; ++i) {
        const rcsc::AngleDeg angle = -180.0 + (far_angle_step * i);
        const rcsc::Vector2D pos = rcsc::Vector2D::polar2vector(far_dist, angle);
        const double krate = default_pt.kick_rate(far_dist, angle.degree(), sp);
        data->state_list.push_back(StateEntry{index++, far_dist, pos, krate});
    }

    const int max_state = static_cast<int>(data->state_list.size());
    const double angle_step = 360.0 / kDestDirDivs;
    rcsc::AngleDeg angle = -180.0;

    for (int dir = 0; dir < kDestDirDivs; ++dir, angle += angle_step) {
        auto& table = data->tables[static_cast<std::size_t>(dir)];
        table.reserve(static_cast<std::size_t>(kNumState * kNumState));
        for (int origin = 0; origin < max_state; ++origin) {
            for (int dest = 0; dest < max_state; ++dest) {
                const rcsc::Vector2D vel =
                    data->state_list[static_cast<std::size_t>(dest)].pos
                    - data->state_list[static_cast<std::size_t>(origin)].pos;
                const rcsc::Vector2D max_vel = calc_max_velocity(
                    angle,
                    data->state_list[static_cast<std::size_t>(dest)].kick_rate,
                    vel,
                    sp
                );
                const rcsc::Vector2D accel = max_vel - vel;
                PathEntry path;
                path.origin = origin;
                path.dest = dest;
                path.max_speed = max_vel.r();
                path.power = accel.r() / data->state_list[static_cast<std::size_t>(dest)].kick_rate;
                table.push_back(path);
            }
        }
        std::sort(table.begin(), table.end(), PathSorter{});
        if (table.size() > kMaxTableSize) {
            table.erase(table.begin() + static_cast<std::ptrdiff_t>(kMaxTableSize), table.end());
        }
    }

    return data;
}

} // namespace lisan_al_gaib::agent
