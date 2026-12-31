# Phase 0 — Baseline Build, Scenario Manifest & Comparison Tooling

**Maps to:** Milestone 0 ([`SPEC.md`](../SPEC.md) §3, §6, Appendix)
**Runtime:** **U** (clean upstream diagnostic baseline) + Harness / Comparator
**Status:** Completed (see [`docs/reports/phase0-empty-poll.md`](../reports/phase0-empty-poll.md) and [`docs/reports/phase0-u-diagnostic.md`](../reports/phase0-u-diagnostic.md))

---

## 1. Objective

Establish a reproducible Docker baseline for the pinned upstream stack (**U**), define the versioned immutable scenario manifest, verify the empty-poll divergence mechanism on our exact toolchain, and build the capture harness, Trace v1 schema, and strict byte-for-byte comparator **before** modifying server runtime behaviour in Phase 1.

---

## 2. Prerequisites

- Pinned vcpkg overlay ports in `battlefield/ports/` (`rcssserver` `ce870013f2`, `librcsc` `a29e97a4c6`, `helios-base` `6fcfbf5b29`) build cleanly via `battlefield/CMakePresets.json`.
- `verify_ports_link` passes.
- Docker-in-Docker available in the devcontainer.

---

## 3. Scope & Tasks

### 3.1 Clean Upstream Runtime (**U**) in Docker
- Build clean **U** (`rcssserver`, `librcsc`, `helios-base`) inside a pinned Docker image.
- Record all OS, compiler, C++ standard library, and dependency versions.
- Verify `helios-base` (`sample_player` and `sample_coach`) loads the exact intended `librcsc` build (no system-library shadowing).
- Confirm all 24 clients (22 players on port 6000 + 2 online coaches on port 6002) negotiate the configured protocol (protocol 18) and receive valid server and heterogeneous player parameters.
- Archive a clean-tree check, source SHAs, binary SHA-256 hashes, and any build compatibility patches (recorded as `build-only` in [`PATCH_LEDGER.md`](../PATCH_LEDGER.md)). Any build with behavioural patches must carry a distinct name.

### 3.2 Immutable Versioned Scenario Manifest
Define and version a read-only scenario manifest capturing:
- Docker image digests, repository SHAs, and patch hashes
- Compiler, standard library, target architecture, and CPU feature flags
- Floating-point build flags (fast-math disabled, FP contraction pinned) and rounding mode
- Locale (`C`), timezone (`UTC`), inference backend, and thread settings
- Server, player, and online coach configuration overlays (including uncompressed **ULG6** logging, `use_communication : on`, mandatory online coaches `LC`/`RC` on port 6002, no fullstate/debug/offline-trainers/monitors)
- Formations, distinct team names, side mapping (`L`/`R`), expected 24-agent roster (`L01..L11`, `R01..R11`, `LC`, `RC`), schedule version, Trace v1 schema version, and supplied seed
- Runtime verification that effective settings (environment, FP flags/rounding, build metadata, overlay hashes, and effective `rcssserver` `server_param` values) match the manifest

### 3.3 Diagnostic Runs of **U**
- Execute two diagnostic **U** runs if available.
- Log actual effective simulator seed, heteroplayer seed, kickoff timing, registration order, and first differing event.
- Treat runs with different effective seeds as uncontrolled observations. **Do not spend effort trying to force stock U to repeat.**

### 3.4 Capture Harness, Trace v1 Schema & Strict Comparator (`parity.py`)
Implement the target tooling specified in [`TRACE_AND_HARNESS.md`](../TRACE_AND_HARNESS.md):
- Checked-in **Trace v1** binary schema (magic, version, agent side/uniform/role, direction, length prefix, 0-based stream index, signed cycle + pre-init sentinel, stopped count, phase, message ordinal, event kind, presence bitmap, ordered typed fields, network byte order, exact IEEE 754 bit patterns, fail-closed on unknown/illegal/cross-role fields, zero host timestamps).
- Boundary capture at all 24 agent receive and send endpoints (22 players on port 6000 + 2 online coaches on port 6002) validating both endpoints and preserving raw UDP datagram boundaries (diagnostics isolated under root-only permissions, per-agent isolated UIDs so live agents cannot share files or read diagnostics).
- Independent decoder translating captured traffic into `L01..L11.{obs,cmd}`, `R01..R11.{obs,cmd}`, `LC.{obs,cmd}`, and `RC.{obs,cmd}`.
- `parity.py` runner and strict byte-for-byte comparator enforcing all 49 mandatory artifacts, runner directory isolation, process/container teardown on failure, and earliest-causal-mismatch reporting.
- Comparator tamper unit tests (1-byte `match.rcg` flip, 1 player/coach observation edit, truncated stream, deleted `.cmd`, mutated manifest, mismatched `server_param`).

### 3.5 Empty-Poll Experiment Verification
- Reproduce the 90-invocation empty-poll experiment from [`SPEC.md`](../SPEC.md) Appendix against pinned `rcssserver` (`ce870013f2c6b31b9e93774abb2822c2f346c287`) on our container toolchain and archive the observed table.

---

## 4. Deliverables

- Docker build & launcher for clean **U**
- Versioned scenario manifest schema + E1 baseline manifest
- Checked-in Trace v1 schema + independent decoder + capture harness
- `parity.py` strict comparator with passing tamper-detection unit tests
- Archived diagnostic **U** run report & empty-poll reproduction log

---

## 5. Exit Test

1. At least one clean **U** 11v11 (+ 2 online coaches) launch reaches normal match completion with a verified 24-agent competition roster, cleanly closed uncompressed ULG6 `match.rcg` (`rcgvalidator` exit 0), legal competition communication decoded cleanly, and complete boundary captures (or document an unavailable upstream deployment cleanly).
2. `parity.py` passes all comparator tamper/mutation negative tests and rejects empty files or incomplete matches.

---

## 6. Stop Conditions

- Unknown effective seed or unverified library linkage (`librcsc` mismatch)
- Unsupported protocol handshake or missing player parameters
- Missing boundary captures or undetected illegal/cross-role/out-of-band traffic
- Any comparator tamper test that fails to trigger an explicit error

---

## 7. Out of Scope

- Patching `rcssserver` gameplay/polling/seeding (Phase 1)
- Refactoring C++ static state or embedding players in one process (Phases 2–4)
- Python RL bindings (Phase 5)
