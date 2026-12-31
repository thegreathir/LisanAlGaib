#pragma once

#include "lisan_al_gaib/sim/config.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace lisan_al_gaib::sim {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kRad2Deg = 180.0 / kPi;
inline constexpr double kDeg2Rad = kPi / 180.0;
inline constexpr double kGoalPostRadius = 0.06;

inline double rad2deg(double a) noexcept { return a * kRad2Deg; }
inline double deg2rad(double a) noexcept { return a * kDeg2Rad; }
inline int rad2ideg(double a) noexcept { return static_cast<int>(a * kRad2Deg); }
inline int rad2ideg_round(double a) noexcept { return static_cast<int>(std::rint(rad2deg(a))); }

inline double quantize(double v, double q) noexcept {
    return (q < kEps) ? v : (std::rint(v / q) * q);
}

inline double normalize_angle(double ang) noexcept {
    if (std::fabs(ang) > kTwoPi) {
        ang = std::fmod(ang, kTwoPi);
    }
    if (ang < -kPi) ang += kTwoPi;
    if (ang > kPi) ang -= kTwoPi;
    return ang;
}

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2() = default;
    constexpr Vec2(double x_, double y_) : x(x_), y(y_) {}

    static Vec2 from_polar(double r, double th) noexcept {
        return Vec2{r * std::cos(th), r * std::sin(th)};
    }

    constexpr void assign(double x_, double y_) noexcept { x = x_; y = y_; }

    [[nodiscard]] double r2() const noexcept { return x * x + y * y; }
    [[nodiscard]] double r() const noexcept { return std::sqrt(r2()); }
    [[nodiscard]] double th() const noexcept {
        return (x == 0.0 && y == 0.0) ? 0.0 : std::atan2(y, x);
    }

    [[nodiscard]] double distance2(const Vec2& o) const noexcept {
        const double dx = x - o.x;
        const double dy = y - o.y;
        return dx * dx + dy * dy;
    }
    [[nodiscard]] double distance(const Vec2& o) const noexcept {
        return std::sqrt(distance2(o));
    }

    Vec2& normalize(double length = 1.0) noexcept {
        *this *= (length / std::max(r(), kEps));
        return *this;
    }

    Vec2& rotate(double ang) noexcept {
        const double c = std::cos(ang);
        const double s = std::sin(ang);
        const double nx = x * c - y * s;
        const double ny = x * s + y * c;
        x = nx;
        y = ny;
        return *this;
    }

    [[nodiscard]] bool between(const Vec2& begin, const Vec2& end) const noexcept {
        if (begin.x > end.x) {
            return between(end, begin);
        }
        if (begin.x <= x && x <= end.x) {
            if (begin.y < end.y) {
                return begin.y <= y && y <= end.y;
            }
            return begin.y >= y && y >= end.y;
        }
        return false;
    }

    constexpr bool operator==(const Vec2& o) const noexcept { return x == o.x && y == o.y; }
    constexpr bool operator!=(const Vec2& o) const noexcept { return !(*this == o); }

    constexpr Vec2 operator-() const noexcept { return Vec2{-x, -y}; }
    constexpr Vec2 operator+(const Vec2& o) const noexcept { return Vec2{x + o.x, y + o.y}; }
    constexpr Vec2 operator-(const Vec2& o) const noexcept { return Vec2{x - o.x, y - o.y}; }
    constexpr Vec2 operator*(double s) const noexcept { return Vec2{x * s, y * s}; }
    constexpr Vec2 operator/(double s) const noexcept { return Vec2{x / s, y / s}; }

    constexpr Vec2& operator+=(const Vec2& o) noexcept { x += o.x; y += o.y; return *this; }
    constexpr Vec2& operator-=(const Vec2& o) noexcept { x -= o.x; y -= o.y; return *this; }
    constexpr Vec2& operator*=(double s) noexcept { x *= s; y *= s; return *this; }
    constexpr Vec2& operator/=(double s) noexcept { x /= s; y /= s; return *this; }
};

struct RectArea {
    double left = 0.0;
    double right = 0.0;
    double top = 0.0;
    double bottom = 0.0;

    static RectArea from_center_size(const Vec2& center, const Vec2& size) noexcept {
        return RectArea{
            center.x - size.x * 0.5,
            center.x + size.x * 0.5,
            center.y - size.y * 0.5,
            center.y + size.y * 0.5
        };
    }

    [[nodiscard]] bool in_area(const Vec2& p) const noexcept {
        return p.x >= left && p.x <= right && p.y >= top && p.y <= bottom;
    }

