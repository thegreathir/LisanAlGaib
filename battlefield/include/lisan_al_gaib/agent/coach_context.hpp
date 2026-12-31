#pragma once

#include "lisan_al_gaib/agent/client_params.hpp"
#include "lisan_al_gaib/protocol/obs_events.hpp"

#include <rcsc/geom/angle_deg.h>
#include <rcsc/geom/vector_2d.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace lisan_al_gaib::agent {

struct CoachBallObject {
    rcsc::Vector2D pos{0.0, 0.0};
    rcsc::Vector2D vel{0.0, 0.0};

    void set_value(double x, double y, double vx, double vy) noexcept {
        pos.assign(x, y);
        vel.assign(vx, vy);
    }
    void reverse_side() noexcept {
        pos.reverse();
        vel.reverse();
    }
};

struct CoachPlayerObject {
    SideId side = SideId::Neutral;
    int unum = kUnumUnknown;
    bool goalie = false;
    int type = kHeteroUnknown;
    const AgentPlayerType* player_type = nullptr;

    rcsc::Vector2D pos = rcsc::Vector2D::INVALIDATED;
    rcsc::Vector2D vel{0.0, 0.0};
    rcsc::AngleDeg body{0.0};
    rcsc::AngleDeg face{0.0};

    AgentStaminaModel stamina;
    int pointto_cycle = 0;
    rcsc::AngleDeg pointto_angle{0.0};
    bool kicking = false;
    int tackle_cycle = 0;
    int charged_cycle = 0;
    CardType card = CardType::NoCard;
    int ball_reach_step = 1000;

