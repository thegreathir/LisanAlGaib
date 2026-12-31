# Battlefield C++20 Embedded Engine — Architecture & Design Decision Record

**Branch:** `feat/battlefield-cpp-engine`
**Status:** Implemented & Verified (All 23 Catch2 Tests / All 10 Frozen Seeds Passing 0-Byte Diff)
**Scope:** Single-threaded, pure C++20 closed-loop RoboCup 2D simulation engine & isolated HELIOS Base agent library (`battlefield`, namespace `lisan_al_gaib`), verified byte-for-byte against frozen Profile E1 snapshots using pure C++ Catch2 unit tests.

---

## 1. Goals & Hard Constraints

Build a single-threaded, pure C++20 library that executes a full **closed-loop 11v11 RoboCup 2D match** (1 simulation engine + 22 HELIOS Base players + 2 HELIOS Base online coaches) inside a single thread and passes byte-for-byte verification against the 10 immutable snapshots frozen in `snapshots/e1-d-reference-phase1/`:

- **No networking:** Zero sockets, UDP, IPC, or wall-clock polling loops anywhere in the library or tests.
- **No s-expression serialization/deserialization in the runtime protocol:** All communication between simulation and agents uses strongly-typed C++20 structs and lossless binary Trace v1 streams ([`TRACE_V1_SCHEMA.md`](TRACE_V1_SCHEMA.md)).
- **Optional ULG6 game-log serializer (`battlefield_ulg6`):** Strictly decoupled from the runtime protocol so Catch2 tests can verify byte-exact `match.rcg` alongside all 48 binary `.obs`/`.cmd` streams and `commit_diag.jsonl`.
- **Zero patches under `battlefield/ports/` (`rcssserver`, `librcsc`, `helios-base` overlay ports are unchanged):** The simulation engine (`sim/`, `protocol/`, `ulg6/`, `runner/`) is newly authored C++20. The isolated agent stack (`agent/`) is a **vendored, modified fork** of the pinned `librcsc` / `helios-base` sources (see §2.1), tracked in [`PATCH_LEDGER.md`](PATCH_LEDGER.md) as category `isolation` (`V-01`/`V-02`) rather than as numbered port patches.
- **Strict dependency separation:** Runtime library dependencies and test-only dependencies (`catch2`, `liblzma`, `nlohmann-json`) are separated via `vcpkg.json` manifest features (`"tests"`) and CMake presets (`e1` vs `e1-test`).
- **Zero Python scripting or Python bindings:** Python bindings are out of scope, and all snapshot decompression, SHA-256 verification, Trace v1 diffing, and ULG6 comparison execute purely in C++20 inside Catch2.
- **Strict snapshot immutability:** Under **no circumstances** may any file or directory under `snapshots/` be modified, created, deleted, or touched. The test harness reads snapshot archives strictly read-only (`std::ios::binary | std::ios::in`) and decompresses exclusively in memory or inside `${CMAKE_CURRENT_BINARY_DIR}/test_scratch`.

---

## 2. Upstream Audit & Reuse Decision

> [!IMPORTANT]
> **Provenance correction.** Earlier revisions of this document described the agent stack as "newly authored" / "clean-room". That is inaccurate. About 230 of the files under `battlefield/src/agent/player/` (HELIOS Base) and about 50 of the files under `battlefield/src/agent/world/` (librcsc player/world model) are **vendored copies of the pinned upstream sources** (`helios-base` `6fcfbf5b`, `librcsc` `a29e97a4`; LGPL headers retained), modified to (a) move every static/singleton/global into instance-owned context, (b) ingest typed `protocol::Obs*` events instead of s-expressions, and (c) emit typed `protocol::Cmd*` events. Only `sim/`, `protocol/`, `ulg6/`, `runner/`, `agent/common/`, `agent/coach/` and the `iso_*`/`helios_*` glue are original code. The vendored forks are inventoried in [`PATCH_LEDGER.md`](PATCH_LEDGER.md) (`V-01`, `V-02`) and their state migration in [`STATE_INVENTORY.md`](STATE_INVENTORY.md).

An audit of the three pinned upstream repositories established why zero-patch reuse is limited to stateless utilities while the simulation core is newly authored and the isolated agent stack is a vendored, state-isolated fork:

