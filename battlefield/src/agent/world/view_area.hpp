#pragma once

#include "iso_common.hpp"

#include <deque>

namespace lisan_al_gaib::agent::iso {

class ViewArea {
private:
    double M_view_width = -1.0;
    Vector2D M_origin = Vector2D::INVALIDATED;
    AngleDeg M_angle = 0.0;
    GameTime M_time{-1, 0};

public:
    ViewArea() = default;
    explicit ViewArea(const GameTime& time) : M_time(time) {}
    ViewArea(double view_width, const Vector2D& origin, const AngleDeg& angle, const GameTime& time)
        : M_view_width(view_width), M_origin(origin), M_angle(angle), M_time(time) {}

    [[nodiscard]] bool isValid() const noexcept { return M_view_width > 0.0 && M_origin.isValid(); }
    [[nodiscard]] double viewWidth() const noexcept { return M_view_width; }
    [[nodiscard]] const Vector2D& origin() const noexcept { return M_origin; }
    [[nodiscard]] const AngleDeg& angle() const noexcept { return M_angle; }
    [[nodiscard]] const GameTime& time() const noexcept { return M_time; }

    [[nodiscard]] bool contains(
        const Vector2D& point,
        const double& dir_thr,
        const double& visible_dist2
    ) const {
        if (!isValid()) return false;
        const Vector2D rpos = point - M_origin;
        if (rpos.r2() < visible_dist2) {
            return true;
        }
        return (rpos.th() - M_angle).abs() < M_view_width * 0.5 - dir_thr;
    }
};

using ViewAreaCont = std::deque<ViewArea>;

} // namespace lisan_al_gaib::agent::iso
