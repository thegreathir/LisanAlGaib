#pragma once

#include "iso_common.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <limits>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

namespace lisan_al_gaib::agent::iso {

// Typed VisualSensor populated directly from protocol::ObsSee (ZERO s-expressions)
class VisualSensor {
public:
    static constexpr double DIST_ERR = std::numeric_limits<double>::max();
    static constexpr double DIR_ERR = -360.0;

    enum ObjectType {
        Obj_Goal,
        Obj_Goal_Behind,
        Obj_Marker,
        Obj_Marker_Behind,
        Obj_Line,
        Obj_Ball,
        Obj_Player,
        Obj_Unknown
    };

    struct PolarT {
        double dist_ = VisualSensor::DIST_ERR;
        double dir_ = VisualSensor::DIR_ERR;
        void reset() {
            dist_ = VisualSensor::DIST_ERR;
            dir_ = VisualSensor::DIR_ERR;
        }
    };

    struct MovableT : public PolarT {
        bool has_vel_ = false;
        double dist_chng_ = 0.0;
        double dir_chng_ = 0.0;
        void reset() {
            PolarT::reset();
            has_vel_ = false;
            dist_chng_ = 0.0;
            dir_chng_ = 0.0;
        }
    };

    struct LineT : public PolarT {
        LineID id_ = Line_Unknown;
        void reset() {
            PolarT::reset();
            id_ = Line_Unknown;
        }
    };

    struct MarkerT : public PolarT {
        ObjectType object_type_ = VisualSensor::Obj_Unknown;
        MarkerID id_ = Marker_Unknown;
        void reset() {
            PolarT::reset();
            object_type_ = VisualSensor::Obj_Unknown;
            id_ = Marker_Unknown;
        }
    };

    struct BallT : public MovableT {};

    struct PlayerT : public MovableT {
        int unum_ = Unum_Unknown;
        bool goalie_ = false;
        double body_ = VisualSensor::DIR_ERR;
        double face_ = VisualSensor::DIR_ERR;
        double arm_ = VisualSensor::DIR_ERR;
        bool kicking_ = false;
        bool tackle_ = false;
        void reset() {
            MovableT::reset();
            unum_ = Unum_Unknown;
            goalie_ = false;
            body_ = VisualSensor::DIR_ERR;
            face_ = VisualSensor::DIR_ERR;
            arm_ = VisualSensor::DIR_ERR;
            kicking_ = false;
            tackle_ = false;
        }
    };

    using MarkerMap = std::unordered_map<std::string, MarkerID>;
    using BallCont = std::vector<BallT>;
    using MarkerCont = std::list<MarkerT>;
    using LineCont = std::list<LineT>;
    using PlayerCont = std::list<PlayerT>;

    VisualSensor();

    void reset();

    void from_obs(
        const protocol::ObsSee& obs,
        const std::string& team_name,
        const GameTime& current
    );

    [[nodiscard]] const std::string& theirTeamName() const noexcept { return M_their_team_name; }
    [[nodiscard]] const GameTime& time() const noexcept { return M_time; }
    [[nodiscard]] const BallCont& balls() const noexcept { return M_balls; }
    [[nodiscard]] const MarkerCont& markers() const noexcept { return M_markers; }
    [[nodiscard]] const MarkerCont& behindMarkers() const noexcept { return M_behind_markers; }
    [[nodiscard]] const LineCont& lines() const noexcept { return M_lines; }
    [[nodiscard]] const PlayerCont& teammates() const noexcept { return M_teammates; }
    [[nodiscard]] const PlayerCont& unknownTeammates() const noexcept { return M_unknown_teammates; }
    [[nodiscard]] const PlayerCont& opponents() const noexcept { return M_opponents; }
    [[nodiscard]] const PlayerCont& unknownOpponents() const noexcept { return M_unknown_opponents; }
    [[nodiscard]] const PlayerCont& unknownPlayers() const noexcept { return M_unknown_players; }

private:
    void clearAll();

    GameTime M_time{-1, 0};
    std::string M_their_team_name;
    MarkerMap M_marker_map;

    BallCont M_balls;
    MarkerCont M_markers;
    MarkerCont M_behind_markers;
    LineCont M_lines;
    PlayerCont M_teammates;
    PlayerCont M_unknown_teammates;
    PlayerCont M_opponents;
    PlayerCont M_unknown_opponents;
    PlayerCont M_unknown_players;
};

} // namespace lisan_al_gaib::agent::iso
