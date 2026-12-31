# LisanAlGaib — Authoritative Specification (Profile E1)

> **Repository mapping:** This document preserves the authoritative **R2DRL embedded equivalence implementation plan (Decision record · 30 December 2026 · Proposed experimental profile E1)**.
> - C++ core library & overlay ports: `battlefield/` (CMake project `battlefield`, C++ namespace `lisan_al_gaib`)
> - Phase execution plans: [`docs/phases/README.md`](phases/README.md)
> - Living ledgers: [`docs/PATCH_LEDGER.md`](PATCH_LEDGER.md) · [`docs/STATE_INVENTORY.md`](STATE_INVENTORY.md) · [`docs/TRACE_AND_HARNESS.md`](TRACE_AND_HARNESS.md)

---

# R2DRL embedded equivalence implementation plan

**Decision record · 30 December 2026 · Proposed experimental profile E1**

Build a deterministic, distributed 11v11 reference first. Then run the same match inside one C++ process and compare the original game log and every player's inputs and commands. The first deliverable is **two independent Docker matches that agree byte for byte**. The first engineering task is to make the reference independent of how often the server polls its sockets.

**Current evidence.** Source inspection and a 90-invocation C++ experiment are complete. No full match, Docker build, performance benchmark, compatibility test or end-to-end comparison has been completed for this plan. The experiment demonstrates a mechanism for divergence. It does not establish how often matches diverge or whether E1 already works.

## 1. What a release must prove

| Runtime | Definition | Role |
|---|---|---|
| U · upstream | Clean upstream server and separately launched HELIOS Base players using normal UDP. Record any configuration overrides. | Characterize existing behaviour and retain an external evaluation option. Failure to repeat here does not block E1. |
| D · distributed reference | Minimally patched server, real UDP, independent player processes, synchronous logical schedule, original physics, referees, perception and ULG6 logging. Start with unchanged player binaries. | Independent source of expected results for E1. Freeze this build before extracting the embedded core. |
| Q · in-memory text | One process, isolated player and match state, original protocol strings carried over memory queues. | Separate process and scheduling changes from numeric conversion changes. |
| T · typed embedded | One process, typed inputs and commands, original game logger, batched Python API. | Release target. No sockets, text protocol formatting or parsing, or interprocess barriers in the training loop. |

For one immutable scenario and one supplied seed, execute fresh **D1, D2, T1 and T2**. Require D1 = D2, T1 = T2 and D1 = T1 across all 49 mandatory files (`match.rcg`, 22 player `.obs`/`.cmd` pairs, and 2 online coach `.obs`/`.cmd` pairs). Apply the same rule to Q before moving to T. Each run computes decisions live. One differing byte, missing event, illegal command, incomplete match or failed isolation test blocks the affected release.

The game log is compared as original bytes. Player streams use a versioned, lossless encoding of delivered events and submitted commands because T has no UDP packet strings. Retain D packets separately. Do not strip metadata, sort captured events, regenerate a log, replay decisions or apply numerical tolerances.

**Scope of the claim.** A pass establishes embedded equivalence to D for the recorded builds, configurations, scenarios and seeds. It says nothing about arbitrary stock real-time runs. Keep competition certification separate and open until an actual year, launcher, image digests, rulebook, topology, timing, compression and team restrictions are verified and that exact deployment repeats. Never describe a modified server as stock.

## 2. Evidence from the upstream code

The three working trees were clean at inspection. Links below point to pinned revisions. The development revision was checked separately for seed registration. The pins are audit inputs pending a joint build and protocol handshake.

