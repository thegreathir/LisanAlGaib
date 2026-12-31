<p align="center">
  <img src="docs/assets/logo.png" alt="LisanAlGaib logo" width="220" />
</p>

# LisanAlGaib

**LisanAlGaib** is a deterministic, embedded RoboCup 2D Soccer Simulation engine built as a C++20 library (`battlefield/`, `namespace lisan_al_gaib`) for a Python reinforcement learning (RL) training project.

## Goal

Build a frozen, deterministic distributed 11v11 (+ 2 online coaches) reference (**Profile E1**), then migrate the simulation, players, and online coaches into a single C++ process proven **byte-for-byte equivalent** to that reference across the game log (`match.rcg`) and every agent's observation and command streams (`L01`–`L11`, `R01`–`R11`, `LC`, `RC`):

`U (clean upstream) → D (distributed reference) → Q (in-memory text) → T (typed embedded) → Python`

> **Status:** **Phase 0 & Phase 1 complete** — clean **U** baseline, immutable manifests, 24-agent UDP capture harness, Trace v1 schema, 49-artifact `parity.py` comparator, and the **frozen deterministic distributed reference (D)** (`10/10` diverse seeds byte-for-byte identical across all 49 artifacts, `8/8` adversarial stress runs, `6/6` fail-closed negative tests, zero client patches; see [`docs/reports/phase1-d-determinism.md`](docs/reports/phase1-d-determinism.md)). On branch `feat/battlefield-cpp-engine`, a single-threaded embedded C++20 engine (`battlefield/`: typed `sim` + state-isolated HELIOS agent fork + `MatchRunner`) passes a 23-test Catch2 suite byte-for-byte against all 10 frozen D snapshots; see [`docs/BATTLEFIELD_CPP_DESIGN.md`](docs/BATTLEFIELD_CPP_DESIGN.md). It skips the planned Q stage (Phase 3) and Python bindings (Phase 5) are not started; the Phase 2–4 gates still need formal review.

## Repository Structure

- [`battlefield/`](battlefield/) — C++20 library, CMake/vcpkg configuration, FP-pinned triplets, and pinned upstream overlay ports (including reviewed `D-reference` patches `0002`–`0004` on `rcssserver`).
- [`docker/u-baseline/`](docker/u-baseline/) & [`docker/d-reference/`](docker/d-reference/) — Clean upstream (**U**) and frozen deterministic reference (**D**) multi-stage Docker images and isolated 24-agent entrypoints.
- [`harness/`](harness/), [`parity.py`](parity.py), [`run-u-docker`](run-u-docker), & [`run-docker`](run-docker) — Immutable manifest verifier, UDP boundary proxy, Trace v1 encoder/decoder, Protocol v18 decoder, ULG6 validator, commit-diagnostic verifier, and strict 49-artifact comparator.
- [`scenarios/`](scenarios/) — Manifest JSON schema, pinned **U** and **D** E1 scenario manifests, and server/player/coach overlays.
- [`snapshots/`](snapshots/) — Frozen, byte-verified 10-seed Phase 1 **D** snapshots (49 mandatory artifacts + canonical `commit_diag.jsonl` per seed) used for unit-testing `battlefield` across Phases 2–5 without Docker.
- [`scripts/`](scripts/) — Reproducibility, verification & snapshot-freezing drivers (`reproduce_empty_poll.sh`, `verify_d_determinism.py`, `freeze_snapshots.py`).
- [`tests/harness/`](tests/harness/) — Unit and comparator tamper tests.
- [`docs/`](docs/) — Authoritative E1 specification, Trace v1 schema, phase plans, archived verification reports, and change-tracking ledgers.
- [`AGENTS.md`](AGENTS.md) — Engineering invariants and workflow guide for contributors and AI agents.

## Pinned Upstreams

All upstream dependencies are pinned to exact commits via vcpkg overlay ports in [`battlefield/ports/`](battlefield/ports/):

| Component | Upstream Repository | Pinned Commit / Ref |
| :--- | :--- | :--- |
| `rcssserver` | [`rcsoccersim/rcssserver`](https://github.com/rcsoccersim/rcssserver/tree/ce870013f2c6b31b9e93774abb2822c2f346c287) | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`19.0.0`) |
| `librcsc` | [`helios-base/librcsc`](https://github.com/helios-base/librcsc/tree/a29e97a4c6cc18f231deed0d3465eab9421113e8) | `a29e97a4c6cc18f231deed0d3465eab9421113e8` |
| `helios-base` | [`helios-base/helios-base`](https://github.com/helios-base/helios-base/tree/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37) | `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37` |

## Tracking Changes to Upstreams

Upstream sources are never forked or silently modified; all changes are tracked through three mechanisms:

1. **Numbered vcpkg Overlay Patches** — Every modification to `rcssserver`, `librcsc`, or `helios-base` lives as a numbered `.patch` file under `battlefield/ports/<port>/patches/`, registered in `portfile.cmake` with a bumped `"port-version"` in `vcpkg.json` (see [`battlefield/ports/README.md`](battlefield/ports/README.md)).
2. **Patch Ledger ([`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md))** — Records every patch, its category (`build-only`, `D-reference`, `isolation`, or `client-profile`), review status, and stock-label impact so modified builds are never mislabeled as stock.
3. **Mutable State Inventory ([`docs/STATE_INVENTORY.md`](docs/STATE_INVENTORY.md))** — Tracks static, global, thread-local, and singleton state discovered and migrated across the three upstreams.

## Documentation

- [`docs/SPEC.md`](docs/SPEC.md) — Authoritative E1 Decision Record & Specification
- [`docs/phases/README.md`](docs/phases/README.md) — Phase roadmap (Phase 0 through Phase 5) and stop conditions
- [`docs/TRACE_AND_HARNESS.md`](docs/TRACE_AND_HARNESS.md) — 49-artifact parity contract, `parity.py` interface, Trace v1, and release matrix
- [`docs/TRACE_V1_SCHEMA.md`](docs/TRACE_V1_SCHEMA.md) — Normative Trace v1 binary format for players and online coaches
- [`docs/BATTLEFIELD_CPP_DESIGN.md`](docs/BATTLEFIELD_CPP_DESIGN.md) — Embedded C++20 engine architecture, vendored-fork provenance, and 5-layer Catch2 snapshot suite
- [`docs/reports/phase1-d-determinism.md`](docs/reports/phase1-d-determinism.md) — Phase 1 deterministic **D** experiment report (10-seed matrix, stress invariance, and negative tests)
