# Phase 3 — Single-Process In-Memory Text Queues (**Q**)

**Maps to:** Milestone 3 ([`SPEC.md`](../SPEC.md) §1, §5)
**Runtime:** **Q** (one C++ process, isolated state, original protocol strings over memory queues)
**Status:** Not Started

---

## 1. Objective

Consolidate the server, all 22 isolated player contexts, and both isolated online coach contexts (`LC`, `RC`) into **one C++ process** inside `battlefield/` (`namespace lisan_al_gaib`), replacing UDP sockets with in-memory byte/string queues while **preserving all original protocol serializers and parsers in both directions**. This isolates process-consolidation and scheduling changes from numeric/wire-conversion changes before introducing typed events in Phase 4.

---

## 2. Prerequisites

- Phase 2 exit test passed (instance-owned UDP build matches frozen **D**, zero unclassified mutable gameplay state).

---

## 3. Scope & Tasks

### 3.1 Single-Process Transport Abstraction (`namespace lisan_al_gaib`)
- Implement in-memory per-client bidirectional message queues replacing UDP send/receive endpoints for all 24 agent contexts (22 players + 2 online coaches) inside one process.
- Preserve exact upstream message/datagram framing boundaries, message ordering, counters, logical timing (`synctimer.cpp` phases, `sendCoachMessages()`, & stopped cycles), and the exact E1 single-shuffle canonical commit schedule from **D**.
- Keep original server-side serializers and client-side parsers (and client command serializers + server command parsers) completely intact.
- Keep competition-legal protocol & cross-role fail-closed checks (rejecting `fullstate`, offline trainer commands, players sending coach commands, server errors, and out-of-band channels) active at command submission.

### 3.2 Test-Mode Payload Capture & Comparison
- In test mode, preserve raw serialized protocol payloads at both server→agent and agent→server queue boundaries (across all 22 players and 2 online coaches).
- Compare **Q** against frozen **D** at **both**:
  1. The raw protocol payload boundary (against archived **D** datagrams)
  2. The 49 mandatory artifacts (`match.rcg`, 22 player `.obs`/`.cmd`, 2 online coach `.obs`/`.cmd`)
- Explain and resolve any protocol payload discrepancy before moving to Phase 4. Never hide a gameplay change inside transport code.

### 3.3 Instance Reuse & Repeatability
- Execute fresh `Q1` and `Q2` runs and verify `Q1 == Q2 == D1`.
- Execute a second match in a **reused** `Q` match instance (including `A → B → A` seed reuse and identical team names) and verify byte-identical outputs to fresh `Q1` and `D1`.

---

## 4. Deliverables

- Single-process **Q** runner inside `battlefield/` (`namespace lisan_al_gaib`)
- Payload-level comparator check against archived **D** datagrams
- Passing `parity.py` reports for `Q1 == Q2 == D1` (fresh and reused instances)

---

## 5. Exit Test

1. `Q1 == Q2` and `Q1 == D1` byte-for-byte across all 49 mandatory files.
2. Zero unexplained discrepancies at the raw protocol payload boundary between **D** and **Q**.
3. Reused **Q** instances match fresh **Q** instances and frozen **D** byte-for-byte (including `match.rcg` first team record and final cycle).

---

## 6. Stop Conditions

- Any payload-level discrepancy between **D** and **Q**
- Any differing byte across the 49 mandatory files (`Q1 != Q2` or `Q1 != D1`)
- Any reset leak or divergence between fresh and reused single-process instances

---

## 7. Out of Scope

- Removing text protocol serialization/parsing or introducing typed sensor/command structs (Phase 4)
- Batched Python API, multi-worker scaling, or RL policy execution (Phase 5)