| Upstream Component | Audit Findings | Reuse Decision |
| :--- | :--- | :--- |
| **`rcssserver`** (`19.0.0`) | Core simulation classes (`Stadium`, `Player`, `Ball`, `Referee`, senders) are not exported as a library and are tightly coupled to `rcss::net::UDPSocket`, Bison/Flex s-expression parsers, text `Serializer` streams, and process-global singletons (`DefaultRNG`, `ServerParam`, `PlayerParam`, `Logger`). | **Zero new patches; not linked by `battlefield`.** Simulation engine (`lisan_al_gaib::sim`) is newly authored C++20 STL-only code. `rcssserver` remains isolated in an optional `legacy-ports-check` vcpkg feature. |
| **`librcsc`** (`a29e97a4`) | `PlayerAgent`/`CoachAgent` only ingest s-expression strings via `parse(const char*)` inside private `Impl` pimpls and emit s-expressions via `ActionEffector::makeCommand(std::ostream&)`; `LocalizationDefault`, `WorldModel`, `ViewGridMap`, and `CoachAgent` hold process-global mutable statics. However, `rcsc/geom/*`, `rcsc/formation/*` (`FormationDT`), `rcsc/math_util.h`, `rcsc/soccer_math.h`, `rcsc/types.h`, `rcsc/game_time.h`, `rcsc/game_mode.h`, and `rcsc/common/team_graphic.h` are pure stateless value/read-only modules. | **Zero new patches; linked strictly for verified-stateless geometry, formation loading, and math types.** The typed sensors, isolated world model, particle filter (`mt19937(49827140)`) and typed action effector are vendored from `librcsc` and modified in `lisan_al_gaib::agent::iso` (ledger `V-01`). |
| **`helios-base`** (`6fcfbf5b`) | `libhelios_base_{player,coach}.a` embed ~40 mutable static/singleton caches (`Strategy::instance()`, `ActionChainHolder`, `FieldAnalyzer`, `KickTable`, `ShootGenerator`, `ShortDribbleGenerator`, `ClearGenerator`, `Bhv_BasicTackle`, `Bhv_GoalieFreeKick`, `Body_*` caches, `SampleCoach` first-sub flag) and inherit `rcsc::PlayerAgent`/`CoachAgent`. | **Zero new patches; static libs are NOT linked into `battlefield`.** Only the canonical read-only `HELIOS_BASE_DATADIR/formations-dt/*.conf` (13 files, SHA-256 verified) data asset is consumed. All isolated player/coach decision logic lives in `lisan_al_gaib::agent` as a vendored, state-isolated fork of the upstream sources (see provenance note above). |

---

## 3. Library Name, CMake Targets, Namespace & Folder Structure

### 3.1 Naming & Targets

- **CMake Project:** `battlefield` (`battlefield/CMakeLists.txt`)
- **Primary Library Target:** `battlefield` (exported alias `lisan_al_gaib::battlefield`, C++20 static library)
- **Layered Sub-Targets:**
  - `battlefield_protocol` (`lisan_al_gaib::protocol`) — STL-only: typed Profile E1 observations/commands, fail-closed validator, Trace v1 binary codec, `commit_diag` model.
  - `battlefield_sim` (`lisan_al_gaib::sim`) — STL-only: single-threaded, zero-global RoboCup 2D v18 / Profile E1 simulation engine.
  - `battlefield_agent` (`lisan_al_gaib::agent`) — Links stateless `librcsc::rcsc` only: narrow `IPlayerActor`/`ICoachActor` interfaces, immutable `FormationSet` & `KickTableData`, isolated `PlayerContext`/`CoachContext`, `HeliosPlayer`, `HeliosCoach`.
  - `battlefield_ulg6` (`lisan_al_gaib::ulg6`, optional) — STL-only: ULG6 game-log serializer (`match.rcg`).
  - `battlefield_runner` (`lisan_al_gaib::runner`) — Single-threaded orchestrator connecting `sim`, `agent`, and optional `ulg6`/sinks for closed-loop and open-loop execution.
