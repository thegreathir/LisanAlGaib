# Battlefield

`battlefield` is the C++20 engine. Each match is single-threaded and independent matches can run concurrently. The [public umbrella header](include/lisan_al_gaib/battlefield.hpp) and CMake interface target `lisan_al_gaib::battlefield` expose the engine and its components.

## Build

Run these commands from `battlefield/`. The [development container](../.devcontainer/Dockerfile) supplies the Linux toolchain. For the Linux x86-64 and ARM64 E1 presets, use a C++20 compiler, CMake 3.25 or newer for preset schema 6, Ninja, ccache and a bootstrapped vcpkg checkout with `VCPKG_ROOT` set. The first configure installs dependencies through the overlay ports.

```sh
cmake --preset e1
cmake --build --preset e1
```

The E1 triplet and CMake flags disable fast math and floating-point contraction. Use round-to-nearest, the C locale and UTC for comparisons. The frozen distributed profile was captured on Linux x86-64.

| Preset | Build |
| --- | --- |
| `e1`, `e1-arm64` | Static runtime with pinned floating-point flags for the selected architecture |
| `e1-test`, `e1-arm64-test` | E1 runtime, ULG6 and Catch2 snapshot tests |
| `e1-bench`, `e1-arm64-bench` | E1 Release runtime, snapshot tests and standalone benchmarks |
| `default`, `dynamic`, `default-test` | Standard x86-64 vcpkg builds with static, dynamic or test dependencies |
| `legacy-ports-check` | Optional upstream library link check, run as `./build-legacy-ports/verify_ports_link` after building |

## Running a match

The [closed-loop test](tests/layer4_closed_loop/test_closed_loop_snapshot.cpp) is a complete usage example. Start with `MatchRunnerConfig::make_e1_default`, load the installed formations, build kick data for the configuration and construct 22 independent `HeliosPlayer` objects and two `HeliosCoach` objects. Keep them alive while the [runner](include/lisan_al_gaib/runner/match_runner.hpp) uses their pointers in `ActorRoster`.

`MatchRunner::run(config, roster, sink)` registers the agents, delivers typed observations and asks them to decide each round. It returns the final cycle, scores and round count. Pass an `ArtifactSink` to record streams, game log and round diagnostics, or omit it for a headless match.

| Component | Responsibility |
| --- | --- |
| [protocol](include/lisan_al_gaib/protocol/) | Typed observations and commands, role validation, [Trace v1](../docs/TRACE_V1_SCHEMA.md) and round diagnostics |
| [sim](src/sim/) | Match state, player types, physics, referees, perception, audio and synchronous scheduling |
| [agent](src/agent/) | Player world model, HELIOS behaviors and online coaching behind [role-specific interfaces](include/lisan_al_gaib/agent/actor.hpp) |
| [runner](src/runner/) | Roster setup, decision loop and optional capture |
| [ulg6](src/ulg6/) | Game log serialization, enabled by default and required for snapshot tests |

The simulator implements the reference server behavior in C++. The runtime links `librcsc::rcsc` for utilities such as geometry and formation parsing. It loads 13 formation files installed by the HELIOS Base port. Modified copies of librcsc world-model and HELIOS player code live under [world/](src/agent/world/) and [player/](src/agent/player/). The [coach implementation](src/agent/coach/) adapts HELIOS coaching behavior. The standalone server and HELIOS executables run in the [distributed reference](../reference/README.md).

## Resuming a match

`MatchRunnerConfig::make_e1_default(seed)` configures a synchronous regulation match with automatic kickoff and shutdown. No server overlay is required. An optional overlay takes precedence. Disabling `auto_mode` leaves the runner waiting for an external kickoff.

`runner::MatchSession session(config)` creates independent HELIOS players and coaches. Pass `(config, roster, sink)` to use exclusively borrowed actors and an optional recorder. Keep them alive for the session. The borrowed constructor honors `config.reset_actors`. Creating owned actors and explicitly resetting a session always initializes the actors.

