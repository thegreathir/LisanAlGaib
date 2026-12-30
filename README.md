# LisanAlGaib

**LisanAlGaib** is a deterministic, embedded RoboCup 2D Soccer Simulation engine built as a C++20 library (`battlefield/`, `namespace lisan_al_gaib`) for a Python reinforcement learning (RL) training project.

## Goal

Build a frozen, deterministic distributed 11v11 reference (**Profile E1**), then migrate the simulation and players into a single C++ process proven **byte-for-byte equivalent** to that reference across the game log (`match.rcg`) and every player's observation and command streams (`L01`–`L11`, `R01`–`R11`):

`U (clean upstream) → D (distributed reference) → Q (in-memory text) → T (typed embedded) → Python`

> **Status:** Bookkeeping and phase planning only. Only the pinned vcpkg overlay ports and link smoke test exist so far.

## Repository Structure

- [`battlefield/`](battlefield/) — C++20 library, CMake/vcpkg configuration, and pinned upstream overlay ports.
- [`docs/`](docs/) — Authoritative E1 specification, phase plans, and change-tracking ledgers.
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
- [`docs/TRACE_AND_HARNESS.md`](docs/TRACE_AND_HARNESS.md) — 45-artifact parity contract, `parity.py` interface, Trace v1, and release matrix
