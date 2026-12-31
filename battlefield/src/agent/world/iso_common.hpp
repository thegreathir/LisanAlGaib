#pragma once

#include "lisan_al_gaib/agent/actor.hpp"
#include "lisan_al_gaib/agent/client_params.hpp"
#include "lisan_al_gaib/protocol/cmd_events.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

// Strictly stateless value/math/formation headers from librcsc (ZERO networking, ZERO singletons)
#include <rcsc/formation/formation.h>
#include <rcsc/formation/role_type.h>
#include <rcsc/game_mode.h>
#include <rcsc/game_time.h>
#include <rcsc/geom/angle_deg.h>
#include <rcsc/geom/circle_2d.h>
#include <rcsc/geom/line_2d.h>
#include <rcsc/geom/matrix_2d.h>
#include <rcsc/geom/polygon_2d.h>
#include <rcsc/geom/ray_2d.h>
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/sector_2d.h>
#include <rcsc/geom/segment_2d.h>
#include <rcsc/geom/size_2d.h>
#include <rcsc/geom/triangle_2d.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/voronoi_diagram.h>
#include <rcsc/math_util.h>
#include <rcsc/soccer_math.h>
#include <rcsc/types.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace lisan_al_gaib::agent::iso {

// Re-export strictly stateless rcsc math/geom/enum types into iso namespace
using rcsc::AngleDeg;
using rcsc::BallStatus;
using rcsc::Card;
using rcsc::Circle2D;
using rcsc::EPS;
using rcsc::Formation;
using rcsc::GameMode;
using rcsc::GameTime;
using rcsc::Hetero_Default;
using rcsc::Hetero_Unknown;
using rcsc::LEFT;
using rcsc::Line2D;
using rcsc::LineID;
using rcsc::Line_Bottom;
using rcsc::Line_Left;
using rcsc::Line_Right;
using rcsc::Line_Top;
using rcsc::Line_Unknown;
using rcsc::MAX_PLAYER;
using rcsc::MarkerID;
using rcsc::Marker_Unknown;
using rcsc::Matrix2D;
using rcsc::NEUTRAL;
using rcsc::NO_CARD;
using rcsc::PlayMode;
using rcsc::Polygon2D;
using rcsc::RED;
using rcsc::RIGHT;
using rcsc::Ray2D;
using rcsc::Rect2D;
using rcsc::RoleType;
using rcsc::Sector2D;
using rcsc::Segment2D;
using rcsc::SideID;
using rcsc::Size2D;
using rcsc::Triangle2D;
using rcsc::Unum_Unknown;
using rcsc::Vector2D;
using rcsc::VoronoiDiagram;
using rcsc::YELLOW;

using rcsc::bound;
using rcsc::calc_first_term_geom_series;
using rcsc::calc_first_term_geom_series_last;
using rcsc::calc_length_geom_series;
using rcsc::calc_sum_geom_series;
using rcsc::calc_first_term_geom_series;
using rcsc::calc_length_geom_series;
using rcsc::calc_sum_geom_series;
using rcsc::effective_turn;
using rcsc::inertia_final_distance;
using rcsc::inertia_final_point;
using rcsc::inertia_n_step_distance;
using rcsc::inertia_n_step_point;
using rcsc::inertia_n_step_travel;
using rcsc::min_max;
using rcsc::quantize;
using rcsc::round;
using rcsc::side_char;
using rcsc::side_str;
using rcsc::sign;
using rcsc::square;

