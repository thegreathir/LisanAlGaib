# AGENTS.md — LisanAlGaib

Instructions and engineering invariants for AI agents and contributors working in **LisanAlGaib**.

## 1. Project Overview & Current Status

**LisanAlGaib** builds a deterministic, high-throughput, embedded RoboCup 2D Soccer Simulation engine in C++ (`battlefield/`, C++ namespace `lisan_al_gaib`) proven byte-for-byte equivalent to a frozen distributed 11v11 reference (**Profile E1**), and exposes it to a Python reinforcement learning (RL) training project.

- **Current status:** **Phase 0 & Phase 1 complete** — clean **U** Docker baseline, immutable manifests, 24-agent UDP capture harness, Trace v1 schema, 49-artifact `parity.py` comparator & tamper tests, empty-poll repro, live **U** diagnostics, **and frozen deterministic distributed reference (D)** (`rcssserver` `D-reference` patches `0002`–`0004`, unmodified HELIOS Base clients, `./run-docker`, `scenarios/e1_d_reference.json`, `10/10` seeds + `8/8` stress + `6/6` negative tests passing; see [`docs/reports/phase1-d-determinism.md`](docs/reports/phase1-d-determinism.md)). **Branch `feat/battlefield-cpp-engine` adds an embedded single-threaded C++20 engine (`battlefield/src/{protocol,sim,ulg6,runner,agent}`, state-isolated vendored HELIOS/librcsc fork, ledgers `V-01`/`V-02`) verified byte-for-byte against the 10 frozen D snapshots by `battlefield/tests` (Catch2, 23 tests); it goes directly D → T and skips Q. Python bindings (Phase 5) are not yet implemented.**
- **Existing code:** Pinned vcpkg overlay ports (`rcssserver` `19.0.0#1` with `D-reference` patches `0002`–`0004`, `librcsc`, `helios-base`), link smoke test [`battlefield/tests/verify_ports_link.cpp`](battlefield/tests/verify_ports_link.cpp), Docker **U** and **D** images (`docker/u-baseline/`, `docker/d-reference/`), immutable scenario manifests (`scenarios/`), capture/Trace v1/parity harness (`harness/`, `parity.py`, `run-u-docker`, `run-docker`, `scripts/verify_d_determinism.py`), and harness unit tests (`tests/harness/`).
- **Authoritative specification:** Read [`docs/SPEC.md`](docs/SPEC.md) before designing or changing any runtime, protocol, or test behaviour.

---

## 2. Repository Layout

```text
LisanAlGaib/
├── AGENTS.md                        # This file
├── README.md                        # Project overview & roadmap
├── parity.py                        # Strict 49-artifact parity runner & comparator CLI
├── run-u-docker                     # Host wrapper for Clean U Docker runs
├── run-docker                       # Host wrapper for Frozen Deterministic D Docker runs
├── .devcontainer/                   # Headless Ubuntu 24.04 + vcpkg + Docker-in-Docker devcontainer
├── battlefield/                     # C++20 library (namespace lisan_al_gaib) & vcpkg overlay ports
│   ├── CMakeLists.txt               # CMake project: battlefield
│   ├── CMakePresets.json            # Ninja + vcpkg static ("default", "e1", "e1-arm64") & dynamic presets
│   ├── triplets/                    # FP-pinned E1 vcpkg triplets (x64-linux-e1, arm64-linux-e1)
│   ├── vcpkg.json                   # Dependencies: rcssserver, librcsc, helios-base
│   ├── vcpkg-configuration.json     # Overlay port registry pointing to ./ports
│   ├── ports/                       # Pinned upstream overlay ports & numbered patches
│   ├── include/ & src/              # Embedded engine: protocol, sim, ulg6, runner, agent (vendored isolated HELIOS/librcsc fork)
│   └── tests/                       # Catch2 snapshot suite (layers 0–4) + legacy verify_ports_link.cpp
├── docker/
│   ├── u-baseline/                  # Clean upstream (U) multi-stage Docker image & isolated entrypoint
│   └── d-reference/                 # Frozen deterministic (D) Docker image & isolated entrypoint
├── harness/                         # Manifest loader, UDP boundary proxy, Trace v1, Protocol v18 decoder, comparator
├── scenarios/                       # Manifest JSON schema, pinned U/D E1 manifests, server/player/coach overlays
├── snapshots/                       # Frozen 10-seed Phase 1 D snapshots (49 artifacts + commit_diag per seed) for unit tests
├── scripts/                         # Reproducibility, verification & snapshot-freezing scripts (empty-poll, D matrix, freeze)
├── tests/harness/                   # Trace v1, Protocol v18 decoder & comparator tamper unit tests
└── docs/
    ├── SPEC.md                      # Complete E1 Decision Record & Specification
    ├── TRACE_V1_SCHEMA.md           # Normative Trace v1 binary schema (players & online coaches)
    ├── PATCH_LEDGER.md              # Living ledger of all battlefield/ports/*/patches/
    ├── STATE_INVENTORY.md           # Living mutable-state inventory across all 3 upstream repos
    ├── TRACE_AND_HARNESS.md         # 49-artifact contract, parity.py CLI, Trace v1, release matrix
    ├── reports/                     # Archived phase diagnostic & verification reports
    └── phases/                      # Actionable phase specs (Phase 0 through Phase 5)
```

