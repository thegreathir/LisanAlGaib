# Phase 1 — Distributed Reference (**D**)

**Maps to:** Milestone 1 & §4 ([`SPEC.md`](../SPEC.md) §3, §4)
**Runtime:** **D** (minimally patched server, real UDP, independent player & online coach processes)
**Status:** Completed (see [`docs/reports/phase1-d-determinism.md`](../reports/phase1-d-determinism.md) and [`scenarios/e1_d_reference.json`](../../scenarios/e1_d_reference.json))

---

## 1. Objective

Produce the first major deliverable of E1: **two independent live 11v11 (+ 2 online coaches) Docker matches (`D1` and `D2`) that agree byte-for-byte across all 49 mandatory files**, even under CPU contention, deliberately delayed clients, varied packet arrival order, and injected extra empty socket polls. Freeze **D** as the independent ground-truth reference before starting the embedded port.

---

## 2. Prerequisites

- Phase 0 exit test passed (working Docker baseline, immutable manifest, capture harness, Trace v1 decoder, and `parity.py` comparator).

---

## 3. Scope & Tasks

All server modifications MUST be kept minimal, stored as numbered patches in `battlefield/ports/rcssserver/patches/`, logged in [`PATCH_LEDGER.md`](../PATCH_LEDGER.md) under `D-reference`, and independently reviewed so a shared bug cannot become the specification. Preserve original physics, referee logic, perception, and ULG6 logging.

### 3.1 Seed Contract
- Add a reference-only simulator seed input accepting one nonnegative integer in `[0, 2147483647]` (because `random_seed` registration is commented out in `serverparam.cpp`).
- Reject invalid values and **disable implicit wall-clock fallback** in `stadium.cpp`.
- Set the simulator seed **before** stadium initialization.
- Leave the heterogeneous player seed at its negative fallback so `heteroplayer.cpp` inherits the simulator seed; verify and log both effective seeds at runtime.
- Preserve fixed upstream player-local seeds (e.g., `LocalizationDefault` MT19937 seed `49827140`).
- Disable stochastic policy sampling for acceptance.

### 3.2 Scripted Roster Admission & Start Boundary
- Admit all 24 competition agents in a deterministic scripted order: 22 players (`L01`–`L11`, `R01`–`R11`) with distinct team names and explicit goalkeepers on port 6000, plus both online coaches (`LC`, `RC`) on port 6002.
- Confirm each assigned side and uniform number (and `(init ok)` for online coaches) before admitting the next agent (never rely on timing `sleep`s).
- Drain initialization and setup messages in declared phases and freeze logical time advancement until the complete 24-agent roster is ready.
- Verify startup succeeds cleanly without client timeouts. If an explicit readiness handshake requires modifying the client, label that client profile separately and update [`PATCH_LEDGER.md`](../PATCH_LEDGER.md) (disqualifying a stock-player/stock-coach claim).

### 3.3 Competition-Legal Communication & Out-of-Band Isolation
- Enable official RoboCup 2D competition communication on **both teams** (`use_communication : on` for players; online coaches `LC` and `RC` active on port 6002 with `use_eye : on`, `hear_say : on`, `use_hetero : on`, `use_advice : on`, `use_freeform : on`).
- Disable non-competition privileged channels: `fullstate_l = false`, `fullstate_r = false`, `coach = false` (offline trainer port 6001 disabled), `coach_w_referee = false`, `max_monitors = 0`, `send_comms = false`, `--use_fullstate false --debug_fullstate false`, no debug server.
- Enforce OS-level process isolation (distinct unprivileged UIDs + private `0700` workdirs per agent, root-only diagnostics) so live agents physically cannot communicate via files, direct sockets, shared memory, or IPC.
- Fail closed at submission/decoding on any illegal or cross-role traffic (player receiving `fullstate`/`see_global`, player sending coach/trainer commands, coach sending offline trainer commands, server `(error ...)`, or any out-of-band channel) — even if the upstream server would have ignored it.
- Verify legal player speech (`say`), pointing (`pointto`), audio (`hear`), and online coach substitutions/advice (`change_player_type`, `say`) are delivered deterministically across both teams.

