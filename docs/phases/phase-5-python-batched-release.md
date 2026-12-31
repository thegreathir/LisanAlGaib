# Phase 5 — Batched Python Interface, Frozen RL & E1 Release Certification

**Maps to:** Milestone 5 & §6 Release Matrix ([`SPEC.md`](../SPEC.md) §4, §5, §6)
**Runtime:** `battlefield` C++ library exposed to Python (serial & multi-worker batched **T**)
**Status:** Not Started

---

## 1. Objective

Expose `battlefield` (`namespace lisan_al_gaib`) to the Python RL training project via a zero-copy / preallocated batched `reset` / `step` API, prove serial and multi-worker parity with frozen **D** for both `HELIOS vs HELIOS` and `frozen RL vs HELIOS`, pass the complete E1 certification matrix, and publish verified performance benchmarks.

---

## 2. Prerequisites

- Phase 4 exit test passed (`T1 == T2 == Q1 == D1` across all 49 mandatory files, zero networking/text parsing in training path).

---

## 3. Scope & Tasks

### 3.1 Batched Python API over `battlefield`
- Expose `reset(seeds, scenario_ids)` and `step(actions)` over preallocated buffers.
- Bind each action row strictly to a fixed `(match_slot, agent_id)` identity (supporting both player slots `L01..L11`/`R01..R11` and legal online coach slots `LC`/`RC`).
- Return per-agent outputs cleanly partitioned into:
  - **Actor-visible legal outputs:** legal per-agent observations (including legal received `hear` / coach messages), local action masks (derived solely from local knowledge), slot validity flags, and termination flags.
  - **Separate training/audit outputs:** rewards and privileged diagnostics (never accessible to live actors).
- Specify and test buffer ownership/lifetime, explicit slot reset semantics, and invalid-action handling.
- **Never silently auto-reset** a finished match before its terminal transition and ULG6 game log are captured.

### 3.2 Frozen RL Actor Compliance
Verify every constraint from [`SPEC.md`](../SPEC.md) §4 for the frozen RL policy:
- Fixed player identities; never select a controlled player by true ball distance.
- Local masks derived exclusively from that player's legal observation history.
- Exclude rewards, hidden identities, other players' features, future events, shared mutable inference buffers, and cross-row attention.
- Disable batch-dependent normalization (e.g., running-stat BatchNorm) and weight updates during matches.
- Pin deterministic inference backend, threading, and FP settings in the manifest; disable stochastic policy sampling during parity acceptance.

### 3.3 Serial Parity First, Then Multi-Worker Scaling
1. **Serial parity:** Compare a single serial Python-driven environment against frozen **D** using identical frozen preprocessing and inference.
2. **Multi-worker scaling:** Parallelize independent matches across worker threads/pools.
3. **Invariance tests:** Re-verify exact parity while varying:
   - Neighbouring batch rows and neighbouring concurrent matches
   - Batch size and worker count
   - Worker scheduling order and match migration
   - SIMD / inference backend configurations
4. Re-run parity after **every** numerical or scheduling change.

### 3.4 Complete E1 Release Certification Matrix
Execute every required suite from [`TRACE_AND_HARNESS.md`](../TRACE_AND_HARNESS.md) §5:
- **48 live runs per execution mode:** Seeds `1`, `42`, `2026` × both side assignments (`L`/`R`) × two matchups (`HELIOS vs HELIOS`, then `frozen RL vs HELIOS`), with both online coaches (`LC`, `RC`) active, 4 live runs (`D1`, `D2`, `T1`, `T2`) per case, distinct team identities even for identical teams.
- **Execution invariance:** Serial vs multi-worker, fresh vs reused slots, moved matches, delayed clients, extra polls (report actual worker configuration).
- **Information isolation:** Hold legal protocol input history (including legal `hear` / coach messages) fixed; perturb hidden server truth, unrelated agent private memory, other batch rows, or neighbouring matches — target agent's observations, features, masks, and decisions MUST remain bit-identical.
- **Negative / fail-closed tests:** Out-of-band file/socket/shared-memory access, `fullstate`, offline trainer, cross-role/unauthorized command (e.g., player sending coach command or receiving `see_global`), missing agent, watchdog timeout, dropped trace — all explicitly rejected.
- **Comparator tamper tests:** 1-byte `match.rcg` flip, 1 player or coach observation mutation, truncated stream, deleted `.cmd`, mutated manifest field — all explicitly caught with exact artifact reporting.

### 3.5 Benchmarks (Only After Correctness)
Measure and report against frozen **D** on the same hardware (separating capture-enabled vs pure training measurements):
- Match cycles per second
- CPU time per cycle
- Peak resident memory
- Policy inference throughput
- Match reset cost

---

## 4. Deliverables

- Python bindings package wrapping `battlefield` (`reset(seeds, scenario_ids)` / `step(actions)`)
- Complete archived E1 release certification report (all 48+ runs, isolation, negative, and tamper suites)
- Reproducible benchmark report (capture-on vs training-only vs frozen **D**)
- Scoped release statement clearly stating the verified builds, manifests, scenarios, and seeds (never claiming arbitrary stock real-time equivalence or unverified competition certification)

---

## 5. Exit Test (E1 Release Gate)

1. 100% pass rate across the entire E1 Release Certification Matrix (all 49 mandatory files byte-identical on every parity case, all isolation/negative/tamper tests green).
2. Zero batch-row interference or worker-count dependence.
3. Benchmark report complete with separate capture-enabled and training-only numbers.

---

## 6. Stop Conditions

- Any batch interference between rows or concurrent matches
- Any worker-count, scheduling-order, or SIMD-dependent output divergence
- Any failed isolation, negative/fail-closed, or comparator tamper test
- Silent auto-reset dropping a terminal transition or unclosed game log

---

## 7. Out of Scope

- Competition certification for a specific future RoboCup year/launcher/rulebook (kept separate and open until real deployment digests and rules are verified)
- Training algorithm hyperparameter tuning (owned by the downstream Python RL training project)
