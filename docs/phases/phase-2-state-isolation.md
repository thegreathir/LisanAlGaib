# Phase 2 — State Isolation in `battlefield` (Retaining UDP)

**Maps to:** Milestone 2 & §2.3 ([`SPEC.md`](../SPEC.md) §2.3, §5)
**Runtime:** Instance-owned C++ core in `battlefield/` (`namespace lisan_al_gaib`) with **UDP frontend retained**
**Status:** Not Started

---

## 1. Objective

Eliminate all cross-match and cross-player mutable global/static/singleton state across `rcssserver`, `librcsc`, and `helios-base` by migrating ownership into instance-scoped objects under `namespace lisan_al_gaib` inside `battlefield/`, **while keeping the UDP transport unchanged** so every subsystem migration is validated directly against frozen **D**.

---

## 2. Prerequisites

- Phase 1 exit test passed and **D** Docker image & scenario manifest frozen.
- Keep frozen **D** runnable independently throughout Phase 2.

---

## 3. Scope & Tasks

### 3.1 Exhaustive Mutable-State Audit
Complete [`STATE_INVENTORY.md`](../STATE_INVENTORY.md) across every compiled translation unit and dependency of `rcssserver`, `librcsc`, and `helios-base`:
- Writable namespace-scope variables
- Class static members and function-local statics
- `thread_local` caches (never rely on `thread_local` to isolate multiple players on one worker thread)
- Mutable singletons and lazy initializers (parameters, player type sets, buffers, counters, factories)
- Pointer/address-dependent iteration (`std::set`/`std::map`/`std::unordered_*` keyed by raw pointers)
- Record symbol, target owner, reset point, readers, writers, and dedicated regression test for every item.
- Prove strict immutability for any shared read-only lookup table and bind it to the scenario manifest.

### 3.2 Incremental Subsystem Migration (`namespace lisan_al_gaib`)
Start with one match, one thread, one context per player, and one context per online coach. Migrate subsystems incrementally, rebuilding and checking parity against frozen **D** over UDP after each subsystem:
- **Match / Server state:**
  - Separate match-owned simulation RNG and heteroplayer type-generation RNG (`S-01`), both reinitialized before generating types
  - Match-owned delayed-effect timestamps and object ID allocator (`S-02`) preserving exact guards and call phases
  - Referee-owned half counter (`S-03`)
  - Match-owned ULG6 `MatchLogger`, output stream, final-cycle flag, and record suppression state (`S-04`) preserving exact original serialization
- **Player / `librcsc` state:**
  - Per-player private particle-filter MT19937 initialized to **`49827140`** (`L-01`, exact upstream constant — never a derived seed)
  - Per-player private `WorldModel` history, `ViewGridMap` update timestamp, and `SeeState` sync flag (`L-02`)
- **Player / `helios-base` state:**
  - Per-player `Strategy`, init guard, update timestamps, and stamina recovery state (`H-01`)
  - Per-player `Bhv_BasicTackle` cached results/angles and `Bhv_GoalieFreeKick` flags/wait counts (`H-02`)
  - Per-player `ActionChainHolder`, `FieldAnalyzer`, `KickTable`, `ShootGenerator` (`H-03`; share only verified-immutable tables)
- **Online Coach / `helios-base` & `librcsc` state:**
  - Per-team `CoachContext` owning `SampleCoach` first substitution flag (`H-04`), coach world model, freeform/CLang state, and any discovered coach statics across `librcsc/rcsc/coach/` and `helios-base/src/coach/`
- Preserve exact upstream construction order and reset values; record all port patches in [`PATCH_LEDGER.md`](../PATCH_LEDGER.md) under `isolation`.

### 3.3 Isolation, Lifecycle & Sanitizer Verification Suite
Build focused C++ tests under `battlefield/tests/` covering:
- Fresh construction vs repeated in-place reset (identical team names, first team record, final cycle)
- `A → B → A` seed sequence vs fresh `A` (heteroplayer types + RNG draws)
- Two independent environments interleaved cycle-by-cycle on a single thread
- Moving a match between worker threads mid-game
- Reversed player evaluation order with fixed legal input histories
- Stopped cycles, delayed effects, goalkeepers, half transitions, legal speech/pointing/coach advice, repeated online coach substitution schedules (`LC`/`RC`), and final log closure
- AddressSanitizer, UndefinedBehaviorSanitizer, and ThreadSanitizer runs (kept separate from timed benchmarks)

---

## 4. Deliverables

- Completed [`STATE_INVENTORY.md`](../STATE_INVENTORY.md) with zero unclassified mutable gameplay state
- Instance-owned C++ `battlefield` core (`namespace lisan_al_gaib`) still operating over UDP
- Isolation, reset, A–B–A, interleaving, and migration regression test suite in `battlefield/tests/`
- Updated [`PATCH_LEDGER.md`](../PATCH_LEDGER.md)

---

## 5. Exit Test

1. Refactored UDP build agrees byte-for-byte with frozen **D** across all 49 mandatory files.
2. All isolation, reset, A–B–A seed, interleaving, worker-migration, reversed-order, and sanitizer tests pass.
3. Zero unclassified mutable gameplay state remains in [`STATE_INVENTORY.md`](../STATE_INVENTORY.md).

---

## 6. Stop Conditions

- Any reset leak or second-game divergence (e.g., missing first team record, shifted half counter, stale RNG)
- Any cross-player state contamination when interleaving 22 players or reversing evaluation order
- Any differing byte vs frozen **D** while still on UDP
- Any sanitizer (ASan/UBSan/TSan) error in isolated gameplay code

---

## 7. Out of Scope

- Replacing UDP sockets with in-memory queues (Phase 3)
- Removing text protocol serialization/parsing (Phase 4)
- Python bindings or RL actor integration (Phase 5)