    void init_default(const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
    void set_player_type(int new_type, const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
    void change_player_type(int new_type, const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
    void update_from_seen(const CoachPlayerObject& seen, const AgentServerParams& sp);
    void recover_stamina(const AgentServerParams& sp);
    void reverse_side() noexcept {
        pos.reverse();
        vel.reverse();
        body += 180.0;
        face += 180.0;
        if (pointto_cycle > 0) {
            pointto_angle += 180.0;
        }
    }
    [[nodiscard]] bool is_pointing() const noexcept { return pointto_cycle > 0; }
    [[nodiscard]] bool is_tackling() const noexcept { return tackle_cycle > 0; }
};

struct CoachAudioMemory {
    struct StaminaEntry {
        int sender = kUnumUnknown;
        double rate = 0.0;
    };
    struct RecoveryEntry {
        int sender = kUnumUnknown;
        double rate = 0.0;
    };
    struct StaminaCapacityEntry {
        int sender = kUnumUnknown;
        double rate = 0.0;
    };

    GameTime stamina_time{-1, 0};
    std::vector<StaminaEntry> stamina;

    GameTime recovery_time{-1, 0};
    std::vector<RecoveryEntry> recovery;

    GameTime stamina_capacity_time{-1, 0};
    std::vector<StaminaCapacityEntry> stamina_capacity;

    void set_stamina(int sender, double rate, const GameTime& current);
    void set_recovery(int sender, double rate, const GameTime& current);
    void set_stamina_capacity(int sender, double rate, const GameTime& current);

    void parse_teammate_say(
        int sender,
        std::string_view message,
        const GameTime& current,
        const AgentAudioCodec& codec
    );
};

struct CoachVisualData {
    GameTime time{-1, 0};
    std::string team_name_left;
    std::string team_name_right;
    CoachBallObject ball;
    std::vector<CoachPlayerObject> players;

    void parse_from_obs(
        const protocol::ObsSeeGlobal& obs,
        const GameTime& current,
        const AgentServerParams& sp,
        const AgentPlayerTypeSet& pts
    );
};

struct CoachWorldState {
    SideId our_side = SideId::Neutral;
    GameTime time{-1, 0};
    AgentGameMode game_mode;
    CoachBallObject ball;

    std::vector<CoachPlayerObject> player_storage;
    std::vector<const CoachPlayerObject*> all_players;
    std::vector<const CoachPlayerObject*> teammates;
    std::vector<const CoachPlayerObject*> opponents;
    std::array<CoachPlayerObject*, 11> teammate_array{};
    std::array<CoachPlayerObject*, 11> opponent_array{};

    void build_from_visual(
        const CoachVisualData& visual,
        SideId side,
        const GameTime& current_time,
        const AgentGameMode& current_mode,
        const CoachWorldState* prev_state,
        const AgentServerParams& sp,
        const AgentPlayerTypeSet& pts
    );

    [[nodiscard]] const CoachPlayerObject* get_player(SideId side, int unum) const noexcept;
    [[nodiscard]] const CoachPlayerObject* teammate(int unum) const noexcept {
        return (1 <= unum && unum <= 11) ? teammate_array[static_cast<std::size_t>(unum - 1)] : nullptr;
    }
    [[nodiscard]] const CoachPlayerObject* opponent(int unum) const noexcept {
        return (1 <= unum && unum <= 11) ? opponent_array[static_cast<std::size_t>(unum - 1)] : nullptr;
    }
    void set_teammate_player_type(int unum, int type, const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
    void set_opponent_player_type(int unum, int type, const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
    void set_card(SideId side, int unum, CardType card);
    void update_player_stamina(const CoachAudioMemory& audio, const AgentServerParams& sp);
    void update_intercept_table(const AgentServerParams& sp, const AgentPlayerTypeSet& pts);
};

class CoachPlayerTypeAnalyzer {
public:
    struct Data {
        bool turned = false;
        double rotation = 0.0;
        bool kicked = false;
        bool tackling = false;
        bool maybe_referee = false;
        bool maybe_collide = false;
        bool maybe_kick = false;
        rcsc::Vector2D pos = rcsc::Vector2D::INVALIDATED;
        rcsc::Vector2D vel{0.0, 0.0};
        double body = -360.0;
        std::vector<int> invalid_flags;
        int type = kHeteroDefault;

        void set_default_type(int player_types);
        void set_unknown_type(int player_types);
    };

    void reset_all(int player_types);
    void reset_opponent(int unum, int player_types);

    void update(
        const CoachWorldState& state,
        const AgentGameMode& game_mode,
        SideId our_side,
        int client_version,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );

    [[nodiscard]] int player_type_id(int unum) const noexcept {
        return (1 <= unum && unum <= 11) ? opponent_data_[static_cast<std::size_t>(unum - 1)].type : kHeteroUnknown;
    }

private:
    void update_last_data(const CoachWorldState& state);
    void analyze(
        const CoachWorldState& state,
        const AgentGameMode& game_mode,
        SideId our_side,
        int client_version,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void check_turn(const CoachWorldState& state);
    void check_tackle(const CoachWorldState& state);
    void check_referee(const CoachWorldState& state, const AgentGameMode& game_mode, SideId our_side, const AgentServerParams& sp);
    void check_collisions(const CoachWorldState& state, const AgentServerParams& sp);
    void check_kick(
        const CoachWorldState& state,
        int client_version,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void check_player_decay(
        const CoachWorldState& state,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void check_player_speed_max(
        const CoachWorldState& state,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void check_turn_moment(
        const CoachWorldState& state,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );

    GameTime updated_time_{-1, 0};
    int playmode_id_ = 0; // PM_BeforeKickOff
    CoachBallObject prev_ball_;
    std::array<Data, 11> teammate_data_;
    std::array<Data, 11> opponent_data_;
    std::vector<int> opponent_type_used_count_;
    // Instance-owned replacement for PlayerTypeAnalyzer::checkKick static S_max_kickable_area2
    double max_kickable_area2_ = -1.0;
};

struct CoachWorldModel {
    int client_version = 0;
    GameTime time{-1, 0};
    GameTime see_time{-1, 0};
    SideId our_side = SideId::Neutral;
    std::string our_team_name;
    std::string their_team_name;
    AgentGameMode game_mode;

    std::shared_ptr<CoachWorldState> current_state;
    std::shared_ptr<CoachWorldState> previous_state;
    CoachAudioMemory audio_memory;
    CoachPlayerTypeAnalyzer analyzer;

    std::array<int, 11> our_player_type_id{};
    std::array<int, 11> their_player_type_id{};
    std::vector<int> our_player_type_used_count;
    std::vector<int> their_player_type_used_count;
    std::vector<int> available_player_type_id;
    std::array<CardType, 11> our_card{};
    std::array<CardType, 11> their_card{};

    int our_substitute_count = 0;
    int their_substitute_count = 0;
    std::int64_t last_playon_start = 0;
    std::int64_t clang_capacity_update_time = -1;
    int freeform_allowed_count = 128;
    int freeform_send_count = 0;

    void reset(const AgentServerParams& sp, const AgentPlayerParams& pp);
    void init(const std::string& team_name, SideId side, int version);
    void set_server_param(const AgentServerParams& sp);
    void set_player_param(const AgentPlayerParams& pp);
    void set_team_name(SideId side, const std::string& name);
    void change_player_type(SideId side, int unum, int type, const AgentPlayerParams& pp);
    void set_card(SideId side, int unum, CardType card);
    void update_game_mode(const AgentGameMode& gm, const GameTime& current);
    void update_after_see_global(
        const CoachVisualData& visual,
        const GameTime& current,
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void update_just_before_decision(const GameTime& current, const AgentServerParams& sp);
    [[nodiscard]] bool can_send_freeform(const AgentServerParams& sp) const noexcept;
    void inc_freeform_send_count() noexcept { ++freeform_send_count; }

private:
    void update_team_names(const CoachVisualData& visual);
    void update_player_type(
        const AgentServerParams& sp,
        const AgentPlayerParams& pp,
        const AgentPlayerTypeSet& pts
    );
    void update_clang_and_freeform_capacity(const AgentServerParams& sp);
};

} // namespace lisan_al_gaib::agent