- **Test Target:** `battlefield_tests` (Catch2 v3, built only when `BATTLEFIELD_BUILD_TESTS=ON`).

### 3.2 Architecture Diagram

```mermaid
flowchart TB
    subgraph Core["battlefield (lisan_al_gaib::battlefield) — Runtime Library"]
        direction TB
        PROTO["battlefield_protocol<br/>lisan_al_gaib::protocol<br/>Typed Obs/Cmd · Role Validator · Trace v1 Binary Codec"]
        SIM["battlefield_sim<br/>lisan_al_gaib::sim<br/>Zero-Global MatchEngine · Physics · Referee · v18 Sensors · Audio · Scheduler"]
        AGENT["battlefield_agent<br/>lisan_al_gaib::agent<br/>IPlayerActor · ICoachActor · Isolated PlayerContext · HeliosPlayer · HeliosCoach"]
        RUNNER["battlefield_runner<br/>lisan_al_gaib::runner<br/>Single-Thread MatchRunner (Closed-Loop & Open-Loop Modes)"]
        ULG6["battlefield_ulg6 (optional)<br/>lisan_al_gaib::ulg6<br/>ULG6 Game-Log Writer (match.rcg) · commit_diag Recorder"]

        SIM --> PROTO
        AGENT --> PROTO
        RUNNER --> SIM
        RUNNER --> AGENT
        RUNNER --> ULG6
        ULG6 --> PROTO
    end

    subgraph RuntimeDeps["Runtime vcpkg Dependencies (No Test Deps)"]
        LIBRCSC["librcsc::rcsc (stateless geom, formation, math only)"]
        FORMATIONS["formations-dt/*.conf (read-only data asset)"]
    end

    subgraph TestSuite["battlefield_tests (Catch2) — Test Feature Only"]
        FIXTURE["Pure C++ Snapshot Loader<br/>liblzma (.xz) + ustar (.tar) + SHA-256 + nlohmann-json"]
        T0["Layer 0: Trace v1 Round-Trip & Fail-Closed"]
        T1["Layer 1: Unit & Isolation Tests"]
        T2["Layer 2: Open-Loop Sim vs Snapshot (.cmd -> .obs/.rcg/.diag)"]
        T3["Layer 3: Open-Loop Agent vs Snapshot (.obs -> .cmd)"]
        T4["Layer 4: Closed-Loop 11v11 vs Snapshot (All 49 Files x 10 Seeds)"]
    end

    AGENT --> LIBRCSC
    AGENT --> FORMATIONS
    TestSuite --> Core
    TestSuite --> FIXTURE
```

### 3.3 Directory Layout (`battlefield/`)

```text
battlefield/
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json
├── vcpkg-configuration.json
├── triplets/
├── ports/                               # ZERO new patches added
├── include/lisan_al_gaib/
│   ├── battlefield.hpp
│   ├── protocol/
│   │   ├── types.hpp
│   │   ├── obs_events.hpp
│   │   ├── cmd_events.hpp
│   │   ├── validator.hpp
│   │   ├── trace_v1.hpp
│   │   └── commit_diag.hpp
│   ├── sim/
│   │   ├── config.hpp
│   │   ├── rng.hpp
│   │   ├── hetero_player.hpp
│   │   ├── entities.hpp
│   │   ├── physics.hpp
│   │   ├── referee.hpp
│   │   ├── sensors.hpp
│   │   └── match_engine.hpp
│   ├── agent/
│   │   ├── actor.hpp
│   │   ├── formation_set.hpp
│   │   ├── kick_table_data.hpp
│   │   ├── player_context.hpp
│   │   ├── coach_context.hpp
│   │   ├── helios_player.hpp
│   │   └── helios_coach.hpp
│   ├── runner/
│   │   ├── match_runner.hpp
│   │   └── artifact_sink.hpp
│   └── ulg6/
│       └── ulg6_writer.hpp
├── src/
│   ├── protocol/
│   ├── sim/
│   ├── agent/{common,world,player,coach}/
│   ├── runner/
│   └── ulg6/
└── tests/
    ├── CMakeLists.txt
    ├── support/                         # sha256, xz_tar (liblzma), snapshot_loader, diff_reporter
    ├── layer0_protocol/
    ├── layer1_unit/
    ├── layer2_sim_snapshot/
    ├── layer3_agent_snapshot/
    ├── layer4_closed_loop/
    └── verify_ports_link.cpp            # Guarded by BATTLEFIELD_BUILD_LEGACY_PORT_TEST=ON
```