*(The Python training package will be introduced in Phase 5; do not scaffold unrequested implementation code ahead of its phase. See `docs/BATTLEFIELD_CPP_DESIGN.md` for the embedded C++ engine.)*

---

## 3. Build, Test & Overlay Port Workflow

All C++ build commands run from `battlefield/`:

```bash
cd /workspaces/LisanAlGaib/battlefield
cmake --preset default
cmake --build --preset default
./build/verify_ports_link
```

- **Presets:** `default` (`x64-linux` static, `battlefield/build/`), `dynamic` (`x64-linux-dynamic`, `battlefield/build-dynamic/`), `e1` (`x64-linux-e1`, FP-pinned), and `e1-arm64` (`arm64-linux-e1`, FP-pinned).
- **Binary cache:** vcpkg caches compiled archives in `/home/vscode/.cache/vcpkg/archives`.
- **Overlay port patches:** All modifications to `rcssserver`, `librcsc`, or `helios-base` MUST be tracked as numbered patch files under `battlefield/ports/<port>/patches/`. Follow [`battlefield/ports/README.md`](battlefield/ports/README.md):
  1. Add the patch to `PATCHES` in `battlefield/ports/<port>/portfile.cmake`.
  2. Bump `"port-version"` in `battlefield/ports/<port>/vcpkg.json` so vcpkg invalidates its binary cache.
  3. Record the patch, category, and stock-label impact in [`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md).

### Pinned Upstream Revisions

| Component | Repository | Pinned Commit / Ref |
| :--- | :--- | :--- |
| `rcssserver` | `rcsoccersim/rcssserver` | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`rcssserver-19.0.0`) |
| `librcsc` | `helios-base/librcsc` | `a29e97a4c6cc18f231deed0d3465eab9421113e8` |
| `helios-base` | `helios-base/helios-base` | `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37` |

---

## 4. C++ Conventions (`battlefield` / `namespace lisan_al_gaib`)

- **Library name:** `battlefield` (CMake project and eventual C++ library target exported to Python).
- **Namespace:** All project C++ code lives inside `namespace lisan_al_gaib` (with focused nested namespaces as needed, e.g. `lisan_al_gaib::trace`, `lisan_al_gaib::detail`).
- **Standard:** C++20 (`CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_EXTENSIONS OFF`).
- **Numeric determinism:** Never enable `-ffast-math` or unsafe FP optimizations. Pin FP contraction (`-ffp-contract=off` when required by the manifest), rounding mode, locale (`C`), and timezone (`UTC`).
- **Ownership & isolation:** Every match, team, referee, logger, RNG engine, player context, and online coach context must be instance-owned. Never use `thread_local` to fake agent isolation on a shared worker thread. Only share lookup tables after proving immutability.
- **Narrow actor boundary:** Player, online coach, and RL actor adapters must compile against narrow role-specific sensor/command interfaces with **no** server pointers, truth buffers, simulation RNG handles, or diagnostic hooks.

---

## 5. Non-Negotiable E1 Invariants

Every agent working in this repository MUST enforce these rules without exception:

1. **Runtime progression (`U → D → Q → T → Python`):** Do not skip stages. Freeze distributed reference **D** (verified `D1 = D2` under load) before migrating state or replacing transport. Complete in-memory text **Q** (`Q1 = Q2 = D1`) before introducing typed events **T** (`T1 = T2 = Q1 = D1`).
2. **Exact byte-for-byte parity across all 49 mandatory files:** Every acceptance run produces `match.rcg` (uncompressed ULG6) + 22 player `.obs` + 22 player `.cmd` (`L01`–`L11`, `R01`–`R11`) + 2 online coach `.obs` + 2 online coach `.cmd` (`LC`, `RC`). **Never** strip metadata, sort captured events, regenerate logs, replay recorded decisions, or apply numerical tolerances. One differing byte, missing event, illegal command, or incomplete match is a hard failure.
3. **Never mislabel modified binaries as stock:** Any build carrying behavioural patches (e.g., D seed/polling/handshake patches) must carry a distinct profile label and entry in [`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md). Never describe a modified server or client as stock, and never silently replace the independent opponent.
4. **Official competition communication only; zero out-of-band channels:** Every official, documented RoboCup 2D competition protocol channel routed through `rcssserver` is **allowed**—including player `say`, `pointto`, `ear`, `attentionto`, teammate/opponent/coach/referee `hear`, and both teams' **online coaches** (`LC`/`RC` on port 6002: `eye`/`see_global`, `say`/CLang/freeform, `change_player_type`, `team_graphic`, `team_names`, `look`, `check_ball`). Strictly **forbid** all out-of-band workarounds (reading/writing shared files, direct agent-to-agent sockets/IPC, shared memory, wall-clock signaling, reading server/other-agent memory) as well as non-competition server privileges (`fullstate_l`/`fullstate_r`, offline trainer on port 6001, `coach_w_referee`, monitors, debug servers) and cross-role protocol violations (e.g., players receiving `fullstate`/`see_global` or issuing coach/trainer commands). Reject illegal protocol traffic fail-closed at submission/decode.
5. **Preserve wire-conversion fidelity in T:** When moving from **Q** to **T**, pass the exact values produced after upstream wire rounding/truncation and parsing—never pass unrounded internal server coordinates. Preserve fixed upstream player-local seeds (e.g., `LocalizationDefault` private MT19937 seeded to `49827140`).
6. **Never weaken tests to clear a failure:** Do not regenerate expected outputs to mask a divergence. Archive first divergences, locate the earliest causal mismatch, add a regression test, and fix the root cause.
7. **Keep ledgers current:**
   - Any port patch change → update [`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md).
   - Any newly discovered or migrated static/global/singleton state → update [`docs/STATE_INVENTORY.md`](docs/STATE_INVENTORY.md).

---

## 6. Documentation Map

| Document | Purpose |
| :--- | :--- |
| [`docs/SPEC.md`](docs/SPEC.md) | Authoritative E1 Decision Record & complete technical specification |
| [`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md) | Ledger of all overlay patches under `battlefield/ports/*/patches/` |
| [`docs/STATE_INVENTORY.md`](docs/STATE_INVENTORY.md) | Mutable-state inventory & migration checklist across all 3 upstreams |
| [`docs/TRACE_AND_HARNESS.md`](docs/TRACE_AND_HARNESS.md) | 49-artifact contract, `parity.py` CLI, Trace v1, triage & release matrix |
| [`docs/TRACE_V1_SCHEMA.md`](docs/TRACE_V1_SCHEMA.md) | Normative Trace v1 binary schema for players and online coaches |
| [`docs/phases/README.md`](docs/phases/README.md) | Phase index, execution order, runtime table, and stop conditions |
| [`docs/phases/phase-0-baseline-and-tooling.md`](docs/phases/phase-0-baseline-and-tooling.md) | Phase 0: Clean U build, scenario manifest, capture harness & `parity.py` |
| [`docs/phases/phase-1-distributed-reference.md`](docs/phases/phase-1-distributed-reference.md) | Phase 1: Deterministic, competition-legal, poll-independent distributed reference **D** |
| [`docs/phases/phase-2-state-isolation.md`](docs/phases/phase-2-state-isolation.md) | Phase 2: Instance-owned state isolation in `battlefield` (retaining UDP) |
| [`docs/phases/phase-3-in-memory-text.md`](docs/phases/phase-3-in-memory-text.md) | Phase 3: Single-process in-memory text queues (**Q**) |
| [`docs/phases/phase-4-typed-embedded.md`](docs/phases/phase-4-typed-embedded.md) | Phase 4: Typed embedded core (**T**) & narrow actor interface |
| [`docs/phases/phase-5-python-batched-release.md`](docs/phases/phase-5-python-batched-release.md) | Phase 5: Batched Python API, frozen RL integration & E1 certification |
