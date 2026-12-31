#pragma once

#include "iso_common.hpp"
#include "iso_params.hpp"
#include "say_message_builder.hpp"
#include "view_mode.hpp"
#include "lisan_al_gaib/protocol/cmd_events.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace lisan_al_gaib::agent::iso {

class BodySensor;
class PlayerAgent;

// Command type tags matching rcsc::PlayerCommand::Type (ZERO s-expression classes)
struct PlayerCommand {
    enum Type {
        INIT = 0,
        RECONNECT,
        BYE,
        MOVE,
        DASH,
        TURN,
        KICK,
        CATCH,
        TACKLE,
        TURN_NECK,
        CHANGE_VIEW,
        CHANGE_FOCUS,
        SAY,
        POINTTO,
        ATTENTIONTO,
        CLANG,
        EAR,
        SENSE_BODY,
        SCORE,
        COMPRESSION,
        DONE,
        SYNCH_SEE,
        GAUSSIAN_SEE,
        ILLEGAL,
    };
};

// Lightweight typed pending command views (used by WorldModel::updateJustAfterDecision)
struct PendingBodyCmd {
    PlayerCommand::Type cmd_type = PlayerCommand::ILLEGAL;
    protocol::CmdPayload payload = protocol::CmdDone{};
    [[nodiscard]] PlayerCommand::Type type() const noexcept { return cmd_type; }
};

struct PendingChangeViewCmd {
    ViewWidth M_width = ViewWidth::NORMAL;
    ViewQuality M_quality = ViewQuality::HIGH;
    [[nodiscard]] ViewWidth width() const noexcept { return M_width; }
    [[nodiscard]] ViewQuality quality() const noexcept { return M_quality; }
};

struct PendingPointtoCmd {
    bool M_on = false;
    double M_dist = 0.0;
    double M_dir = 0.0;
    [[nodiscard]] bool isOn() const noexcept { return M_on; }
    [[nodiscard]] double dist() const noexcept { return M_dist; }
    [[nodiscard]] double dir() const noexcept { return M_dir; }
};

struct PendingAttentiontoCmd {
    enum SideType { OUR, OPP, NONE };
    SideType M_side = NONE;
    int M_number = 0;
    [[nodiscard]] bool isOn() const noexcept { return M_side != NONE; }
    [[nodiscard]] SideType side() const noexcept { return M_side; }
    [[nodiscard]] int number() const noexcept { return M_number; }
};

using PlayerAttentiontoCommand = PendingAttentiontoCmd;

struct PendingTurnNeckCmd {
    double M_moment = 0.0;
};

struct PendingChangeFocusCmd {
    double M_moment_dist = 0.0;
    double M_moment_dir = 0.0;
};

struct PendingSayCmd {
    std::string M_message;
};

// Typed ActionEffector (ZERO s-expressions, ZERO globals, exact wire_round_g6 fidelity)
class ActionEffector {
public:
    explicit ActionEffector(const PlayerAgent& agent);
    ~ActionEffector() = default;

    ActionEffector(const ActionEffector&) = delete;
    ActionEffector& operator=(const ActionEffector&) = delete;

    void resetAll();
    void reset();
    void incCommandCount(PlayerCommand::Type type);
    void checkCommandCount(const BodySensor& sense);
    void makeCommands(std::vector<protocol::CmdPayload>& out_cmds);
    void clearAllCommands();

    [[nodiscard]] const PendingBodyCmd* bodyCommand() const noexcept {
        return M_command_body ? &(*M_command_body) : nullptr;
    }
    [[nodiscard]] const PendingTurnNeckCmd* turnNeckCommand() const noexcept {
        return M_command_turn_neck ? &(*M_command_turn_neck) : nullptr;
    }
    [[nodiscard]] const PendingChangeViewCmd* changeViewCommand() const noexcept {
        return M_command_change_view ? &(*M_command_change_view) : nullptr;
    }
    [[nodiscard]] const PendingSayCmd* sayCommand() const noexcept {
        return M_command_say ? &(*M_command_say) : nullptr;
    }
    [[nodiscard]] const PendingPointtoCmd* pointtoCommand() const noexcept {
        return M_command_pointto ? &(*M_command_pointto) : nullptr;
    }
    [[nodiscard]] const PendingAttentiontoCmd* attentiontoCommand() const noexcept {
        return M_command_attentionto ? &(*M_command_attentionto) : nullptr;
    }

    void setKick(const double& power, const AngleDeg& rel_dir);
    void setDash(const double& power);
    void setDash(const double& power, const AngleDeg& rel_dir);
    void setDash(double left_power, AngleDeg left_dir, double right_power, AngleDeg right_dir);
    void setTurn(const AngleDeg& moment);
    void setCatch();
    void setMove(const double& x, const double& y);
    void setTackle(const double& power_or_dir, bool foul);

    void setTurnNeck(const AngleDeg& moment);
    void setChangeView(const ViewWidth& width);
    void setChangeFocus(double moment_dist, const AngleDeg& moment_dir);
    void addSayMessage(SayMessage* message);
    bool removeSayMessage(char header);
    void clearSayMessage();
    void setPointto(const double& x, const double& y);
    void setPointtoOff();
    void setAttentionto(SideID side, int unum);
    void setAttentiontoOff();