// Import all Flag_* / Goal_* MarkerID enumerators
using rcsc::Flag_B0;
using rcsc::Flag_BL10;
using rcsc::Flag_BL20;
using rcsc::Flag_BL30;
using rcsc::Flag_BL40;
using rcsc::Flag_BL50;
using rcsc::Flag_BR10;
using rcsc::Flag_BR20;
using rcsc::Flag_BR30;
using rcsc::Flag_BR40;
using rcsc::Flag_BR50;
using rcsc::Flag_C;
using rcsc::Flag_CB;
using rcsc::Flag_CT;
using rcsc::Flag_GLB;
using rcsc::Flag_GLT;
using rcsc::Flag_GRB;
using rcsc::Flag_GRT;
using rcsc::Flag_L0;
using rcsc::Flag_LB;
using rcsc::Flag_LB10;
using rcsc::Flag_LB20;
using rcsc::Flag_LB30;
using rcsc::Flag_LT;
using rcsc::Flag_LT10;
using rcsc::Flag_LT20;
using rcsc::Flag_LT30;
using rcsc::Flag_PLB;
using rcsc::Flag_PLC;
using rcsc::Flag_PLT;
using rcsc::Flag_PRB;
using rcsc::Flag_PRC;
using rcsc::Flag_PRT;
using rcsc::Flag_R0;
using rcsc::Flag_RB;
using rcsc::Flag_RB10;
using rcsc::Flag_RB20;
using rcsc::Flag_RB30;
using rcsc::Flag_RT;
using rcsc::Flag_RT10;
using rcsc::Flag_RT20;
using rcsc::Flag_RT30;
using rcsc::Flag_T0;
using rcsc::Flag_TL10;
using rcsc::Flag_TL20;
using rcsc::Flag_TL30;
using rcsc::Flag_TL40;
using rcsc::Flag_TL50;
using rcsc::Flag_TR10;
using rcsc::Flag_TR20;
using rcsc::Flag_TR30;
using rcsc::Flag_TR40;
using rcsc::Flag_TR50;
using rcsc::Goal_L;
using rcsc::Goal_R;

// Import PlayMode enumerators
using rcsc::PM_AfterGoal_Left;
using rcsc::PM_AfterGoal_Right;
using rcsc::PM_Back_Pass_Left;
using rcsc::PM_Back_Pass_Right;
using rcsc::PM_BeforeKickOff;
using rcsc::PM_CatchFault_Left;
using rcsc::PM_CatchFault_Right;
using rcsc::PM_CornerKick_Left;
using rcsc::PM_CornerKick_Right;
using rcsc::PM_Drop_Ball;
using rcsc::PM_FirstHalfOver;
using rcsc::PM_Foul_BallOut_Left;
using rcsc::PM_Foul_BallOut_Right;
using rcsc::PM_Foul_Charge_Left;
using rcsc::PM_Foul_Charge_Right;
using rcsc::PM_Foul_MultipleAttacker_Left;
using rcsc::PM_Foul_MultipleAttacker_Right;
using rcsc::PM_Foul_Push_Left;
using rcsc::PM_Foul_Push_Right;
using rcsc::PM_FreeKick_Left;
using rcsc::PM_FreeKick_Right;
using rcsc::PM_GoalKick_Left;
using rcsc::PM_GoalKick_Right;
using rcsc::PM_Human;
using rcsc::PM_Illegal_Defense_Left;
using rcsc::PM_Illegal_Defense_Right;
using rcsc::PM_IndFreeKick_Left;
using rcsc::PM_IndFreeKick_Right;
using rcsc::PM_KickIn_Left;
using rcsc::PM_KickIn_Right;
using rcsc::PM_KickOff_Left;
using rcsc::PM_KickOff_Right;
using rcsc::PM_MAX;
using rcsc::PM_Null;
using rcsc::PM_OffSide_Left;
using rcsc::PM_OffSide_Right;
using rcsc::PM_PK_Left;
using rcsc::PM_PK_Right;
using rcsc::PM_Pause;
using rcsc::PM_PenaltyMiss_Left;
using rcsc::PM_PenaltyMiss_Right;
using rcsc::PM_PenaltyReady_Left;
using rcsc::PM_PenaltyReady_Right;
using rcsc::PM_PenaltyScore_Left;
using rcsc::PM_PenaltyScore_Right;
using rcsc::PM_PenaltySetup_Left;
using rcsc::PM_PenaltySetup_Right;
using rcsc::PM_PenaltyTaken_Left;
using rcsc::PM_PenaltyTaken_Right;
using rcsc::PM_PlayOn;
using rcsc::PM_TimeOver;

