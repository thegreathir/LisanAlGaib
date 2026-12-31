#pragma once

#include "intercept.hpp"
#include "iso_common.hpp"
#include "iso_params.hpp"
#include "view_mode.hpp"
#include "lisan_al_gaib/agent/formation_set.hpp"
#include "lisan_al_gaib/agent/kick_table_data.hpp"

#include <memory>
#include <vector>

namespace lisan_al_gaib::agent::iso {

// Forward declarations of per-player isolated HELIOS managers (owned by PlayerRuntimeCtx)
class Strategy;
class FieldAnalyzer;
class ActionChainHolder;
class KickTable;
class ShootGenerator;
class ShortDribbleGenerator;
class CrossGenerator;
class ClearGenerator;
class SelfPassGenerator;
class StrictCheckPassGenerator;
class TackleGenerator;
class Intercept;

// Holds ALL per-player action/behavior caches that were function-local statics in helios-base.
// Reset completely on PlayerRuntimeCtx::reset(), guaranteeing 100% isolation across players & matches.
struct PlayerActionCaches {
    // Bhv_BasicTackle
    GameTime tackle_update_time{0, 0};
    AngleDeg tackle_best_angle{0.0};
    bool tackle_result = false;

    // Bhv_GoalieFreeKick
    bool goalie_fk_first_move = false;
    bool goalie_fk_second_move = false;
    int goalie_fk_second_wait_count = 0;

    // Bhv_PrepareSetPlayKick
    int setplay_rest_wait_cycle = -1;

    // Bhv_PassKickFindReceiver
    GameTime pass_kick_update_time{0, 0};
    Vector2D pass_kick_best_ball_vel{0.0, 0.0};

    // Body_ClearBall2009
    GameTime clear_ball_update_time{0, 0};
    AngleDeg clear_ball_last_angle{0.0};

    // Body_AdvanceBall2009
    GameTime advance_ball_last_calc_time{0, 0};
    AngleDeg advance_ball_cached_best_angle{0.0};

    // Body_HoldBall2008
    GameTime hold_ball_last_update_time{0, 0};
    Vector2D hold_ball_best_point = Vector2D::INVALIDATED;
    double hold_ball_best_score = -100000.0;
    bool hold_ball_has_best = false;

    // Body_Intercept2018 (two getBestIntercept functions)
    GameTime intercept_best_time_1{-1, 0};
    Intercept intercept_best_1;
    GameTime intercept_best_time_2{-1, 0};
    Intercept intercept_best_2;

    // Neck_ScanField
    GameTime neck_scan_field_last_time{0, 0};
    ViewWidth neck_scan_field_last_vw{ViewWidth::NORMAL};
    AngleDeg neck_scan_field_cached_angle{0.0};

    // Neck_ScanPlayers
    GameTime neck_scan_players_last_time{0, 0};
    ViewWidth neck_scan_players_last_vw{ViewWidth::NORMAL};
    double neck_scan_players_min_angle = 0.0;
    double neck_scan_players_max_angle = 0.0;
    double neck_scan_players_cached_angle = 0.0;

    // Body_Pass
    GameTime body_pass_last_calc_time{0, 0};
    bool body_pass_last_calc_valid = false;
    Vector2D body_pass_last_calc_target{0.0, 0.0};
    double body_pass_last_calc_speed = 0.0;
    int body_pass_last_calc_receiver = Unum_Unknown;

    // Bhv_PenaltyKick
    int pk_target_continual_count = 20;

    // SampleCommunication
    GameTime sample_comm_last_time{-1, 0};

    // Bhv_PlannedAction
    GameTime planned_action_update_time{0, 0};
    Vector2D planned_action_best_ball_vel{0.0, 0.0};

    // ActGen_DirectPass & ActGen_SimpleDribble
    GameTime actgen_direct_pass_time{0, 0};
    int actgen_direct_pass_count = 0;
    GameTime actgen_simple_dribble_time{0, 0};
    int actgen_simple_dribble_count = 0;

    // Body_Dribble2008 / SelfPassGenerator / ShortDribbleGenerator scratch buffers
    std::vector<Vector2D> dribble_self_cache_1;
    std::vector<Vector2D> dribble_self_cache_2;
    std::vector<Vector2D> dribble_my_state;
    std::vector<Vector2D> self_pass_self_cache;
    std::vector<Vector2D> short_dribble_self_cache;

    // FieldAnalyzer
    GameTime field_analyzer_update_time{0, 0};

    // ShootGenerator / CrossGenerator / TackleGenerator / KickTable update timestamps
    GameTime shoot_gen_update_time{0, 0};
    GameTime cross_gen_update_time{-1, 0};
    GameTime tackle_gen_update_time{0, 0};
    GameTime kick_table_update_time{-1, 0};

    // Strategy
    bool strategy_initialized = false;
    GameTime strategy_update_time{-1, 0};
    GameTime strategy_pos_update_time{0, 0};
    bool strategy_recover_mode = false;

    void reset() {
        *this = PlayerActionCaches{};
    }
};

// 100% instance-owned per-player runtime context (ZERO globals, ZERO thread_local).
struct PlayerRuntimeCtx {
    ServerParam server_param;
    PlayerParam player_param;
    PlayerTypeSet player_type_set;
    AudioCodec audio_codec;
    PlayerConfig config;

    // Proven-immutable shared assets
    std::shared_ptr<const FormationSet> formations;
    std::shared_ptr<const KickTableData> kick_table_data;

    // Per-player isolated caches
    PlayerActionCaches caches;

    // Per-player isolated HELIOS managers (initialized by HeliosPlayer)
    std::unique_ptr<Strategy> strategy;
    std::unique_ptr<FieldAnalyzer> field_analyzer;
    std::unique_ptr<ActionChainHolder> action_chain_holder;
    std::unique_ptr<KickTable> kick_table;
    std::unique_ptr<ShootGenerator> shoot_generator;
    std::unique_ptr<ShortDribbleGenerator> short_dribble_generator;
    std::unique_ptr<CrossGenerator> cross_generator;
    std::unique_ptr<ClearGenerator> clear_generator;
    std::unique_ptr<SelfPassGenerator> self_pass_generator;
    std::unique_ptr<StrictCheckPassGenerator> strict_check_pass_generator;
    std::unique_ptr<TackleGenerator> tackle_generator;

    PlayerRuntimeCtx();
    ~PlayerRuntimeCtx(); // Defined where manager types are complete

    PlayerRuntimeCtx(const PlayerRuntimeCtx&) = delete;
    PlayerRuntimeCtx& operator=(const PlayerRuntimeCtx&) = delete;

    void reset_params(int audio_shift) {
        server_param = ServerParam{};
        player_param = PlayerParam{};
        player_type_set.setServerParam(&server_param);
        player_type_set.resetDefaultType();
        audio_codec.createMap(audio_shift);
        caches.reset();
    }
};

} // namespace lisan_al_gaib::agent::iso
