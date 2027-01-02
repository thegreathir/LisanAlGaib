# Mutable state inventory

Each upstream player, coach and server normally gets a separate process. In [Battlefield](../battlefield/README.md) these objects share a thread for each round. Independent matches can resume on different workers. Give every mutable value an owner and reset point. A thread-local cache would still mix players on that thread.

The tables record known state and the tests that exercise it. Retain the IDs when updating an entry. For new globals, singletons, lazy initializers and address-dependent ordering, record their upstream source, embedded owner, readers and writers, reset behavior and regression coverage.

## Match state

[MatchEngine](../battlefield/include/lisan_al_gaib/sim/match_engine.hpp) owns the simulation state and initializes it on reset. [Simulation replay](../battlefield/tests/layer2_sim_snapshot/) checks observations, round order, RNG checkpoints and log bytes. [Unit tests](../battlefield/tests/layer1_unit/) exercise interleaved matches and seed reuse.

| ID | Upstream state | Embedded ownership and reset |
| --- | --- | --- |
| S-01 | [DefaultRNG](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/random.h#L45) and the once-seeded type generator | Physics, audio and shuffles use the match’s [MatchRng](../battlefield/include/lisan_al_gaib/sim/rng.hpp). [Type generation](../battlefield/src/sim/hetero_player.cpp) uses a separate generator initialized from the effective seed on each call. |
| S-02 | [Delayed effects](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/stadium.cpp#L2191-L2219) and object identities | The engine resets the long-kick time and stoppage guards, tracks objects by match-local indices and maintains separate movement, player and listener orders. |
| S-03 | [Half counter](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/referee.cpp#L566-L586) | [RefereeSuite](../battlefield/include/lisan_al_gaib/sim/referee.hpp) owns `half_time_count_` and the referee history used for restarts, touches and fouls. Reset all of them for each match. |
| S-04 | [Logger](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/logger.cpp#L759-L842) record suppression | [Ulg6Writer](../battlefield/include/lisan_al_gaib/ulg6/ulg6_writer.hpp) tracks play mode, team names, scores and final-cycle output per log. Repeated games with the same team names must still emit the first team record and close normally. |

A dismissal persists in the player slot until match reset. The [dismissal tests](../battlefield/tests/layer1_unit/test_dismissals.cpp) check remaining players, listener order, ball release and repeatability independently of the frozen seeds.

## Agent state

Each [HeliosPlayer](../battlefield/src/agent/player/helios_player.cpp) owns a [PlayerRuntimeCtx](../battlefield/src/agent/world/iso_context.hpp) and a player instance. Reset each actor for every match. The [agent tests](../battlefield/tests/layer3_agent_snapshot/) compare commands with recorded observations, interleave agents and exercise repeated seeds and independent random draws.

| ID | Upstream state | Embedded ownership and reset |
| --- | --- | --- |
| L-01 | [LocalizationDefault](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/localization_default.cpp#L839-L882) resampling | Each [localizer](../battlefield/src/agent/world/localization_default.cpp) starts with its own MT19937 seeded to `49827140`, independent of the match seed. Resampling draws y, x, then the point index, matching GCC on x86-64. The L02 kickoff regression checks the first ARM64 divergence. |
| L-02 | [WorldModel](https://github.com/helios-base/librcsc/blob/a29e97a4c6cc18f231deed0d3465eab9421113e8/rcsc/player/world_model.cpp#L4168-L4176), visibility and synchronization | Each player resets its [world model](../battlefield/src/agent/world/world_model.cpp), previous teammate history, `ViewGridMap` and `SeeState`. |
| L-03 | Full WorldState archive in WorldModel | The upstream recorder retained up to 6,000 copies per player. Embedded decisions never read this archive. The embedded build omits it and retains the live world, visibility, audio and teammate histories. Replay and closed-loop tests cover all ten seeds. |
| H-01 | [Strategy](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/player/strategy.cpp) | Keep initialization, update times and stamina recovery private to each player. Share read-only formation data. |
| H-02 | Tackle, goalie free kick and other action caches | `PlayerActionCaches` holds the tackle result and angle, goalie movement flags, wait counters, neck scans and action timestamps. Clear them on player reset. |
| H-03 | Planner singletons and time-indexed results | The player owns `ActionChainHolder`, `FieldAnalyzer`, `KickTable` and the action generators. Share only the immutable kick data, including precomputed path vectors. Reset releases the shared path reference and clears local state and candidates. |
| H-04 | [SampleCoach](https://github.com/helios-base/helios-base/blob/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37/src/coach/sample_coach.cpp#L259) substitutions | Each [HeliosCoach](../battlefield/src/agent/coach/helios_coach.cpp) resets its first-substitution flag, world state, communication history and player-type estimates. |
| H-05 | First-call shooting angle threshold | [FieldAnalyzer](../battlefield/src/agent/player/planner/field_analyzer.hpp) remembers the first `can_shoot_from` threshold per player. Reset `M_can_shoot_angle_thr` before a new match. |
| H-06 | Queued dribble and its timestamp | [ShortDribbleGenerator](../battlefield/src/agent/player/planner/short_dribble_generator.hpp) clears both on reset. |

## Compatibility details

- The upstream world model initializes `M_fullstate_time` to `(0, 0)`. This affects the first visual update even with fullstate disabled.
- The [body sensor](../battlefield/src/agent/world/body_sensor.hpp) reproduces the pinned parser’s treatment of `attentionto`. It retains the side and leaves the uniform number unknown.
- The frozen player’s static link omitted the default intercept evaluator registrar. The [embedded factory](../battlefield/src/agent/player/basic_actions/intercept_evaluator.cpp) preserves the fallback to the first self-intercept result.
- The reference verifies the 13 formation files against the manifest. The [embedded loader](../battlefield/src/agent/common/formation_set.cpp) checks parsing and goalie consistency and rejects a disk `kick-table`. Build the shared kick data in memory for the active parameters.
- The reference uses isolated home directories, explicit overlays and built-in pitch landmarks. Keep configuration, player types and protocol history private. Review upstream changes to parameter singletons and pointer ordering alongside the [patch ledger](PATCH_LEDGER.md).

## Resumable runner

| ID | State | Ownership and reset |
| --- | --- | --- |
| S-05 | Registration, per-agent command indices, phase ordinals, immediate commands, think flags and round buffers | Each `MatchSession` owns one callback context. It resets cursors, queues, actors and capture before registration, primes the first think and drains shutdown once. The legacy runner retains its engine and detaches callbacks before the context expires. Resumption tests compare every stream and diagnostic after interleaving and thread migration. |
| S-06 | Session scheduling and shared inputs | Each pool owns a fixed Asio worker set, stable sessions and an atomic flag that rejects concurrent or reentrant access to the pool and its sessions. Only immutable formations and compatible kick data are shared. Duplicate seeds, retained references, worker exceptions and concurrent capture are covered by the pool tests. |