---

## 4. Dependency Separation (`vcpkg.json` & Presets)

- **Core runtime dependencies (`"dependencies"`):** `librcsc` (stateless geom/formation/math) and `helios-base` (read-only `formations-dt/` data asset only; its libraries are never linked by `battlefield`).
- **Test-only dependencies (`"features": { "tests": ... }`):** `catch2`, `liblzma`, `nlohmann-json`. Installed and linked **only** when configuring a test preset (`e1-test` / `default-test`).
- **Legacy port check (`"features": { "legacy-ports-check": ... }`):** `rcssserver` (used only when `BATTLEFIELD_BUILD_LEGACY_PORT_TEST=ON`).
- **Floating-point pinning:** Presets `e1` and `e1-test` use triplet `x64-linux-e1` with `-fno-fast-math -ffp-contract=off`, `FE_TONEAREST`, `LC_ALL=C`, and `TZ=UTC`.

---

## 5. Non-Negotiable Engineering Invariants

1. **Zero mutable globals/statics/thread_local** inside `lisan_al_gaib`: every match, referee, RNG engine, logger, player, and coach is strictly instance-owned. Only proven-immutable data (`FormationSet`, `KickTableData`) may be shared via `std::shared_ptr<const T>`.
2. **Narrow role-scoped actor interface:** `IPlayerActor` and `ICoachActor` only exchange typed `ObsEvent`/`CmdEvent` values and cannot access server state, ground truth, simulation RNG, or other agents.
3. **Wire-conversion fidelity:** Every observation generated by `sim` passes the exact IEEE-754 `double` values produced after upstream v18 wire quantization/formatting and parsing (never raw unrounded server coordinates).
4. **Preserved player-local RNG seed:** Each `PlayerContext` owns an independent `std::mt19937` seeded to `49827140` for `LocalizationDefault` particle resampling.
5. **Fail-closed competition protocol enforcement:** Reject `fullstate`, `see_global` on players, offline trainer commands/audio, `(error ...)`, cross-role violations, and malformed binary records immediately.
6. **Exact Profile E1 synchronous round contract:** Scripted 24-agent registration (`L01..L11`, `R01..R11`, `LC`, `RC`), exact `synch_offset`/`synch_see_offset`/`send_step`/`sense_body_step`/`send_vi_step` timeline, `done`-gated rounds, one `std::shuffle` of active players in canonical order per decision round, canonical `(side, unum)` audio & coach order, and clean `time_over` `(bye)` drain.

### Referee dismissals and the frozen reference