    [[nodiscard]] Vec2 nearest_h_edge(const Vec2& p) const noexcept {
        return Vec2{
            std::min(std::max(p.x, left), right),
            (std::fabs(p.y - top) < std::fabs(p.y - bottom)) ? top : bottom
        };
    }

    [[nodiscard]] Vec2 nearest_v_edge(const Vec2& p) const noexcept {
        return Vec2{
            (std::fabs(p.x - left) < std::fabs(p.x - right)) ? left : right,
            std::min(std::max(p.y, top), bottom)
        };
    }

    [[nodiscard]] Vec2 nearest_edge(const Vec2& p) const noexcept {
        if (std::min(std::fabs(p.x - left), std::fabs(p.x - right)) <
            std::min(std::fabs(p.y - top), std::fabs(p.y - bottom))) {
            return nearest_v_edge(p);
        }
        return nearest_h_edge(p);
    }
};

struct CircleArea {
    Vec2 center;
    double radius = 0.0;

    constexpr bool operator==(const CircleArea& o) const noexcept {
        return center == o.center && radius == o.radius;
    }
    constexpr bool operator!=(const CircleArea& o) const noexcept { return !(*this == o); }

    [[nodiscard]] bool in_area(const Vec2& p) const noexcept {
        return center.distance2(p) <= radius * radius;
    }

    [[nodiscard]] Vec2 nearest_edge(const Vec2& p) const noexcept {
        Vec2 dif = p - center;
        if (dif.x == 0.0 && dif.y == 0.0) {
            dif = Vec2{kEps, kEps};
        }
        dif.normalize(radius);
        return center + dif;
    }
};

inline CircleArea nearest_post(const Vec2& pos, double obj_size, double goal_width) noexcept {
    Vec2 post;
    if (pos.y > 0.0) {
        if (pos.x > 0.0) {
            post = Vec2{kPitchLength * 0.5 - kGoalPostRadius, goal_width * 0.5 + kGoalPostRadius};
        } else {
            post = Vec2{-kPitchLength * 0.5 + kGoalPostRadius, goal_width * 0.5 + kGoalPostRadius};
        }
    } else {
        if (pos.x > 0.0) {
            post = Vec2{kPitchLength * 0.5 - kGoalPostRadius, -goal_width * 0.5 - kGoalPostRadius};
        } else {
            post = Vec2{-kPitchLength * 0.5 + kGoalPostRadius, -goal_width * 0.5 - kGoalPostRadius};
        }
    }
    return CircleArea{post, kGoalPostRadius + obj_size};
}

inline bool intersect_segment_circle(
    const Vec2& begin,
    const Vec2& end,
    const CircleArea& circle,
    Vec2& inter
) noexcept {
    if (begin == end) {
        return false;
    }
    if ((begin - end).r() < (begin - circle.center).r() - circle.radius) {
        return false;
    }
    if (circle.center == Vec2{}) {
        const double dx = end.x - begin.x;
        const double dy = end.y - begin.y;
        const double dr = std::sqrt(dx * dx + dy * dy);
        const double D = begin.x * end.y - end.x * begin.y;
        double descrim = circle.radius * circle.radius * dr * dr - D * D;
        if (descrim <= 0.0) {
            return false;
        }
        descrim = std::sqrt(descrim);
        const double dr2 = dr * dr;
        const double x1 = (D * dy + dx * descrim) / dr2;
        const double x2 = (D * dy - dx * descrim) / dr2;
        const double y1 = (-D * dx + std::fabs(dy) * descrim) / dr2;
        const double y2 = (-D * dx - std::fabs(dy) * descrim) / dr2;

        Vec2 first;
        Vec2 second;
        if (dy < 0.0) {
            first = Vec2{x2, y1};
            second = Vec2{x1, y2};
        } else {
            first = Vec2{x1, y1};
            second = Vec2{x2, y2};
        }

        if (!first.between(begin, end) && !second.between(begin, end)) {
            return false;
        }
        if (!first.between(begin, end)) {
            inter = second;
            second = first;
        } else if (!second.between(begin, end)) {
            inter = first;
        } else {
            if ((begin - first).r() < (begin - second).r()) {
                inter = first;
            } else {
                inter = second;
                second = first;
            }
        }
        if (inter == begin && !second.between(begin, end)) {
            return false;
        }
        return true;
    }
    if (intersect_segment_circle(begin - circle.center, end - circle.center, CircleArea{Vec2{}, circle.radius}, inter)) {
        inter += circle.center;
        return true;
    }
    return false;
}

} // namespace lisan_al_gaib::sim