    [[nodiscard]] const GameTime& lastActionTime() const noexcept { return M_last_action_time; }
    [[nodiscard]] PlayerCommand::Type lastBodyCommandType() const noexcept { return M_last_body_command_type[0]; }
    [[nodiscard]] PlayerCommand::Type lastBodyCommandType(int i) const noexcept {
        return (0 <= i && i < 2) ? M_last_body_command_type[i] : M_last_body_command_type[0];
    }
    [[nodiscard]] bool doneTurnNeck() const noexcept { return M_done_turn_neck; }

    void getKickInfo(Vector2D* accel, Vector2D* accel_err) const noexcept {
        if (accel) *accel = M_kick_accel;
        if (accel_err) *accel_err = M_kick_accel_error;
    }
    void getTurnInfo(double* actual_turn, double* turn_err) const noexcept {
        if (actual_turn) *actual_turn = M_turn_actual;
        if (turn_err) *turn_err = M_turn_error;
    }
    void getDashInfo(Vector2D* accel, double* rotation, double* power, double* left_power = nullptr, double* right_power = nullptr) const noexcept {
        if (accel) *accel = M_dash_accel;
        if (rotation) *rotation = M_dash_rotation;
        if (power) *power = M_dash_power;
        if (left_power) *left_power = M_left_dash_power;
        if (right_power) *right_power = M_right_dash_power;
    }
    [[nodiscard]] double getDashPower() const noexcept { return M_dash_power; }
    [[nodiscard]] double getLeftDashPower() const noexcept { return M_left_dash_power; }
    [[nodiscard]] double getRightDashPower() const noexcept { return M_right_dash_power; }
    [[nodiscard]] const Vector2D& getMovePos() const noexcept { return M_move_pos; }
    [[nodiscard]] const GameTime& getCatchTime() const noexcept { return M_catch_time; }
    [[nodiscard]] double getTacklePower() const noexcept { return M_tackle_power; }
    [[nodiscard]] double getTackleDir() const noexcept { return M_tackle_dir; }
    [[nodiscard]] bool getTackleFoul() const noexcept { return M_tackle_foul; }
    [[nodiscard]] double getTurnNeckMoment() const noexcept { return M_turn_neck_moment; }
    [[nodiscard]] const std::string& getSayMessage() const noexcept { return M_say_message; }
    [[nodiscard]] int getSayMessageLength() const;
    [[nodiscard]] const Vector2D& getPointtoPos() const noexcept { return M_pointto_pos; }

    [[nodiscard]] AngleDeg queuedNextSelfBody() const;
    [[nodiscard]] Vector2D queuedNextSelfPos() const;
    [[nodiscard]] AngleDeg queuedNextMyBody() const { return queuedNextSelfBody(); }
    [[nodiscard]] Vector2D queuedNextMyPos() const { return queuedNextSelfPos(); }
    [[nodiscard]] bool queuedNextBallKickable() const;
    [[nodiscard]] Vector2D queuedNextBallPos() const;
    [[nodiscard]] Vector2D queuedNextBallVel() const;
    [[nodiscard]] AngleDeg queuedNextAngleFromBody(const Vector2D& target) const;
    [[nodiscard]] ViewWidth queuedNextViewWidth() const;
    [[nodiscard]] bool queuedNextCanSeeWithTurnNeck(const Vector2D& point, const double& angle_buf = 0.0) const;
    [[nodiscard]] int queuedNextSeeCycles() const;

private:
    void makeSayCommand();

    const PlayerAgent& M_agent;

    std::optional<PendingBodyCmd> M_command_body;
    std::optional<PendingTurnNeckCmd> M_command_turn_neck;
    std::optional<PendingChangeViewCmd> M_command_change_view;
    std::optional<PendingChangeFocusCmd> M_command_change_focus;
    std::optional<PendingSayCmd> M_command_say;
    std::optional<PendingPointtoCmd> M_command_pointto;
    std::optional<PendingAttentiontoCmd> M_command_attentionto;

    int M_command_counter[PlayerCommand::ILLEGAL + 1]{};
    GameTime M_last_action_time{0, 0};
    PlayerCommand::Type M_last_body_command_type[2]{PlayerCommand::ILLEGAL, PlayerCommand::ILLEGAL};
    bool M_done_turn_neck = false;

    Vector2D M_kick_accel{0.0, 0.0};
    Vector2D M_kick_accel_error{0.0, 0.0};
    double M_turn_actual = 0.0;
    double M_turn_error = 0.0;
    double M_dash_power = 0.0;
    double M_left_dash_power = 0.0;
    double M_right_dash_power = 0.0;
    Vector2D M_dash_accel{0.0, 0.0};
    double M_dash_rotation = 0.0;
    Vector2D M_move_pos{0.0, 0.0};
    GameTime M_catch_time{0, 0};
    double M_tackle_power = 0.0;
    double M_tackle_dir = 0.0;
    bool M_tackle_foul = false;
    double M_turn_neck_moment = 0.0;
    std::string M_say_message;
    std::vector<SayMessage::Ptr> M_say_message_cont;
    Vector2D M_pointto_pos{0.0, 0.0};
};

} // namespace lisan_al_gaib::agent::iso
