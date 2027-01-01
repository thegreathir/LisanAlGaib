cmake_minimum_required(VERSION 3.24)

project(battlefield VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BATTLEFIELD_BUILD_TESTS "Build Catch2 unit & frozen snapshot tests" OFF)
option(BATTLEFIELD_BUILD_BENCHMARKS "Build standalone Catch2 match benchmarks (requires tests)" OFF)
if(BATTLEFIELD_BUILD_BENCHMARKS AND NOT BATTLEFIELD_BUILD_TESTS)
    message(FATAL_ERROR "BATTLEFIELD_BUILD_BENCHMARKS requires BATTLEFIELD_BUILD_TESTS and the tests vcpkg feature")
endif()
option(BATTLEFIELD_BUILD_ULG6 "Build optional ULG6 game-log serializer" ON)
option(BATTLEFIELD_BUILD_LEGACY_PORT_TEST "Build legacy upstream port link smoke test" OFF)

set(BATTLEFIELD_SNAPSHOT_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../snapshots/e1-d-reference-phase1"
    CACHE PATH "Read-only path to frozen Profile E1 snapshots"
)

if(BATTLEFIELD_BUILD_TESTS)
    set(BATTLEFIELD_BUILD_ULG6 ON CACHE BOOL "Required by snapshot tests" FORCE)
endif()

# Core runtime dependencies only (NO test dependencies here)
find_package(librcsc CONFIG REQUIRED)
find_package(helios-base CONFIG REQUIRED)
find_package(Boost CONFIG REQUIRED COMPONENTS asio)
find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# 1. battlefield_protocol (STL-only: typed E1 events, validator, Trace v1)
# ---------------------------------------------------------------------------
add_library(battlefield_protocol STATIC
    src/protocol/types.cpp
    src/protocol/validator.cpp
    src/protocol/trace_v1.cpp
    src/protocol/commit_diag.cpp
)
add_library(lisan_al_gaib::protocol ALIAS battlefield_protocol)