- [rcssserver](<https://github.com/rcsoccersim/rcssserver/tree/ce870013f2c6b31b9e93774abb2822c2f346c287>) · `ce870013f2c6b31b9e93774abb2822c2f346c287`
- [rcssserver develop](<https://github.com/rcsoccersim/rcssserver/tree/9029fb5cc1ce1d3957a415143b2828a43a9f9227>) · `9029fb5cc1ce1d3957a415143b2828a43a9f9227`
- [helios-base](<https://github.com/helios-base/helios-base/tree/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37>) · `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37`
- [librcsc](<https://github.com/helios-base/librcsc/tree/a29e97a4c6cc18f231deed0d3465eab9421113e8>) · `a29e97a4c6cc18f231deed0d3465eab9421113e8`

### 2.1 Why a supplied seed is insufficient

| Verified source finding | Consequence for the design |
|---|---|
| [serverparam.cpp L962](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/serverparam.cpp#L962) comments out registration of `random_seed`. [serverparam.cpp L1448](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/serverparam.cpp#L1448) sets −1. [serverparam.cpp L945](https://github.com/rcsoccersim/rcssserver/blob/9029fb5cc1ce1d3957a415143b2828a43a9f9227/src/serverparam.cpp#L945) and [serverparam.cpp L1444](https://github.com/rcsoccersim/rcssserver/blob/9029fb5cc1ce1d3957a415143b2828a43a9f9227/src/serverparam.cpp#L1444) show the same on develop. [stadium.cpp L180–198](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L180-L198) falls back to start time in seconds and seeds the C generators and DefaultRNG. | The standard parameter table cannot set the simulator seed on these pins. Add a reference-only seed input, validate it before initialization and record the effective value. A printed seed alone is insufficient. |
| [playerparam.cpp L328](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/playerparam.cpp#L328) registers a separate player seed. [heteroplayer.cpp L167–194](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/heteroplayer.cpp#L167-L194) selects the player seed first, then a nonnegative server seed, then random_device. The engine is initialized once. | This controls heterogeneous player generation. The normal stadium path stores the time-derived seed before generating types. Do not assume random_device runs on every match. |
| [random.h L33–55](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/random.h#L33-L55) holds a static MT19937. [random.h L89–103](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/random.h#L89-L103) uses it for random draws. [stadium.cpp L2558–2581](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2558-L2581) shuffles the client vector before receiving. [stadium.cpp L904–916](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L904-L916) shuffles moving objects. [player.cpp L1399–1400](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/player.cpp#L1399-L1400) and [player.cpp L2246–2247](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/player.cpp#L2246-L2247) draw kick and tackle noise. | Even an empty poll can change the next physics draw. The persistent client order can change too. Separating generators alone would leave command order unresolved. |
| [serverparam.cpp L1341](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/serverparam.cpp#L1341) defaults to asynchronous mode. [stdtimer.cpp L81–100](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stdtimer.cpp#L81-L100) sleeps and polls. In synchronous mode [stadium.cpp L2470–2488](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2470-L2488) repeatedly sleeps and receives until completion. [stadium.cpp L2396](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2396) and [stadium.cpp L2515–2535](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2515-L2535) implement a 1,250 ms threshold and missed-cycle handling. | Synchronous mode reduces player timing variability but still polls. E1 must isolate polling from gameplay and invalidate incomplete rounds. |
| [stadium.cpp L562–629](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L562-L629) registers players and appends remote clients. [stadium.cpp L315–355](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L315-L355) tests population and countdowns before automatic kickoff. [start.sh.in L318–355](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/start.sh.in#L318-L355) launches players in the background. | Registration and pre-kickoff history can vary. Enforce a roster handshake and a defined start boundary. Timing sleeps do not confirm registration. |
| [player_agent.cpp L555–655](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/player_agent.cpp#L555-L655) and [player_agent.cpp L1039–1061](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/player_agent.cpp#L1039-L1061) use visual availability and elapsed time in asynchronous decision timing. The synchronous branch bypasses this check. [view_synch.cpp L100–151](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/basic_actions/view_synch.cpp#L100-L151) includes a conditional elapsed-time view adjustment with a synchronous early return. | Record actual sync settings and verify the path taken. A profiling timer or a conditional fallback is not evidence of a changed decision in a particular match. |
| [serverparam.cpp L246](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/serverparam.cpp#L246) and [types.h L205](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/types.h#L205) select version 6 by default. [initsenderlogger.cpp L509–512](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/initsenderlogger.cpp#L509-L512) writes ULG6 plus newline. [initsenderlogger.cpp L546–563](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/initsenderlogger.cpp#L546-L563) writes a start timestamp in JSON. | Choose uncompressed ULG6 for E1. The header check does not prove all output is stable. Verify the complete file including the final cycle. Compare compressed originals separately if another profile requires them. |

### 2.2 Measured effect of an empty poll

The experiment compiled the pinned server's `random.h` and the exact helper extracted from `stadium.cpp`. Each fresh process created 22 mock clients in index order. Every receive returned −1. We seeded DefaultRNG directly, ran zero, one or two polls, then printed the first client index and the next `drand(-0.1, 0.1)`. Platform was x86-64 with GCC 14.2.0 (Debian 14.2.0-19), C++17.

| Seed | Empty polls | First client index | Next draw |
|---:|---:|---:|---:|
| 1 | 0 | 0 | `0.09943696164605312` |
| 1 | 1 | 9 | `-0.06274795772523709` |
| 1 | 2 | 19 | `0.004909632573147277` |
| 42 | 0 | 0 | `0.0593085968575692` |
| 42 | 1 | 1 | `-0.08838327778037755` |
| 42 | 2 | 14 | `0.04439975432911467` |
| 2026 | 0 | 0 | `0.05332180886619473` |
| 2026 | 1 | 18 | `-0.06037178278798903` |
| 2026 | 2 | 3 | `0.03557303470546852` |

Ten fresh invocations per row produced byte-identical printed output within each row. For **all three seeds**, an extra poll changed both the first client and the next draw. The zero-poll control shows that simply deleting the shuffle also changes the sequence. These are sampled numbers, not measured kick displacements. There were no real sockets, players, match logger or external timing in the test. The printed values are specific to this toolchain. The appendix reproduces the measurement.

### 2.3 Mutable state inventory and fixes

Fresh player processes normally give each player a private copy of static state. Reusing one process changes its lifetime and ownership. These are verified declarations and potential failures inferred from their uses. They are not observed full-match failures or an exhaustive list.

| Source and state | Risk and required ownership | Regression |
|---|---|---|
| [random.h L45](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/random.h#L45) and [heteroplayer.cpp L167–194](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/heteroplayer.cpp#L167-L194), shared engine and once-only seed flag | Match owns separate simulation and type engines. Reinitialize both before generating any types. | Run seed A, B, A and compare types and draw sequences to fresh A. |
| [stadium.cpp L2191–2219](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2191-L2219), previous time and stoppage time for delayed effects. [object.cpp L347–366](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/object.cpp#L347-L366), incrementing object ID | Match owns delayed state and object identity allocation. Preserve the exact guard and call phase. | Exercise repeated stopped cycles, delayed actions and object construction after reset. |
| [referee.cpp L479](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/referee.cpp#L479) and [referee.cpp L566–586](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/referee.cpp#L566-L586), half counter | Referee instance owns the counter. A retained value can change kickoff or half transitions. | Compare both halves, extra periods where enabled, and a second game in the same process. |
| [logger.cpp L141](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/logger.cpp#L141), [logger.cpp L759–808](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/logger.cpp#L759-L808) and [logger.cpp L815–842](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/logger.cpp#L815-L842), singleton, final-cycle flag and previous mode, team names and scores | Match owns writer, output stream and record suppression state. Preserve original serialization. | Reuse identical team names and compare the first team record and final cycle of successive logs. |
| [strategy.cpp L132](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp#L132), [strategy.cpp L175](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp#L175), [strategy.cpp L361](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp#L361), [strategy.cpp L552](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp#L552) and [strategy.cpp L1058](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp#L1058) | Per-player strategy, initialization guard, update times and stamina recovery state. | Alternate two players at the same GameTime with different stamina. |
| [bhv_basic_tackle.cpp L196–221](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/bhv_basic_tackle.cpp#L196-L221), cached result and angle. [bhv_goalie_free_kick.cpp L58–60](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/bhv_goalie_free_kick.cpp#L58-L60), movement flags and wait count | Per-player behaviour state. The tackle fast path can reuse a result at the same game time. | Force different tackle opportunities at identical times. Swap evaluation order. Reset goalkeepers. |
| [action_chain_holder.cpp L60](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/planner/action_chain_holder.cpp#L60) and [action_chain_holder.cpp L122–124](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/planner/action_chain_holder.cpp#L122-L124), [field_analyzer.cpp L76](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/planner/field_analyzer.cpp#L76), [kick_table.cpp L717–724](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/basic_actions/kick_table.cpp#L717-L724), [shoot_generator.cpp L101](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/planner/shoot_generator.cpp#L101) | Player owns planner, evaluator references, analysis and time-indexed results. Share tables only after proving immutability. | Compare individual decisions to isolated processes before and after interleaving all 22 players. |
| [localization_default.cpp L839–882](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/localization_default.cpp#L839-L882), static resampling engine | Each player gets a **private MT19937 initialized to 49827140**, exactly as in fresh upstream processes. Do not substitute a derived seed. | Give two players identical resampling inputs and perturb only one player's draw count. |
| [world_model.cpp L4168–4176](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/world_model.cpp#L4168-L4176), previous teammate state. [view_grid_map.cpp L151–157](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/view_grid_map.cpp#L151-L157), last update time. [see_state.cpp L47](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/see_state.cpp#L47), synchronization flag | Private WorldModel history, visibility and session state. | Feed different visual histories at the same cycle and compare to independent clients. |
| [sample_coach.cpp L259](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/coach/sample_coach.cpp#L259), first substitution flag | Each online coach owns its own `CoachContext` (including first substitution flag, coach world model, and freeform/advice state). Online coaches (`LC`/`RC`) are mandatory in E1. | Test repeated substitution schedules and consecutive matches with online coaches in one process. |

Before declaring isolation complete, inventory writable namespace variables, class statics, function statics, thread-local caches, mutable singletons and lazy initialization across all compiled units and dependencies. Record symbol, owner, reset point, readers, writers and test. Review parameters, player type sets, buffers, counters, factories and address-dependent iteration. Thread-local storage alone cannot isolate two players on one worker. Keep immutable shared data read-only and tied to the manifest.

## 3. Build the distributed reference

Everything from here through the release checklist is proposed engineering work. The design deliberately changes timing and command ordering relative to U. These changes belong in D before the embedded port begins.

### Milestone 0 · Pin the scenario and build the tools

1. Build clean U in Docker. Record dependency versions and verify HELIOS loads the intended librcsc. Confirm all clients negotiate the configured protocol and receive valid player parameters. Archive a clean-tree check, source and binary hashes and any necessary compatibility changes. A patched build needs a distinct name.
2. Create a versioned manifest with image digests, repository SHAs, patch hashes, compiler and standard library, architecture and CPU features, floating-point flags and rounding mode, locale, timezone, server/player/coach overlays, cryptographic SHA-256 hashes of all 13 active formation `.conf` files (enforcing a strict allowlist with zero stray files such as `kick-table` and zero duplicate copies across the repo/install tree), expected `player_param` invariants, team names, side mapping, model hashes, schedule version, trace schema, seed and expected roster. Disable fast-math and pin contraction, inference backend and thread settings. Ensure `rcssserver` never reads stale `~/.rcssserver/*.conf` or `$RCSS_CONF_DIR` files and never enables `libexpat` landmark XML I/O. Verify effective `server_param`, `player_param`, and formation hashes at runtime.
3. Run U twice as a diagnostic if available. Record actual simulator and type seeds, kickoff timing, registration mapping and first differing event. Runs with different effective seeds are uncontrolled observations. Do not spend the project trying to force U to repeat.
4. Build a capture harness and a strict comparator before the first D trial. Capture at player receive and send boundaries, validate both endpoints and retain datagram boundaries. Keep diagnostics inaccessible to agents.

**Exit test.** One clean launch reaches normal completion with a verified roster and complete captures. Archive the baseline or document an unavailable upstream deployment. A working distributed build is required for E1.

### Milestone 1 · Make D independent of scheduling

**Seed contract.** Accept one nonnegative integer in the range 0 through 2,147,483,647. Reject invalid values and implicit time fallback. Set the simulator seed before stadium initialization. Leave the heterogeneous seed at its negative fallback so it inherits the simulator seed, then verify both effective values. Keep type generation separate. Preserve fixed upstream player-local seeds. Disable stochastic policy sampling for acceptance. Record any additional stream and its exact initialization rule.

**Scheduling contract.** Preserve the pinned synchronous timer's event ordering and offsets, including stopped cycles. [synctimer.cpp L54–132](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/synctimer.cpp#L54-L132) shows simulation, body, visual, synchronized visual, coach and think events are scheduled at different thresholds. Do not collapse them into one unconditional sensor update.

1. Admit all 24 competition agents in a scripted order: 22 players (`L01`–`L11`, `R01`–`R11`) with distinct team names and explicit goalkeepers on port 6000, plus both online coaches (`LC`, `RC`) on port 6002. Confirm each assigned side/uniform (or `(init ok)` for online coaches) before admitting the next. Drain initialization and required setup messages in declared phases. Freeze logical advancement until the full 24-agent roster is complete. Verify that startup succeeds without client timeouts. Define and test an explicit readiness handshake if necessary and label any modified client.
2. Open an input round keyed by match, cycle, stopped-cycle count, event phase and round ordinal. Deliver the scheduled observations before decisions (including `sendCoachMessages()` / `see_global` for online coaches). Collect UDP bytes into private per-client queues (across all 22 players and 2 online coaches) without invoking gameplay handlers, advancing logical time, shuffling gameplay vectors or touching the simulation RNG.
3. Treat `done` as a completion marker for all expected agents (both players and online coaches in synchronous mode). [action_effector.cpp L500–503](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/action_effector.cpp#L500-L503) constructs it for players and `OnlineCoach::parse_command` tracks `M_done_received` for online coaches. Parse framing without applying commands. Account for all datagrams and multiple commands per datagram. A marker alone cannot prove UDP delivery. Validate outgoing capture against intake, reject gaps, duplicates, late packets or ambiguous order and abort on watchdog expiry. If ordering cannot be verified live, add a separately versioned transport envelope and relabel that client profile.
4. Commit the complete round exactly once. For E1, start from a canonical roster ordered by side then uniform (with online coaches committed in canonical `LC`, `RC` order at their specified phases), apply one seeded shuffle of the canonical player roster per decision round and preserve each client's command order. Use the existing simulation engine for this logical shuffle in both D and T. Log the resulting permutation in diagnostics. Keep setup/control phases separate. Preserve delayed effects, command validation, noise draws, counters, coach substitutions/freeform queues and acknowledgments at their specified phases.
5. Continue the upstream scheduler through restarts, halves and normal termination. No player receives a partial update from the current commit. Wall time can abort a stalled test but cannot choose a fallback action, skip a player or advance physics. Close the original logger before comparing files.

This single logical shuffle is an E1 design choice. Upstream can shuffle a previously shuffled vector many times. Changing that history changes the random sequence. Keep a patch ledger for seed input, startup, collection, commit order and failure handling. Preserve original physics and referee code, and independently review the patch to prevent a shared mistake from becoming the specification.

**Exit test.** D1 and D2 must agree at all 49 files for a full match, then under CPU contention and deliberately delayed clients within the watchdog budget. Inject extra empty polls and vary client arrival order across players and online coaches. Require stable commit permutations and RNG checkpoints. An intentionally missing client (player or online coach) must fail the run. Freeze the D image and expected scenario manifest before porting.

## 4. Allow legal competition communication; forbid out-of-band channels

[player.conf L3–14](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player.conf#L3-L14) configures protocol 18, synchronized vision, and communication on (`use_communication : on`). [coach.conf](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/coach.conf) configures the online coach (`version : 18`, port `6002`, `use_eye : on`, `hear_say : on`).

For E1, **every officially documented RoboCup 2D competition communication channel routed through `rcssserver` is allowed** on both teams:
- **Player communication:** `say` (spoken audio subject to server `audio_cut_dist`, `hear_capacity`, and `hear_decay`), `ear` (`on`/`off`), `attentionto`, `pointto` (arm pointing + `point_dir` in `see`), and legal `hear` deliveries (referee, self, teammates, opponents, and online coaches).
- **Online coaches (`LC`, `RC` on port 6002):** Both teams run an online coach in every E1 scenario. Official online coach protocol messages—`init`, `eye` (`see_global` for coaches only), `ear`, `say` (CLang / freeform advice within server limits), `change_player_type` (heterogeneous player substitutions), `team_graphic`, `team_names`, `look`, `check_ball`, `compression`, `done`, `bye`—are legal and captured in `LC.{obs,cmd}` and `RC.{obs,cmd}`.

**What is strictly forbidden (fail-closed):**
1. **Out-of-band workarounds and hidden channels:** Reading or writing shared files, direct agent-to-agent sockets or IPC, shared memory, wall-clock signaling, reading another agent's private memory/state, or accessing server internals, authoritative truth buffers, simulation RNG handles, or diagnostic logs.
2. **Non-competition privileged server inputs:** Player full-state (`server::fullstate_l = false`, `server::fullstate_r = false`, `--use_fullstate false --debug_fullstate false`), offline trainer (`server::coach = false`, `server::coach_w_referee = false`, port `6001`), monitors (`server::max_monitors = 0`, `server::send_comms = false`), debug servers, and offline logging.
3. **Cross-role or unauthorized protocol traffic:** A player receiving `fullstate` or `see_global`, a player submitting coach/trainer commands (`eye`, `change_player_type`, `freeform`, `team_graphic`, `start`, `recover`, `change_mode`), a coach submitting offline trainer commands, or server `(error ...)` responses. Fail closed at submission and decoding even if the upstream server would ignore the message.

| Component | Allowed reads | Allowed writes |
|---|---|---|
| Server | Authoritative state and submitted player/coach commands | Legal per-role sensor/audio events, state changes, and game log |
| HELIOS player (`L01–L11`, `R01–R11`) | Own legal port-6000 input history (including legal `hear` audio & `point_dir`), public init data, and private memory | Own legal port-6000 commands (including `say`, `pointto`, `ear`, `attentionto`) and private state |
| Online coach (`LC`, `RC`) | Own legal port-6002 input history (including `see_global`, heard player/referee audio, `clang`), public init data, and private memory | Own legal port-6002 commands (`eye`, `ear`, `say`/CLang/freeform, `change_player_type`, `team_graphic`, `team_names`, `look`, `check_ball`, `done`, `bye`) and private state |
| Frozen RL actor | Own derived features from legal protocol inputs (including legal received `hear` / coach messages), local mask, private recurrent state, and fixed weights | Own legal action (including legal `say`/`pointto` if enabled in action space) and private recurrent state |
| Trainer, evaluator and audit tools | Completed transitions and separate privileged diagnostics | Offline updates, traces, and reports outside live decisions |

Bind controlled agents to fixed identities. Derive masks from local knowledge. Never select a player by true ball distance. Exclude rewards, hidden identities, other agents' private features, future events, shared mutable inference buffers, and cross-row attention from live actors. Disable batch-dependent normalization and weight updates during a match. Enforce OS-level isolation in distributed runs (distinct per-agent UIDs, root-only diagnostics, no shared writable workspace) so live processes physically cannot communicate through files, clocks, sockets, IPC, or caches.

Compile player and online coach adapters against narrow role-specific sensor and command interfaces without server pointers, truth buffers, RNG, or diagnostic hooks. Use only reviewed native code and restricted inference inside one address space. Run untrusted code externally. Automated tests cannot establish intent or contain arbitrary hostile native code.

**Stock label.** Preserve the clean external player and online coach executables (`sample_player`, `sample_coach`) and `librcsc` library with their hashes. Verify supported settings by capture. If readiness or transport verification requires a client patch, declare that case incompatible with a stock-player/stock-coach claim. Record the change, use the same declared behavioural profile on both sides, and identify the embedded opponent as embedded HELIOS. Never silently replace the independent opponent.

## 5. Port in independently testable stages

### Milestone 2 · Isolate state while retaining UDP

Extract instance-owned match, team, player, and online coach state. Keep D frozen and runnable separately. Start with one match, one thread, one context per player, and one context per online coach. Move mutable state from the inventory into its owner, preserving construction order and upstream reset values. Rebuild with the UDP frontend still active after each subsystem change. Compare to D before changing transport.

Test fresh construction, repeated reset, A–B–A seeds, two environments interleaved on one thread, worker migration, reversed player evaluation with fixed input histories, and repeated online coach substitution schedules. Include stopped time, goalkeepers, half transitions, legal speech/pointing/coach advice, and final log closure. Run memory and race diagnostics separately from timed benchmarks.

**Exit test.** The refactored UDP build passes against frozen D. No unclassified mutable gameplay state remains.

### Milestone 3 · Replace UDP with in-memory text queues (Q)

Move clients and server into one process. Preserve the original serializers and parsers in both directions. Keep event boundaries, order, counters, logical timing and the same commit schedule. Preserve packet payloads in test mode. Compare D and Q at the protocol payload boundary as well as at the mandatory trace and log boundaries. A payload discrepancy must be explained and resolved before removing text.

**Exit test.** Two fresh Q runs agree with each other and with D. Reused instances match fresh instances. No new gameplay change is hidden in transport code.

### Milestone 4 · Replace text with typed events (T)

Introduce typed delivery at the semantic boundary immediately after protocol decoding. Preserve information lost by the original wire conversion. For example, if the server rounds a value before sending it, the typed client must receive the value obtained after that rounding and parsing. Never pass through an unrounded internal coordinate. Preserve missing fields, signed values, identity uncertainty, field order, limits, visibility, noise and hearing. Apply corresponding conversion rules on the command path before server execution.

Use the original librcsc perception and WorldModel path. Keep the game logger attached to the active server. Compare actual typed events with independent decoding of D traffic. Test rounding boundaries, unseen balls, ambiguous players, view changes, simultaneous kicks, fouls, restarts, delayed messages, side changes and command rejection. Where instrumentable, compare per-cycle WorldModel outputs, features and masks. Label inaccessible stock internals as unverified.

**Exit test.** T passes against D and Q. Verify the training path contains no networking, protocol formatting or parsing, and no process barrier. The test-only trace encoder and original game logger remain separate from the actor path.

### Milestone 5 · Add the Python interface and scale

Expose batched `reset(seeds, scenario_ids)` and `step(actions)` over preallocated buffers. Bind each action row to a fixed match and player. Provide legal per-player observations, local action masks, slot validity and termination flags. Keep rewards and privileged diagnostics in separate training outputs. Define buffer lifetime, slot reset and invalid-action behaviour. Never silently reset a finished match before its terminal transition and log are captured.

First compare one serial environment with D using identical frozen preprocessing and inference. Then parallelize independent matches. Vary neighbouring batch rows, batch size, worker count, scheduling order, SIMD and inference backend. Re-run parity after every numerical or scheduling change. Report match cycles per second, CPU time per cycle, peak memory, inference throughput and reset cost against D on the same hardware. Separate capture-enabled and training measurements. Establish speed targets only after correctness.

## 6. Comparison harness and continuous integration

Implement the following runner contract. The earlier outline mentioned a companion comparator, but no such implementation was verified here. The command below is a target interface.

```sh
python3 parity.py --reference ./run-docker --embedded ./run-embedded \
  --seed 42 --out results/seed42
```

Each runner receives `SEED` and an existing empty absolute `OUTPUT_DIR`. Supply the immutable scenario manifest read-only. Use a fresh root per invocation and deny runners access to other results. Start independent live matches. Verify the seed, roster, legal traffic, command completeness, normal end condition, closed log and successful process exits. On failure, preserve diagnostics and tear down all children and containers.

| Mandatory artifact per run | Count | Contents |
|---|---:|---|
| `match.rcg` | 1 | Original complete uncompressed ULG6 bytes. Only the staging filename changes. |
| `L01.obs` through `L11.obs` and `R01.obs` through `R11.obs` | 22 | All delivered player inputs in order, including initialization, control, referee/player/coach audio, visual, and body events. |
| Same player names with `.cmd` | 22 | All submitted player commands in order, including initialization, `say`, `pointto`, `ear`, `attentionto`, view changes, protocol controls, and `done`. |
| `LC.obs` and `RC.obs` | 2 | All delivered online coach inputs in order (`init ok`, params, `see_global`, heard audio, `clang`, `change_player_type`, `ok`, `think`). |
| `LC.cmd` and `RC.cmd` | 2 | All submitted online coach commands in order (`init`, `eye`, `ear`, `team_names`, `say`/CLang/freeform, `change_player_type`, `team_graphic`, `done`, `bye`). |

Also archive the manifest, completion report, original D datagrams, captured sequence accounting, diagnostic phase and RNG checkpoints, binary hashes and artifact checksums. Runtime-specific evidence need not match across runtimes. Validate the common scenario fields separately. Never accept equal empty files or treat a hash match as proof that a match finished.

**Trace v1 proposal.** Use a fixed magic and schema version, agent identity (`side`, `uniform`, `agent_role`) and direction in each header. Encode records using a length prefix, zero-based stream index, signed simulation cycle, stopped count, phase, message ordinal, event kind, presence bitmap and ordered typed fields. Reserve a pre-initialization cycle sentinel. Specify widths, network byte order, string lengths, numeric types and exact floating-point bit patterns per protocol field in a checked-in schema. Preserve unknown fields by failing closed until supported. Keep host timestamps only in separate diagnostics. D uses an independent decoder on captured player and online coach traffic. T records the actual values crossing its API. Never synthesize an embedded trace from D.

**Failure procedure.** Compare all bytes and lengths, including trailing bytes. Report file, first zero-based differing offset, expected and actual bytes or EOF, player, cycle, stopped count and phase. Locate the earliest causal mismatch across streams using the schedule. Inspect initialization and types first, then delivery, WorldModel, policy output, submitted commands, commit permutation, RNG state, physics and logger. Use replay only for diagnosis. Add a regression case before accepting a fix.

### Release matrix

| Test | Required result |
|---|---|
| Full 11v11, seeds 1, 42 and 2026, both side assignments, HELIOS vs HELIOS then frozen RL vs HELIOS | Four live runs per case. With two matchups and two side assignments this is 12 cases and 48 executions per target execution mode. Use distinct identities even for identical teams. |
| Serial and multi-worker runs, fresh and reused slots, moved matches, delayed clients and extra polls | Each target matches the same pinned D scenario. Include the actual worker configuration in the report. |
| Fixed legal history with altered hidden state, unrelated player memory, other batch rows or neighbouring matches | Target player's observations, features, masks and decisions remain identical. Hold the legal history fixed in this isolation test to exclude legitimate interaction through play. |
| Out-of-band file/socket/shared-memory leak, `fullstate`, offline trainer, cross-role/unauthorized command (e.g., player sending coach command or receiving `see_global`), missing agent, timeout or dropped trace | Explicit rejection and failed run. |
| Mutate one game-log byte, alter one observation, truncate a stream, delete one command file or change a manifest field | Comparator or validator must fail and identify the affected artifact. |

Run focused unit tests on every change, full D versus candidate comparisons before merging behavioural changes, and the complete matrix before release. Archive first divergences and add their seeds. If D changes, issue a new profile revision and repeat its self-comparison. Never update expected outputs merely to clear a failure.

## 7. Implementation order and stop conditions

| Priority | Deliverable | Stop condition |
|---|---|---|
| 1 | Pinned build, 24-agent traffic capture and verified competition roster (22 players + 2 online coaches) | Unknown effective seed, unsupported protocol, missing input or illegal/out-of-band channel |
| 2 | Two matching D runs under load | Any dependence on receive count, registration race, deadline or incomplete round |
| 3 | Instance-owned UDP build, then Q | Reset leak, cross-player state or changed protocol output |
| 4 | T with typed sensors and commands | Any lost field, rounding change or differing byte |
| 5 | Frozen RL and batched Python release | Batch interference, worker-dependent output or failed negative test |

The main engineering uncertainty is achieving a complete, unambiguous live input round with the original UDP clients. Test that before undertaking the larger state migration. Source inspection does not support a calendar estimate or throughput promise. Re-estimate after the first full D comparison and the mutable-state inventory.

## Appendix · Reproduce the empty-poll test

Run the following shell block from a writable directory containing the pinned `rcssserver` checkout. It checks the revision and relevant tracked files, extracts the helper, compiles a temporary test, and uses `cmp` to check the nine repetitions against the first process for every condition. Output columns are seed, polls, first zero-based client index and next draw. No server build or match is required.

```sh
set -eu
test "$(git -C rcssserver rev-parse HEAD)" = ce870013f2c6b31b9e93774abb2822c2f346c287
git -C rcssserver diff --exit-code HEAD -- src/random.h src/stadium.cpp
tmp=$(mktemp -d ./poll.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
{
cat <<'CPP'
#include "rcssserver/src/random.h"
#include <vector>
#include <iostream>
#include <iomanip>
struct Client { int recv(){return -1;} };
CPP
sed -n '2558,2575p' rcssserver/src/stadium.cpp
cat <<'CPP'
int main(int argc,char**argv){
  DefaultRNG::seed(std::stoi(argv[1]));
  Client c[22]; std::vector<Client*> v;
  for(auto& a:c)v.push_back(&a);
  for(int i=0;i<std::stoi(argv[2]);i++)recv_from_clients(v);
  std::cout<<argv[1]<<" "<<argv[2]<<" "<<v.front()-c<<" "
           <<std::setprecision(16)<<drand(-0.1,0.1)<<"\n";
}
CPP
} > "$tmp/p.cpp"
g++ -I. -std=c++17 "$tmp/p.cpp" -o "$tmp/p"
for s in 1 42 2026; do
  for k in 0 1 2; do
    "$tmp/p" "$s" "$k" > "$tmp/first"
    for i in $(seq 2 10); do
      "$tmp/p" "$s" "$k" > "$tmp/repeat"
      cmp "$tmp/first" "$tmp/repeat"
    done
    cat "$tmp/first"
  done
done
```