### 3.4 Poll-Isolated Input Rounds & Canonical Single-Shuffle Commit
- Preserve the pinned synchronous timer's exact event ordering and offsets ([`synctimer.cpp` L54–132](https://github.com/rcsoccersim/rcssserver/blob/ce870013f2c6b31b9e93774abb2822c2f346c287/src/synctimer.cpp#L54-L132)), including stopped cycles and `sendCoachMessages()`. Do **not** collapse events into one unconditional sensor update.
- Open an input round keyed by `(match, cycle, stopped_cycle_count, event_phase, round_ordinal)`.
- Deliver scheduled observations before agent decisions (including `see_global` / audio for online coaches).
- Collect incoming UDP datagrams into private per-client queues (across all 22 players and 2 online coaches) **without** invoking gameplay handlers, advancing logical time, shuffling client vectors, or drawing from `DefaultRNG`.
- Use `done` as the completion marker for all expected agents (players and online coaches), while validating complete datagram framing, multi-command datagrams, and outgoing-vs-intake accounting (reject gaps, duplicates, late packets, or ambiguous ordering; abort on watchdog expiry). If live UDP ordering cannot be proven with stock packets, introduce a separately versioned transport envelope and relabel that client profile.
- Commit each completed round **exactly once**:
  1. Start from the canonical roster ordered by `(side, uniform)` for players and canonical `(LC, RC)` order for online coaches.
  2. Apply **one seeded shuffle** of the canonical player roster per decision round using the simulation RNG (`DefaultRNG`), preserving each client's internal command order.
  3. Log the commit permutation and RNG checkpoint in separate diagnostics.
  4. Keep setup/control phases separate from decision rounds; preserve delayed effects, command validation, noise draws, counters, coach substitutions/freeform queues, and acknowledgments at their exact phases.
- Wall-clock watchdogs may **abort** a stalled run, never choose a fallback action, skip a player, or advance physics.
- Cleanly close the original ULG6 logger before comparing outputs.

---

## 4. Deliverables

- Reviewed `D-reference` patch series in `battlefield/ports/rcssserver/patches/` + updated [`PATCH_LEDGER.md`](../PATCH_LEDGER.md)
- Frozen **D** Docker image (digest recorded in manifest) and runner (`./run-docker`)
- Archived stress-test parity reports (`D1 == D2`)

---

## 5. Exit Test (Freeze Gate)

1. `D1 == D2` byte-for-byte across all 49 mandatory files (`match.rcg`, 22 player `.obs`/`.cmd`, 2 online coach `.obs`/`.cmd`) for a full 11v11 + 2 online coaches match.
2. `D1 == D2` still holds under:
   - Heavy CPU contention
   - Deliberately delayed clients (within watchdog budget)
   - Injected extra empty socket polls
   - Deliberately varied client arrival order across players and online coaches
3. Diagnostic commit permutations and RNG checkpoints match across all runs.
4. Negative test: an intentionally missing or stalled client (player or online coach) fails the run explicitly (watchdog abort).
5. Negative test: forbidden `fullstate`, offline trainer, cross-role/unauthorized command, or out-of-band file/socket access fails the run explicitly.
6. **Freeze** the **D** Docker image digest and scenario manifest before starting Phase 2.

---

## 6. Stop Conditions

- Any dependence on socket receive/poll count
- Any registration race, startup timeout, or wall-clock-driven fallback
- Any incomplete round, dropped/duplicate/ambiguous packet, or illegal/out-of-band channel
- Unreviewed behavioural diff in physics, referee, or logging code

---

## 7. Out of Scope

- Consolidating server and players into one process (Phases 2–3)
- Replacing UDP or text protocol strings (Phases 3–4)
- RL actor integration or Python bindings (Phase 5)