target_include_directories(battlefield_protocol
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_compile_features(battlefield_protocol PUBLIC cxx_std_20)
target_compile_options(battlefield_protocol PRIVATE -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# 2. battlefield_sim (STL-only: pure C++20 single-threaded simulation engine)
# ---------------------------------------------------------------------------
add_library(battlefield_sim STATIC
    src/sim/config.cpp
    src/sim/entities.cpp
    src/sim/hetero_player.cpp
    src/sim/match_engine.cpp
    src/sim/referee.cpp
    src/sim/sensors.cpp
)
add_library(lisan_al_gaib::sim ALIAS battlefield_sim)

target_link_libraries(battlefield_sim
    PUBLIC
        lisan_al_gaib::protocol
)
target_compile_features(battlefield_sim PUBLIC cxx_std_20)
target_compile_options(battlefield_sim PRIVATE -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# 3. battlefield_agent (narrow actors + isolated HELIOS coach & player)
# ---------------------------------------------------------------------------
add_library(battlefield_agent STATIC
    src/agent/common/client_params.cpp
    src/agent/common/formation_set.cpp
    src/agent/common/kick_table_data.cpp
    src/agent/coach/coach_context.cpp
    src/agent/coach/player_type_analyzer.cpp
    src/agent/coach/helios_coach.cpp
    src/agent/world/abstract_player_object.cpp
    src/agent/world/action_effector.cpp
    src/agent/world/audio_sensor.cpp
    src/agent/world/ball_object.cpp
    src/agent/world/intercept_simulator_player.cpp
    src/agent/world/intercept_simulator_self_v17.cpp
    src/agent/world/intercept_table.cpp
    src/agent/world/iso_params.cpp
    src/agent/world/localization_default.cpp
    src/agent/world/object_table.cpp
    src/agent/world/penalty_kick_state.cpp
    src/agent/world/player_agent.cpp
    src/agent/world/player_object.cpp
    src/agent/world/player_state.cpp
    src/agent/world/say_message_builder.cpp
    src/agent/world/see_state.cpp
    src/agent/world/self_object.cpp
    src/agent/world/soccer_action.cpp
    src/agent/world/view_grid_map.cpp
    src/agent/world/visual_sensor.cpp
    src/agent/world/world_model.cpp
    src/agent/world/world_state.cpp
    src/agent/player/basic_actions/basic_actions.cpp
    src/agent/player/basic_actions/bhv_before_kick_off.cpp
    src/agent/player/basic_actions/bhv_emergency.cpp
    src/agent/player/basic_actions/bhv_go_to_point_look_ball.cpp
    src/agent/player/basic_actions/bhv_scan_field.cpp
    src/agent/player/basic_actions/body_advance_ball2009.cpp
    src/agent/player/basic_actions/body_clear_ball2009.cpp
    src/agent/player/basic_actions/body_dribble2008.cpp
    src/agent/player/basic_actions/body_go_to_point.cpp
    src/agent/player/basic_actions/body_go_to_point_dodge.cpp
    src/agent/player/basic_actions/body_hold_ball2008.cpp
    src/agent/player/basic_actions/body_intercept2018.cpp
    src/agent/player/basic_actions/body_kick_one_step.cpp
    src/agent/player/basic_actions/body_kick_to_relative.cpp
    src/agent/player/basic_actions/body_pass.cpp
    src/agent/player/basic_actions/body_smart_kick.cpp
    src/agent/player/basic_actions/body_stop_ball.cpp
    src/agent/player/basic_actions/body_stop_dash.cpp
    src/agent/player/basic_actions/focus_move_to_point.cpp
    src/agent/player/basic_actions/focus_reset.cpp
    src/agent/player/basic_actions/intention_dribble2008.cpp
    src/agent/player/basic_actions/intention_time_limit_action.cpp
    src/agent/player/basic_actions/intercept_evaluator.cpp
    src/agent/player/basic_actions/kick_table.cpp
    src/agent/player/basic_actions/neck_scan_field.cpp
    src/agent/player/basic_actions/neck_scan_players.cpp
    src/agent/player/basic_actions/neck_turn_to_ball_and_player.cpp
    src/agent/player/basic_actions/neck_turn_to_ball_or_scan.cpp
    src/agent/player/basic_actions/neck_turn_to_goalie_or_scan.cpp
    src/agent/player/basic_actions/neck_turn_to_low_conf_teammate.cpp
    src/agent/player/basic_actions/neck_turn_to_player_or_scan.cpp
    src/agent/player/basic_actions/view_synch.cpp
    src/agent/player/bhv_basic_move.cpp
    src/agent/player/bhv_basic_tackle.cpp
    src/agent/player/bhv_custom_before_kick_off.cpp
    src/agent/player/bhv_goalie_basic_move.cpp
    src/agent/player/bhv_goalie_chase_ball.cpp
    src/agent/player/bhv_goalie_free_kick.cpp
    src/agent/player/bhv_penalty_kick.cpp
    src/agent/player/helios_player.cpp
    src/agent/player/intention_receive.cpp
    src/agent/player/intercept_evaluator_sample.cpp
    src/agent/player/neck_default_intercept_neck.cpp
    src/agent/player/neck_goalie_turn_neck.cpp
    src/agent/player/neck_offensive_intercept_neck.cpp
    src/agent/player/planner/actgen_cross.cpp
    src/agent/player/planner/actgen_direct_pass.cpp
    src/agent/player/planner/actgen_self_pass.cpp
    src/agent/player/planner/actgen_shoot.cpp
    src/agent/player/planner/actgen_short_dribble.cpp
    src/agent/player/planner/actgen_simple_dribble.cpp
    src/agent/player/planner/actgen_strict_check_pass.cpp
    src/agent/player/planner/action_chain_graph.cpp
    src/agent/player/planner/action_chain_holder.cpp
    src/agent/player/planner/bhv_normal_dribble.cpp
    src/agent/player/planner/bhv_pass_kick_find_receiver.cpp
    src/agent/player/planner/bhv_planned_action.cpp
    src/agent/player/planner/bhv_strict_check_shoot.cpp
    src/agent/player/planner/body_force_shoot.cpp
    src/agent/player/planner/clear_ball.cpp
    src/agent/player/planner/clear_generator.cpp
    src/agent/player/planner/cooperative_action.cpp
    src/agent/player/planner/cross_generator.cpp
    src/agent/player/planner/dribble.cpp
    src/agent/player/planner/field_analyzer.cpp
    src/agent/player/planner/hold_ball.cpp
    src/agent/player/planner/neck_turn_to_receiver.cpp
    src/agent/player/planner/pass.cpp
    src/agent/player/planner/positioning.cpp
    src/agent/player/planner/predict_state.cpp
    src/agent/player/planner/self_pass_generator.cpp
    src/agent/player/planner/shoot.cpp
    src/agent/player/planner/shoot_generator.cpp
    src/agent/player/planner/short_dribble_generator.cpp
    src/agent/player/planner/simple_pass_checker.cpp
    src/agent/player/planner/strict_check_pass_generator.cpp
    src/agent/player/planner/tackle_generator.cpp
    src/agent/player/role_center_back.cpp
    src/agent/player/role_center_forward.cpp
    src/agent/player/role_defensive_half.cpp
    src/agent/player/role_goalie.cpp
    src/agent/player/role_offensive_half.cpp
    src/agent/player/role_side_back.cpp
    src/agent/player/role_side_forward.cpp
    src/agent/player/role_side_half.cpp
    src/agent/player/sample_communication.cpp
    src/agent/player/sample_field_evaluator.cpp
    src/agent/player/sample_freeform_message_parser.cpp
    src/agent/player/sample_player.cpp
    src/agent/player/setplay/bhv_go_to_placed_ball.cpp
    src/agent/player/setplay/bhv_prepare_set_play_kick.cpp
    src/agent/player/setplay/bhv_set_play.cpp
    src/agent/player/setplay/bhv_set_play_free_kick.cpp
    src/agent/player/setplay/bhv_set_play_goal_kick.cpp
    src/agent/player/setplay/bhv_set_play_indirect_free_kick.cpp
    src/agent/player/setplay/bhv_set_play_kick_in.cpp
    src/agent/player/setplay/bhv_set_play_kick_off.cpp
    src/agent/player/setplay/bhv_their_goal_kick_move.cpp
    src/agent/player/setplay/intention_wait_after_set_play_kick.cpp
    src/agent/player/soccer_role.cpp
    src/agent/player/strategy.cpp
    src/agent/player/view_tactical.cpp
)
add_library(lisan_al_gaib::agent ALIAS battlefield_agent)

target_include_directories(battlefield_agent
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/agent/world
        ${CMAKE_CURRENT_SOURCE_DIR}/src/agent/player
        ${CMAKE_CURRENT_SOURCE_DIR}/src/agent/player/basic_actions
        ${CMAKE_CURRENT_SOURCE_DIR}/src/agent/player/planner
        ${CMAKE_CURRENT_SOURCE_DIR}/src/agent/player/setplay
)
target_link_libraries(battlefield_agent
    PUBLIC
        lisan_al_gaib::protocol
        librcsc::rcsc
)
target_compile_definitions(battlefield_agent
    PRIVATE
        LISAN_AL_GAIB_HELIOS_DATADIR="${HELIOS_BASE_DATADIR}"
)
target_compile_features(battlefield_agent PUBLIC cxx_std_20)
target_compile_options(battlefield_agent PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare)

# ---------------------------------------------------------------------------
# 4. battlefield_ulg6 (optional STL-only ULG6 game-log serializer)
# ---------------------------------------------------------------------------
if(BATTLEFIELD_BUILD_ULG6)
    add_library(battlefield_ulg6 STATIC
        src/ulg6/ulg6_writer.cpp
    )
    add_library(lisan_al_gaib::ulg6 ALIAS battlefield_ulg6)
    target_link_libraries(battlefield_ulg6
        PUBLIC
            lisan_al_gaib::sim
    )
    target_compile_features(battlefield_ulg6 PUBLIC cxx_std_20)
    target_compile_options(battlefield_ulg6 PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# 5. battlefield_runner (resumable closed-loop matches and independent worker scheduling)
# ---------------------------------------------------------------------------
add_library(battlefield_runner STATIC
    src/runner/artifact_sink.cpp
    src/runner/match_runner.cpp
    src/runner/match_session.cpp
    src/runner/match_pool.cpp
)
add_library(lisan_al_gaib::runner ALIAS battlefield_runner)

target_link_libraries(battlefield_runner
    PRIVATE Boost::asio Threads::Threads
    PUBLIC
        lisan_al_gaib::sim
        lisan_al_gaib::agent
        $<$<BOOL:${BATTLEFIELD_BUILD_ULG6}>:lisan_al_gaib::ulg6>
)
target_compile_definitions(battlefield_runner
    PUBLIC
        $<$<BOOL:${BATTLEFIELD_BUILD_ULG6}>:LISAN_AL_GAIB_HAS_ULG6=1>
)
target_compile_features(battlefield_runner PUBLIC cxx_std_20)
target_compile_options(battlefield_runner PRIVATE -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# 6. Primary umbrella library: battlefield (lisan_al_gaib::battlefield)
# ---------------------------------------------------------------------------
add_library(battlefield INTERFACE)
add_library(lisan_al_gaib::battlefield ALIAS battlefield)

target_link_libraries(battlefield
    INTERFACE
        lisan_al_gaib::protocol
        lisan_al_gaib::sim
        lisan_al_gaib::agent
        lisan_al_gaib::runner
        $<$<BOOL:${BATTLEFIELD_BUILD_ULG6}>:lisan_al_gaib::ulg6>
)
target_compile_definitions(battlefield
    INTERFACE
        LISAN_AL_GAIB_HELIOS_DATADIR="${HELIOS_BASE_DATADIR}"
)

# ---------------------------------------------------------------------------
# 3. Catch2 Unit & Snapshot Test Suite (isolated from core runtime deps)
# ---------------------------------------------------------------------------
if(BATTLEFIELD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# 4. Optional legacy upstream port link smoke test (feature: legacy-ports-check)
# ---------------------------------------------------------------------------
if(BATTLEFIELD_BUILD_LEGACY_PORT_TEST)
    find_package(rcssserver CONFIG REQUIRED)
    add_executable(verify_ports_link
        tests/verify_ports_link.cpp
    )
    target_compile_definitions(verify_ports_link
        PRIVATE
            HELIOS_BASE_DATADIR_PATH="${HELIOS_BASE_DATADIR}"
    )
    target_link_libraries(verify_ports_link
        PRIVATE
            rcssserver::rcssbase
            rcssserver::rcssnet
            rcssserver::rcssconfparser
            rcssserver::rcssgz
            rcssserver::rcssclangparser
            librcsc::rcsc
            helios-base::player
            helios-base::coach
            helios-base::trainer
    )
endif()