```cpp
using namespace lisan_al_gaib::runner;
MatchSession session(MatchRunnerConfig::make_e1_default(42));
session.step();
session.advance(31);
while (!session.finished()) session.advance(32);
const MatchResult result = session.result();
session.reset(7);
```

Construction and reset prepare the first decision without committing it. Each step commits one synchronized round, including stopped time, then prepares the next decision or closes the match. `decision_round()` counts commits. Advancing zero rounds or an already finished session does nothing. An early `result()` throws. After an actor or simulation exception, reset before advancing again. Hand off between threads only after the previous call returns.

## Running multiple matches

```cpp
using namespace lisan_al_gaib::runner;
MatchPool pool(4);
for (int seed = 0; seed < 10; ++seed)
    pool.create_match(MatchRunnerConfig::make_e1_default(seed));
pool.advance_all(32);
pool.match(0).reset(42);
pool.run_all();
const auto result = pool.match(0).result();
```

The persistent Boost.Asio pool takes a positive worker count. Each blocking batch posts one task per unfinished match. `run_all()` gives each task the remainder of a match. A later batch can resume a session on any worker. Results and references remain in creation order. One match may finish earlier than its peers. Further batches skip it until reset.

Use one controlling thread at a time. While a pool operation or a call on a pooled session is active, further calls through the pool or retained session references throw `std::logic_error`. This includes calls from artifact callbacks during creation, reset and play.

Give each match its own optional `ArtifactSink` and keep it alive until pool destruction. Leave the sink untouched during execution. A batch drains submitted tasks before propagating the first observed error. Successful matches keep their progress. Reset a failed session before retrying. Finish calls before destroying the pool.

## Testing

```sh
cmake --preset e1-test
cmake --build --preset e1-test
ctest --preset e1-test
```

On Linux ARM64, use `e1-arm64` for the runtime and `e1-arm64-test` for all three test commands. Both architectures check the same frozen bytes.

CTest discovers the Catch2 cases. Use `ctest --preset e1-test -N` to list them or `ctest --preset e1-test -R 'Closed-loop.*seed_0'` for one complete match. The C++ fixture reads [frozen snapshots](../snapshots/README.md) with liblzma, a tar reader, SHA-256 checks and nlohmann-json. It requires neither Python nor a running server.

| Tests | What they check |
| --- | --- |
| [Protocol](tests/layer0_protocol/) | Snapshot integrity, trace round trips, malformed inputs and forbidden roles |
| [Units and isolation](tests/layer1_unit/) | RNG, heterogeneous players, physics, referees, dismissals and independent matches |
| [Simulation](tests/layer2_sim_snapshot/) | Feed recorded commands and compare observations, log and round diagnostics |
| [Agents](tests/layer3_agent_snapshot/) | Feed recorded observations and compare player and coach decisions |
| [Closed loop](tests/layer4_closed_loop/) | Play from seed with live decisions, then compare all 49 files and canonical diagnostics per seed |

For the closed-loop check the runner uses the frozen server overlay, E1 defaults and installed formations. It reads the expected match outputs only after the match ends. The [state inventory](../docs/STATE_INVENTORY.md) records details that matter when resetting and interleaving players.

## Extended verification

Run the scheduling matrix separately after building the tests. It plays 140 regulation matches and compares all 49 artifacts plus the canonical round diagnostics for each. The tests spool streams to private temporary files. Use a disk-backed directory with at least 2 GiB free for ten concurrent captures. Substitute the ARM64 build directory on ARM64.

```sh
LC_ALL=C LANG=C TZ=UTC TMPDIR="$PWD/build-e1-test" ./build-e1-test/tests/battlefield_parity
```

For ThreadSanitizer on ARM64, use a separate build and run the focused concurrency cases.

```sh
cmake --preset e1-arm64-test -B build-e1-arm64-tsan \
  -DCMAKE_CXX_FLAGS_RELEASE="-O1 -g1 -DNDEBUG -fsanitize=thread -fno-omit-frame-pointer"
cmake --build build-e1-arm64-tsan --target battlefield_tests -j 1
LC_ALL=C LANG=C TZ=UTC TSAN_OPTIONS=halt_on_error=1 \
  ./build-e1-arm64-tsan/tests/battlefield_tests '[pool],[session]'
```

