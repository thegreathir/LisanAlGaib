# Test-only dependencies (strictly isolated under vcpkg feature "tests")
find_package(Catch2 3 CONFIG REQUIRED)
find_package(LibLZMA REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

include(Catch)

# Pure C++ snapshot decompression, SHA-256 verification & diff support (ZERO Python)
add_library(battlefield_test_support STATIC
    support/sha256.cpp
    support/xz_tar.cpp
    support/snapshot_loader.cpp
    support/diff_reporter.cpp
)

target_include_directories(battlefield_test_support
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(battlefield_test_support
    PUBLIC
        lisan_al_gaib::battlefield
        LibLZMA::LibLZMA
        nlohmann_json::nlohmann_json
)

target_compile_definitions(battlefield_test_support
    PUBLIC
        LISAN_AL_GAIB_SNAPSHOT_DIR="${BATTLEFIELD_SNAPSHOT_DIR}"
        LISAN_AL_GAIB_HELIOS_DATADIR="${HELIOS_BASE_DATADIR}"
)

target_compile_options(battlefield_test_support PRIVATE -Wall -Wextra -Wpedantic)

# Catch2 test runner
add_executable(battlefield_tests
    layer0_protocol/test_snapshot_fixture.cpp
    layer0_protocol/test_trace_v1_roundtrip.cpp
    layer0_protocol/test_protocol_fail_closed.cpp
    layer1_unit/test_dismissals.cpp
    layer1_unit/test_rng_and_hetero.cpp
    layer1_unit/test_sim_physics_referee_isolation.cpp
    layer2_sim_snapshot/test_sim_open_loop_snapshot.cpp
    layer3_agent_snapshot/test_coach_open_loop_snapshot.cpp
    layer3_agent_snapshot/test_player_open_loop_snapshot.cpp
    layer4_closed_loop/test_closed_loop_snapshot.cpp
    layer4_closed_loop/test_match_session.cpp
    layer4_closed_loop/test_match_pool.cpp
)

target_link_libraries(battlefield_tests
    PRIVATE
        battlefield_test_support
        Catch2::Catch2WithMain
)

target_compile_options(battlefield_tests PRIVATE -Wall -Wextra -Wpedantic)

catch_discover_tests(battlefield_tests
    PROPERTIES
        ENVIRONMENT "LC_ALL=C;LANG=C;TZ=UTC"
)

# Long-running measurements are opt-in and never part of CTest discovery.
if(BATTLEFIELD_BUILD_BENCHMARKS)
    add_executable(battlefield_benchmarks benchmark_matches.cpp)
    target_link_libraries(battlefield_benchmarks PRIVATE battlefield_test_support Catch2::Catch2)
    target_compile_options(battlefield_benchmarks PRIVATE -Wall -Wextra -Wpedantic)
    add_executable(battlefield_parallel_benchmarks benchmark_parallel_matches.cpp)
    target_link_libraries(battlefield_parallel_benchmarks PRIVATE battlefield_test_support Boost::asio Threads::Threads)
    target_compile_options(battlefield_parallel_benchmarks PRIVATE -Wall -Wextra -Wpedantic)
endif()

# The full schedule matrix runs many regulation matches. Invoke separately.
add_executable(battlefield_parity
    layer4_closed_loop/session_parity.cpp
    layer4_closed_loop/pool_parity.cpp
)
target_link_libraries(battlefield_parity PRIVATE battlefield_test_support Catch2::Catch2WithMain)
target_compile_options(battlefield_parity PRIVATE -Wall -Wextra -Wpedantic)
