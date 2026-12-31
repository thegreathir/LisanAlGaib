#pragma once

#include "iso_params.hpp"
#include "lisan_al_gaib/protocol/types.hpp"

#include <string>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

class ViewWidth {
public:
    enum Type {
        NARROW = 60,
        NORMAL = 120,
        WIDE = 180,
        ILLEGAL = 0,
    };

    ViewWidth() = default;
    ViewWidth(Type t) noexcept : M_type(t) {}

    ViewWidth& operator=(Type t) noexcept { M_type = t; return *this; }
    operator Type() const noexcept { return M_type; }
    [[nodiscard]] Type type() const noexcept { return M_type; }

    bool operator==(const ViewWidth& w) const noexcept { return M_type == w.M_type; }
    bool operator==(Type t) const noexcept { return M_type == t; }
    bool operator!=(const ViewWidth& w) const noexcept { return M_type != w.M_type; }
    bool operator!=(Type t) const noexcept { return M_type != t; }

    const ViewWidth& operator++() noexcept {
        if (M_type == NARROW) M_type = NORMAL;
        else if (M_type == NORMAL) M_type = WIDE;
        else M_type = ILLEGAL;
        return *this;
    }
    ViewWidth operator++(int) noexcept {
        ViewWidth old = *this;
        ++(*this);
        return old;
    }
    const ViewWidth& operator--() noexcept {
        if (M_type == NARROW) M_type = ILLEGAL;
        else if (M_type == NORMAL) M_type = NARROW;
        else if (M_type == WIDE) M_type = NORMAL;
        else M_type = WIDE;
        return *this;
    }
    ViewWidth operator--(int) noexcept {
        ViewWidth old = *this;
        --(*this);
        return old;
    }

    [[nodiscard]] double width(const ServerParam& sp, bool synch_see = true) const noexcept {
        return width(M_type, sp, synch_see);
    }

    // Convenience overload when synch_see default geometry applies (60/120/180 deg)
    [[nodiscard]] double width() const noexcept {
        switch (M_type) {
            case NARROW: return 60.0;
            case NORMAL: return 120.0;
            case WIDE: return 180.0;
            default: return 120.0;
        }
    }

    [[nodiscard]] static double width(Type type) noexcept {
        switch (type) {
            case NARROW: return 60.0;
            case NORMAL: return 120.0;
            case WIDE: return 180.0;
            default: return 120.0;
        }
    }

    [[nodiscard]] static double width(Type type, const ServerParam& sp, bool synch_see) noexcept {
        if (synch_see) {
            const double r = static_cast<double>(sp.simulatorStep()) / static_cast<double>(sp.sendStep());
            switch (type) {
                case NARROW: return sp.visibleAngle() * r;
                case NORMAL: return sp.visibleAngle() * 2.0 * r;
                case WIDE: return sp.visibleAngle() * 3.0 * r;
                default: return sp.visibleAngle() * 2.0 * r;
            }
        }
        switch (type) {
            case NARROW: return sp.visibleAngle() * 0.5;
            case NORMAL: return sp.visibleAngle();
            case WIDE: return sp.visibleAngle() * 2.0;
            default: return sp.visibleAngle();
        }
    }

    [[nodiscard]] std::string str() const {
        switch (M_type) {
            case NARROW: return "narrow";
            case NORMAL: return "normal";
            case WIDE: return "wide";
            default: return "normal";
        }
    }

    [[nodiscard]] static ViewWidth from_protocol(protocol::ViewWidth w) noexcept {
        switch (w) {
            case protocol::ViewWidth::Narrow: return NARROW;
            case protocol::ViewWidth::Normal: return NORMAL;
            case protocol::ViewWidth::Wide: return WIDE;
        }
        return NORMAL;
    }

    [[nodiscard]] protocol::ViewWidth to_protocol() const noexcept {
        switch (M_type) {
            case NARROW: return protocol::ViewWidth::Narrow;
            case WIDE: return protocol::ViewWidth::Wide;
            default: return protocol::ViewWidth::Normal;
        }
    }

private:
    Type M_type = NORMAL;
};

class ViewQuality {
public:
    enum Type {
        HIGH,
        LOW,
        ILLEGAL,
    };

    ViewQuality() = default;
    ViewQuality(Type t) noexcept : M_type(t) {}

    ViewQuality& operator=(Type t) noexcept { M_type = t; return *this; }
    operator Type() const noexcept { return M_type; }
    [[nodiscard]] Type type() const noexcept { return M_type; }

    bool operator==(const ViewQuality& q) const noexcept { return M_type == q.M_type; }
    bool operator==(Type t) const noexcept { return M_type == t; }
    bool operator!=(const ViewQuality& q) const noexcept { return M_type != q.M_type; }
    bool operator!=(Type t) const noexcept { return M_type != t; }

    [[nodiscard]] std::string str() const {
        return (M_type == LOW) ? "low" : "high";
    }

    [[nodiscard]] static ViewQuality from_protocol(protocol::ViewQuality q) noexcept {
        return (q == protocol::ViewQuality::Low) ? LOW : HIGH;
    }

    [[nodiscard]] protocol::ViewQuality to_protocol() const noexcept {
        return (M_type == LOW) ? protocol::ViewQuality::Low : protocol::ViewQuality::High;
    }

private:
    Type M_type = HIGH;
};

} // namespace lisan_al_gaib::agent::iso
