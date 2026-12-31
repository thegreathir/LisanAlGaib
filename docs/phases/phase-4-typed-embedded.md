# Phase 4 — Typed Embedded Core (**T**)

**Maps to:** Milestone 4 & §4 ([`SPEC.md`](../SPEC.md) §1, §4, §5)
**Runtime:** **T** (one C++ process in `battlefield`, typed inputs & commands, original ULG6 logger)
**Status:** Not Started

---

## 1. Objective

Replace in-memory text protocol serialization and parsing with **typed C++ sensor events and commands** inside `battlefield/` (`namespace lisan_al_gaib`), achieving exact byte-for-byte parity with **D** and **Q** (`T1 == T2 == Q1 == D1`) while eliminating all sockets, text formatting/parsing, and IPC barriers from the training hot path.

---

## 2. Prerequisites

- Phase 3 exit test passed (`Q1 == Q2 == D1` at both payload and 49-file boundaries).

---

## 3. Scope & Tasks

### 3.1 Typed Delivery with Exact Wire-Conversion Fidelity
- Introduce typed sensor delivery at the exact semantic boundary immediately after protocol decoding.
- **Preserve all information loss of the original wire protocol:**
  - Wherever the upstream server rounds, quantizes, or truncates a value before formatting text, the typed event MUST carry the **exact value obtained after that rounding and parsing** — **never** pass unrounded internal server truth.
  - Preserve missing/optional fields, signed values, identity uncertainty (unidentified/partially identified players), field ordering, range limits, visibility cones, sensor noise, `point_dir`, legal player/coach/referee `hear` audio, and online coach `see_global` / `clang` / `change_player_type` payloads.
- Apply corresponding exact wire-conversion and validation rules on the typed player and online coach command paths (including `say`, `pointto`, `ear`, `attentionto`, and coach `eye`/`say`/`change_player_type`/`team_graphic`) before server execution.

### 3.2 Perception, WorldModel & Game Logger Integration
- Keep the original `librcsc` perception and `WorldModel` update path driven by typed events.
- Keep the original uncompressed **ULG6** game logger attached to the active server instance (switchable off during pure training benchmarks, enabled for parity verification).
- Record Trace v1 `.obs` and `.cmd` from the **actual typed values crossing the T API boundary** (never synthesize T traces from D). Keep the trace encoder completely separate from the actor hot path.

### 3.3 Compile-Time Narrow Actor Boundary
Enforce the E1 isolation table ([`SPEC.md`](../SPEC.md) §4) at the C++ API/header boundary inside `namespace lisan_al_gaib`:
- Player, online coach, and RL actor adapters compile against narrow role-specific sensor/command headers containing **no** server pointers, authoritative truth buffers, simulation RNG handles, or diagnostic hooks.
- Only reviewed native code and restricted inference run inside the shared address space (untrusted code remains external).
- Continue rejecting non-competition / cross-role commands (`fullstate`, offline trainer commands, players sending coach commands or receiving `see_global`, unauthorized commands) fail-closed at submission.

### 3.4 Edge-Case & Semantic Equivalence Test Suite
Compare actual typed events directly against independent decoding of **D** traffic, plus targeted unit/integration tests for:
- Rounding/quantization boundaries
- Unseen ball and unseen/ambiguous players
- View width/quality changes (`change_view`)
- Simultaneous kicks, collisions, tackles, and fouls
- Restarts, offsides, free kicks, corners, kick-ins, and half transitions
- Delayed messages and stopped cycles
- Side assignments (`L` vs `R`) and command rejection paths
- Legal player `say`/`pointto`/`hear` capacity & distance cutoffs, and online coach `see_global` / freeform / `change_player_type` substitutions
- Per-cycle `WorldModel` outputs, features, and local action masks where instrumentable (label any inaccessible stock internals as unverified)

---

## 4. Deliverables

- `battlefield` typed C++ library (`namespace lisan_al_gaib`) with narrow player/actor interface
- Typed Trace v1 recorder (test-only, decoupled from training hot path)
- Edge-case wire-fidelity test suite in `battlefield/tests/`
- Passing `parity.py` reports for `T1 == T2 == Q1 == D1`

---

## 5. Exit Test

1. `T1 == T2`, `T1 == Q1`, and `T1 == D1` byte-for-byte across all 49 mandatory files.
2. Independent decode of **D** traffic matches **T** typed events across all edge cases.
3. Static/runtime audit confirms the **T** training path executes **zero** networking calls, **zero** text protocol formatting/parsing, and **zero** interprocess barriers.
4. Player/actor adapter compiles cleanly against the narrow header without access to server internals.

---

## 6. Stop Conditions

- Any lost optional field, ordering mismatch, or rounding/quantization difference vs wire-decoded **D**
- Any single differing byte in `match.rcg`, `.obs`, or `.cmd`
- Any networking, text protocol formatting/parsing, or server-truth leak remaining in the training path

---

## 7. Out of Scope

- Python extension bindings, batched preallocated buffers, and multi-worker parallelization (Phase 5)
- RL policy training loops (downstream Python training project)