## Single-core benchmark

Run from `battlefield/` on Linux. Choose one allowed logical CPU with `taskset -pc $$` and check its core type on hybrid processors. The [performance report](../docs/BENCHMARK.md) used CPU 2. Finish the correctness suite before starting the standalone executable.

```sh
cmake --preset e1-bench &&
cmake --build --preset e1-bench &&
ctest --preset e1-bench -j 8 &&
LC_ALL=C LANG=C TZ=UTC taskset -c 2 ./build-e1-bench/tests/battlefield_benchmarks \
    --benchmark-samples 3 2>build-e1-bench/timings.csv
```

On ARM64, use `e1-arm64-bench` and its matching build directory. CPU 4 is a performance core on the M1 used here. Check `lscpu -e=cpu,core,maxmhz` on other hosts. Use a single CTest job on memory-constrained hosts.

```sh
cmake --preset e1-arm64-bench &&
cmake --build --preset e1-arm64-bench -j 2 &&
ctest --preset e1-arm64-bench -j 1 --no-tests=error &&
LC_ALL=C LANG=C TZ=UTC taskset -c 4 ./build-e1-arm64-bench/tests/battlefield_benchmarks \
    --benchmark-samples 3 2>build-e1-arm64-bench/timings.csv
```

The executable runs both cases by default. Pass `'[throughput]'` or `'[profile]'` to select one. The throughput case defaults to three samples per frozen seed and Catch2 runs additional calibration matches. Each sample includes reset, registration and the complete headless match with 22 live players and both online coaches. Formation loading, kick-table construction and result checks happen outside the timer. The profile case runs one additional match per seed with timers around actor callbacks. Every match must reproduce the indexed score, cycle and round count.

Catch2 prints its summary to stdout. On a successful run stderr contains comma-separated measurements in nanoseconds. Each `match,seed_N,elapsed` row is one measured sample. Each `profile,seed_N,total,players,coaches` row is a separate instrumented match. Subtract player and coach times from that row's total to estimate simulation and runner time, including profiling overhead. If the command fails, check the redirected file for diagnostics and discard incomplete results.

## Dismissals

The [reference server patch](ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch) aborts when a player is disabled before normal shutdown. None of the ten frozen matches contains a dismissal. The [card tests](tests/layer1_unit/test_dismissals.cpp) cover this behavior separately using the pinned upstream [card announcements](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L1228-L1276) and [player discard behavior](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/player.cpp#L460-L509).

A second yellow is announced before red. A dismissed player hears the announcements, releases any held ball and stops acting immediately. The engine preserves the original identity and trace slot through match reset, even if a type change clears visible card bits. Later rounds shuffle only active players and retain both coaches. Unexpected disconnects fail the match.

## Parallel benchmark

Use the Release benchmark preset and finish correctness checks first. Each invocation measures 40 independent matches, four copies of all ten seeds. It prints one CSV row after checking all final scores, cycles and round counts. The timer includes resets and registration and excludes worker creation, asset loading, output checks and the separate empty-task calibration. Use a fresh process per case for independent peak RSS.

The following reproduces the M1 CPU selection. Adjust the CPU masks for other hosts.

```sh
set -eu
export LC_ALL=C LANG=C TZ=UTC
exe=./build-e1-arm64-bench/tests/battlefield_parallel_benchmarks
for w in 8 4 2 1 12 16 20 24 32; do
  case "$w" in
    1) cpus=4 ;;
    2) cpus=4,5 ;;
    4) cpus=4-7 ;;
    *) cpus=0-7 ;;
  esac
  for chunk in complete 1 8 32 128; do
    taskset -c "$cpus" "$exe" "$w" "$chunk"
  done
done
```

The columns are `workers,chunk,matches,rounds,batches,reset_ns,elapsed_ns,peak_rss_kib,empty_batch_ns`. Elapsed time includes reset time. The last column is the mean wall time of 1,000 empty 40-task batches after one warm-up batch. The full workloads also include variations in actor cost and time spent waiting for slower matches.