// Wire-conversion fidelity helper: matches librcsc std::ostringstream default precision (%.6g) in C locale.
inline double wire_round_g6(double v) noexcept {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    return std::strtod(buf, nullptr);
}

// Zero-overhead, zero-global, zero-I/O logger stub replacing rcsc::dlog
struct Logger {
    static constexpr std::int32_t LEVEL_ANY = 0;
    static constexpr std::int32_t SYSTEM = 0;
    static constexpr std::int32_t SENSOR = 0;
    static constexpr std::int32_t WORLD = 0;
    static constexpr std::int32_t ACTION = 0;
    static constexpr std::int32_t INTERCEPT = 0;
    static constexpr std::int32_t KICK = 0;
    static constexpr std::int32_t HOLD = 0;
    static constexpr std::int32_t DRIBBLE = 0;
    static constexpr std::int32_t PASS = 0;
    static constexpr std::int32_t CROSS = 0;
    static constexpr std::int32_t SHOOT = 0;
    static constexpr std::int32_t CLEAR = 0;
    static constexpr std::int32_t BLOCK = 0;
    static constexpr std::int32_t MARK = 0;
    static constexpr std::int32_t POSITIONING = 0;
    static constexpr std::int32_t ROLE = 0;
    static constexpr std::int32_t PLAN = 0;
    static constexpr std::int32_t TEAM = 0;
    static constexpr std::int32_t COMMUNICATION = 0;
    static constexpr std::int32_t ANALYZER = 0;
    static constexpr std::int32_t ACTION_CHAIN = 0;
    static constexpr std::int32_t TRAINING = 0;