Runtime D [patch `0004`](../battlefield/ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch#L711) aborts when any player is disabled before `time_over`. The ten frozen matches contain no dismissals. Their 67,519 ULG6 frames contain no red-card or discard flags, and their 240 observation streams contain no red-card announcements. All 49 artifacts per seed and the commit diagnostics remain exact parity requirements.

For dismissal cases the embedded engine follows pinned rcssserver 19.0.0 (`ce870013`). In [`src/stadium.cpp`](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L1228-L1276), `Stadium::yellowCard` announces a second yellow and then red, and `Stadium::redCard` announces a direct red. The player hears the announcements before [`Player::discard`](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/player.cpp#L460-L509) disables the slot and releases any held ball. After the round's player and coach commands, [`Stadium::removeDisconnectedClients`](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L1985-L2000) disables the slot again and removes it from the remote-player and listener lists. Other player disconnects before shutdown fail the embedded match.

The engine keeps each original identity and trace slot. A dismissal ends that player's decisions immediately, including further commands in the current batch. Later rounds shuffle the remaining players once in canonical input order and retain both coaches. Player-type changes can reset visible card bits, so the slot records dismissal until match reset. The `[cards]` tests check these semantics and repeatability independently of D.

---

## 6. 5-Layer Pure-C++ Catch2 Unit Testing Strategy

All verification runs natively in C++20 via Catch2 v3 with **zero Python scripts**:

| Layer | Catch2 Tags | Ground Truth & Verification |
| :--- | :--- | :--- |
| **Layer 0** | `[fixture]`, `[protocol]` | Read-only C++ decompression (`liblzma` + POSIX `ustar`) & SHA-256 verification of `checksums.sha256` and `artifacts.sha256`; 0-byte Trace v1 decode → re-encode round-trip across all 48 `.obs`/`.cmd` streams; fail-closed negative tests. |
| **Layer 1** | `[unit]`, `[isolation]` | Component tests: `MatchRng`, 18 `HeteroPlayer` profiles vs frozen `OBS_PLAYER_TYPE` across all 10 seeds, v18 wire quantization, ball/player physics & collisions, all referee rules, canonical audio routing, and zero-leak isolation tests (same-process `seed_A -> seed_B -> seed_A`, interleaved `PlayerContext`s with perturbed `LocalizationDefault` draws, stamina, tackle, and coach resets). |
| **Layer 2** | `[sim]`, `[snapshot]` | Open-loop simulator replay: feed frozen typed `.cmd` streams (24 agents) into `sim::MatchEngine`; assert **0-byte diff** on `commit_diag.jsonl` (exact round/RNG/perm), all 24 `.obs` streams, and `match.rcg`. |
| **Layer 3** | `[agent]`, `[snapshot]` | Open-loop agent replay: feed frozen typed `.obs` streams into `HeliosCoach` (`LC`, `RC`) and `HeliosPlayer` (`L01..R11`), individually and all 24 interleaved on one thread; assert **0-byte diff** on all 24 `.cmd` streams. |
| **Layer 4** | `[closed-loop]`, `[snapshot]`, `[snapshot-all]` | Full closed-loop 6,000-cycle match from **seed + frozen configs + `formations-dt/` only** (zero `.cmd` replay). Assert **0-byte diff** across all **49 artifacts** + `commit_diag.jsonl` (`seed_0` fast gate; all 10 seeds `0, 1, 7, 42, 1337, 2026, 99999, 1234567, 1000000007, 2147483647` in `[snapshot-all]`), plus same-process repeatability (`T1 == T2`, `seed_0 -> seed_42 -> seed_0 == frozen seed_0`). |

---

## 7. Gated Execution Milestones (Completed)

1. **Milestone 1 (Complete):** Branch setup, `docs/BATTLEFIELD_CPP_DESIGN.md`, vcpkg feature split & CMake presets, `battlefield_protocol` + pure C++ snapshot harness + Layer 0 passing (0-byte round-trip across all 48 frozen streams).
2. **Milestone 2 (Complete):** `battlefield_sim` + `battlefield_ulg6` + Layer 1 & Layer 2 passing (byte-exact open-loop `cmd -> obs + match.rcg + commit_diag` across all 10 frozen seeds).
3. **Milestone 3 (Complete):** `IPlayerActor`/`ICoachActor` + `CoachContext` + `HeliosCoach` + Layer 3 online coach passing (`LC`/`RC` byte-exact across all 10 frozen seeds + multi-seed reset isolation).
4. **Milestone 4 (Complete):** `FormationSet`, `KickTableData`, isolated world model & HELIOS Base player (`HeliosPlayer`) + Layer 3 player passing (`L01..R11` + `LC`/`RC` 24-interleaved byte-exact across all 10 frozen seeds + multi-seed reset & RNG perturbation isolation).
5. **Milestone 5 (Complete):** `battlefield_runner` (`MatchRunner`, `ArtifactSink`) + umbrella `battlefield.hpp` + Layer 4 full 11v11 closed-loop passing across all 10 frozen seeds (490 mandatory artifacts + 10 `commit_diag.jsonl` = 500 artifacts, 0-byte diff) + runtime-only `e1` build, immutability, zero-network-symbol, and zero-mutable-global audits.

---

## 8. Documented Upstream Parity Behaviours Preserved

During Layer 3 and Layer 4 byte-for-byte verification against the frozen Phase 1 D reference binaries (`rcssserver 19.0.0`, `librcsc a29e97a4`, `helios-base 6fcfbf5b`), five subtle upstream behaviours were identified and faithfully preserved in instance-owned form (with zero patches to `battlefield/ports/` and zero mutable globals):

1. **`WorldModel::M_fullstate_time` default initialization `(0, 0)`:** Upstream `librcsc::WorldModel` omits `M_fullstate_time` from its constructor initializer list, so `GameTime()` defaults to `(0, 0)` rather than `(-1, 0)`. When `hear 0 referee kick_off_l` clears `M_server_cycle_stopped` and `sense_body 0` sets `M_current_time = (0, 0)`, `if (M_fullstate_time == current)` skips `see 0` on that exact cycle. Preserved in `WorldModel::resetAll()`.
2. **`InterceptEvaluator::create("Default")` static-archive linkage in frozen `sample_player`:** In the frozen Phase 1 D `sample_player` binary (linked statically against `libhelios_base_player.a` without `--whole-archive`), `intercept_evaluator_sample.cpp.o` (referenced only via `rcss::RegHolder`) is not linked, so `InterceptEvaluator::create("Default")` returns `nullptr` and `Body_Intercept2018` selects `wm.interceptTable().selfResults().front()`. Preserved in `battlefield/src/agent/player/basic_actions/intercept_evaluator.cpp`.
3. **`BodySensor::parseAttentionto` `sscanf` greedy specifier:** Upstream `librcsc/rcsc/player/body_sensor.cpp` scans `" ( target %7[^)] %d ) %n"`, where `%7[^)]` consumes both the side and uniform number, causing the first `sscanf` to return 1 and leave `M_attentionto_unum == Unum_Unknown (-1)`. Preserved in `battlefield/src/agent/world/body_sensor.hpp`.
4. **`FieldAnalyzer::can_shoot_from` per-process latched `SHOOT_ANGLE_THRESHOLD`:** Upstream `helios-base/src/player/planner/field_analyzer.cpp` defines `static const double SHOOT_ANGLE_THRESHOLD = ( is_self ? 20.0 : 15.0 );`, which latches on the first call to `can_shoot_from` in each player process. Preserved as an instance-owned field `FieldAnalyzer::M_can_shoot_angle_thr` (reset in `FieldAnalyzer::reset()`), maintaining complete agent isolation while matching upstream per-process behaviour.
5. **Explicit full-state reset across multi-seed reuse:** All isolated managers—including `ShortDribbleGenerator::M_queued_action_time`/`M_queued_action`, `FieldAnalyzer::M_can_shoot_angle_thr`, `LocalizationDefault::M_rng` (`mt19937(49827140)`), `ActionChainHolder`, `Strategy`, and `KickTable`—are explicitly reset in `reset()`, verified by multi-seed sequential reuse tests (`seed_0 -> seed_42 -> seed_0`).

---

## 9. Verification Summary

- **Runtime-only build (`cmake --preset e1 && cmake --build --preset e1`):** Succeeds cleanly with `-fno-fast-math -ffp-contract=off` and zero test dependencies (`catch2`, `liblzma`, `nlohmann-json`, `rcssserver`) installed in `build-e1/vcpkg_installed/`.
- **Catch2 / CTest suite (`ctest --preset e1-test --output-on-failure`):** All **23 tests** pass across Layers 0–4, including full closed-loop 11v11 + 2 online coaches verification across all **10 frozen seeds** (`seed_0`, `seed_1`, `seed_7`, `seed_42`, `seed_1337`, `seed_2026`, `seed_99999`, `seed_1234567`, `seed_1000000007`, `seed_2147483647`) — **490 mandatory artifacts + 10 `commit_diag.jsonl` with 0-byte diff**.
- **Symbol audit (`nm`):** Zero networking/socket symbols (`socket`, `sendto`, `recvfrom`, `bind`, `connect`, `select`, `poll`, `epoll_wait`) and zero mutable global/static variables across all 5 static libraries (`libbattlefield_{protocol,sim,agent,runner,ulg6}.a`).
- **Immutability & patch hygiene:** `snapshots/` is 100% untouched (`git status`/`git diff` empty, all 10 `checksums.sha256` verified) and `battlefield/ports/` is 100% untouched (zero new upstream patches).
