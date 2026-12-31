# Battlefield

`battlefield` is the single-threaded C++20 engine. The [public umbrella header](include/lisan_al_gaib/battlefield.hpp) and CMake interface target `lisan_al_gaib::battlefield` expose the engine and its components.

## Build

Run these commands from `battlefield/`. The [development container](../.devcontainer/Dockerfile) supplies the Linux toolchain. For the x86-64 E1 presets, use a C++20 compiler, CMake 3.25 or newer for preset schema 6, Ninja, ccache and a bootstrapped vcpkg checkout with `VCPKG_ROOT` set. The first configure installs dependencies through the overlay ports.

```sh
cmake --preset e1
cmake --build --preset e1
```

The E1 triplet and CMake flags disable fast math and floating-point contraction. Use round-to-nearest, the C locale and UTC for comparisons. The frozen distributed profile was captured on Linux x86-64.

| Preset | Build |
| --- | --- |
| `e1`, `e1-arm64` | Static runtime with pinned floating-point flags for the selected architecture |
| `e1-test` | x86-64 E1 runtime, ULG6 and Catch2 snapshot tests |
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

## Testing

```sh
cmake --preset e1-test
cmake --build --preset e1-test
ctest --preset e1-test
```

CTest discovers the Catch2 cases. Use `ctest --preset e1-test -N` to list them or `ctest --preset e1-test -R 'Closed-loop.*seed_0'` for one complete match. The C++ fixture reads [frozen snapshots](../snapshots/README.md) with liblzma, a tar reader, SHA-256 checks and nlohmann-json. It requires neither Python nor a running server.

| Tests | What they check |
| --- | --- |
| [Protocol](tests/layer0_protocol/) | Snapshot integrity, trace round trips, malformed inputs and forbidden roles |
| [Units and isolation](tests/layer1_unit/) | RNG, heterogeneous players, physics, referees, dismissals and independent matches |
| [Simulation](tests/layer2_sim_snapshot/) | Feed recorded commands and compare observations, log and round diagnostics |
| [Agents](tests/layer3_agent_snapshot/) | Feed recorded observations and compare player and coach decisions |
| [Closed loop](tests/layer4_closed_loop/) | Play from seed with live decisions, then compare all 49 files and canonical diagnostics per seed |

For the closed-loop check the runner uses the frozen server overlay, E1 defaults and installed formations. It reads the expected match outputs only after the match ends. The [state inventory](../docs/STATE_INVENTORY.md) records details that matter when resetting and interleaving players.

## Dismissals

The [reference server patch](ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch) aborts when a player is disabled before normal shutdown. None of the ten frozen matches contains a dismissal. The [card tests](tests/layer1_unit/test_dismissals.cpp) cover this behavior separately using the pinned upstream [card announcements](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L1228-L1276) and [player discard behavior](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/player.cpp#L460-L509).

A second yellow is announced before red. A dismissed player hears the announcements, releases any held ball and stops acting immediately. The engine preserves the original identity and trace slot through match reset, even if a type change clears visible card bits. Later rounds shuffle only active players and retain both coaches. Unexpected disconnects fail the match.