    [[nodiscard]] constexpr bool isEnabled(std::int32_t) const noexcept { return false; }
    template <typename... Args>
    constexpr void addText(std::int32_t, const char*, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addLine(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addCircle(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addArc(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addSector(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addRect(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addTriangle(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addMessage(std::int32_t, Args&&...) const noexcept {}
    template <typename... Args>
    constexpr void addPoint(std::int32_t, Args&&...) const noexcept {}
    constexpr void flush() const noexcept {}
};

inline constexpr Logger dlog{};

// Zero-overhead, zero-socket DebugClient stub
struct DebugClient {
    template <typename... Args>
    constexpr void addMessage(const char*, Args&&...) noexcept {}
    template <typename... Args>
    constexpr void setTarget(Args&&...) noexcept {}
    template <typename... Args>
    constexpr void addLine(Args&&...) noexcept {}
    template <typename... Args>
    constexpr void addCircle(Args&&...) noexcept {}
    template <typename... Args>
    constexpr void addRectangle(Args&&...) noexcept {}
    template <typename... Args>
    constexpr void addTriangle(Args&&...) noexcept {}
    template <typename... Args>
    constexpr void addSelfComment(Args&&...) noexcept {}
    constexpr void clear() noexcept {}
};

// Pure in-memory PlayerConfig (ZERO ConfFileParser/CmdLineParser/networking)
class PlayerConfig {
public:
    PlayerConfig() = default;

    void apply(const PlayerActorConfig& cfg) {
        team_name_ = cfg.team_name;
        version_ = cfg.version;
        goalie_ = cfg.goalie;
        synch_see_ = cfg.synch_see;
        use_communication_ = cfg.use_communication;
        hear_opponent_audio_ = cfg.hear_opponent_audio;
        audio_shift_ = cfg.audio_shift;
        normal_view_time_thr_ = cfg.normal_view_time_thr;
        compression_ = cfg.compression;
    }

    [[nodiscard]] const std::string& teamName() const noexcept { return team_name_; }
    [[nodiscard]] double version() const noexcept { return version_; }
    [[nodiscard]] bool goalie() const noexcept { return goalie_; }
    [[nodiscard]] bool synchSee() const noexcept { return synch_see_; }
    [[nodiscard]] bool gaussianSee() const noexcept { return false; }
    [[nodiscard]] bool useCommunication() const noexcept { return use_communication_; }
    [[nodiscard]] bool hearOpponentAudio() const noexcept { return hear_opponent_audio_; }
    [[nodiscard]] bool useFullstate() const noexcept { return false; }
    [[nodiscard]] bool debugFullstate() const noexcept { return false; }
    [[nodiscard]] int audioShift() const noexcept { return audio_shift_; }
    [[nodiscard]] int normalViewTimeThr() const noexcept { return normal_view_time_thr_; }
    [[nodiscard]] int compression() const noexcept { return compression_; }
    [[nodiscard]] int clangMin() const noexcept { return clang_min_; }
    [[nodiscard]] int clangMax() const noexcept { return clang_max_; }
    [[nodiscard]] int playerNumber() const noexcept { return player_number_; }
    void setPlayerNumber(int n) noexcept { player_number_ = n; }
    [[nodiscard]] int maxWaitMsec() const noexcept { return 30; }
    [[nodiscard]] int waitTimeThrSynchView() const noexcept { return 30; }
    [[nodiscard]] int waitTimeThrNoSynchView() const noexcept { return 40; }
    [[nodiscard]] bool debug() const noexcept { return false; }
    [[nodiscard]] bool offlineLogging() const noexcept { return false; }
    [[nodiscard]] bool debugServerConnect() const noexcept { return false; }
    [[nodiscard]] bool debugServerLogging() const noexcept { return false; }

    [[nodiscard]] int selfPosCountThr() const noexcept { return 20; }
    [[nodiscard]] int selfVelCountThr() const noexcept { return 10; }
    [[nodiscard]] int selfFaceCountThr() const noexcept { return 5; }
    [[nodiscard]] int ballPosCountThr() const noexcept { return 10; }
    [[nodiscard]] int ballRPosCountThr() const noexcept { return 5; }
    [[nodiscard]] int ballVelCountThr() const noexcept { return 10; }
    [[nodiscard]] int playerPosCountThr() const noexcept { return 30; }
    [[nodiscard]] int playerVelCountThr() const noexcept { return 5; }
    [[nodiscard]] int playerFaceCountThr() const noexcept { return 2; }

private:
    std::string team_name_ = "HELIOS_base";
    double version_ = 18.0;
    bool goalie_ = false;
    bool synch_see_ = true;
    bool use_communication_ = true;
    bool hear_opponent_audio_ = false;
    int audio_shift_ = 0;
    int normal_view_time_thr_ = 20;
    int compression_ = -1;
    int clang_min_ = 7;
    int clang_max_ = 8;
    int player_number_ = 0;
};

struct TimeStamp {
    std::uint64_t seq = 0;
    void setNow() noexcept {}
    void setSeq(std::uint64_t s) noexcept { seq = s; }
    void reset() noexcept { seq = 0; }
    [[nodiscard]] bool isValid() const noexcept { return seq > 0; }
    [[nodiscard]] double elapsedSince(const TimeStamp&) const noexcept { return 0.0; }
    bool operator<(const TimeStamp& rhs) const noexcept { return seq < rhs.seq; }
    bool operator>(const TimeStamp& rhs) const noexcept { return seq > rhs.seq; }
    bool operator==(const TimeStamp& rhs) const noexcept { return seq == rhs.seq; }
    bool operator!=(const TimeStamp& rhs) const noexcept { return seq != rhs.seq; }
};

struct Timer {
    [[nodiscard]] double elapsedReal() const noexcept { return 0.0; }
    void restart() noexcept {}
};

struct HearMessage {
    int unum_ = Unum_Unknown;
    double dir_ = 0.0;
    std::string str_;
};

} // namespace lisan_al_gaib::agent::iso
