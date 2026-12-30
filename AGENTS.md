# AGENTS.md — LisanAlGaib

Instructions and engineering invariants for AI agents and contributors working in **LisanAlGaib**.

## 1. Project Overview & Current Status

**LisanAlGaib** builds a deterministic, high-throughput, embedded RoboCup 2D Soccer Simulation engine in C++ (`battlefield/`, C++ namespace `lisan_al_gaib`) proven byte-for-byte equivalent to a frozen distributed 11v11 reference (**Profile E1**), and exposes it to a Python reinforcement learning (RL) training project.

- **Current status:** Bookkeeping and phase planning only. **No simulator patches, embedded engine, comparison harness, or Python bindings are implemented yet.**
- **Existing code:** Only the pinned vcpkg overlay ports (`rcssserver`, `librcsc`, `helios-base`) and the link/construction smoke test [`battlefield/tests/verify_ports_link.cpp`](battlefield/tests/verify_ports_link.cpp) exist.
- **Authoritative specification:** Read [`docs/SPEC.md`](docs/SPEC.md) before designing or changing any runtime, protocol, or test behaviour.

---

## 2. Repository Layout

```text
LisanAlGaib/
├── AGENTS.md                        # This file
├── .devcontainer/                   # Headless Ubuntu 24.04 + vcpkg + Docker-in-Docker devcontainer
├── battlefield/                     # C++20 library (namespace lisan_al_gaib) & vcpkg overlay ports
│   ├── CMakeLists.txt               # CMake project: battlefield
│   ├── CMakePresets.json            # Ninja + vcpkg static ("default") & dynamic presets
│   ├── vcpkg.json                   # Dependencies: rcssserver, librcsc, helios-base
│   ├── vcpkg-configuration.json     # Overlay port registry pointing to ./ports
│   ├── ports/                       # Pinned upstream overlay ports & numbered patches
│   └── tests/                       # C++ tests (currently verify_ports_link.cpp)
└── docs/
    ├── SPEC.md                      # Complete E1 Decision Record & Specification
    ├── PATCH_LEDGER.md              # Living ledger of all battlefield/ports/*/patches/
    ├── STATE_INVENTORY.md           # Living mutable-state inventory across all 3 upstream repos
    ├── TRACE_AND_HARNESS.md         # 45-artifact contract, parity.py CLI, Trace v1, release matrix
    └── phases/                      # Actionable phase specs (Phase 0 through Phase 5)
```

*(Future Python training package, Docker reference runners, and parity harness scripts will be introduced in their respective phases; do not scaffold unrequested implementation code ahead of its phase.)*

---

## 3. Build, Test & Overlay Port Workflow

All C++ build commands run from `battlefield/`:

```bash
cd /workspaces/LisanAlGaib/battlefield
cmake --preset default
cmake --build --preset default
./build/verify_ports_link
```

- **Presets:** `default` (`x64-linux` static, `battlefield/build/`) and `dynamic` (`x64-linux-dynamic`, `battlefield/build-dynamic/`).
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
- **Ownership & isolation:** Every match, team, referee, logger, RNG engine, and player context must be instance-owned. Never use `thread_local` to fake player isolation on a shared worker thread. Only share lookup tables after proving immutability.
- **Narrow actor boundary:** Player and RL actor adapters must compile against a narrow sensor/command interface with **no** server pointers, truth buffers, simulation RNG handles, or diagnostic hooks.

---

## 5. Non-Negotiable E1 Invariants

Every agent working in this repository MUST enforce these rules without exception:

1. **Runtime progression (`U → D → Q → T → Python`):** Do not skip stages. Freeze distributed reference **D** (verified `D1 = D2` under load) before migrating state or replacing transport. Complete in-memory text **Q** (`Q1 = Q2 = D1`) before introducing typed events **T** (`T1 = T2 = Q1 = D1`).
2. **Exact byte-for-byte parity across all 45 mandatory files:** Every acceptance run produces `match.rcg` (uncompressed ULG6) + 22 `.obs` + 22 `.cmd` (`L01`–`L11`, `R01`–`R11`). **Never** strip metadata, sort captured events, regenerate logs, replay recorded decisions, or apply numerical tolerances. One differing byte, missing event, illegal command, or incomplete match is a hard failure.
3. **Never mislabel modified binaries as stock:** Any build carrying behavioural patches (e.g., D seed/polling/handshake patches) must carry a distinct profile label and entry in [`docs/PATCH_LEDGER.md`](docs/PATCH_LEDGER.md). Never describe a modified server or client as stock, and never silently replace the independent opponent.
4. **Silent, independent teams in E1:** Both teams run with `use_communication : off`, `--without-coach`, and no full-state, debug, trainer, or monitor inputs. Reject player speech (`say`), pointing (`pointto`), coach advice, unauthorized commands, and hidden channels fail-closed at submission.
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
| [`docs/TRACE_AND_HARNESS.md`](docs/TRACE_AND_HARNESS.md) | 45-artifact contract, `parity.py` CLI, Trace v1 schema, triage & release matrix |
| [`docs/phases/README.md`](docs/phases/README.md) | Phase index, execution order, runtime table, and stop conditions |
| [`docs/phases/phase-0-baseline-and-tooling.md`](docs/phases/phase-0-baseline-and-tooling.md) | Phase 0: Clean U build, scenario manifest, capture harness & `parity.py` |
| [`docs/phases/phase-1-distributed-reference.md`](docs/phases/phase-1-distributed-reference.md) | Phase 1: Deterministic, silent, poll-independent distributed reference **D** |
| [`docs/phases/phase-2-state-isolation.md`](docs/phases/phase-2-state-isolation.md) | Phase 2: Instance-owned state isolation in `battlefield` (retaining UDP) |
| [`docs/phases/phase-3-in-memory-text.md`](docs/phases/phase-3-in-memory-text.md) | Phase 3: Single-process in-memory text queues (**Q**) |
| [`docs/phases/phase-4-typed-embedded.md`](docs/phases/phase-4-typed-embedded.md) | Phase 4: Typed embedded core (**T**) & narrow actor interface |
| [`docs/phases/phase-5-python-batched-release.md`](docs/phases/phase-5-python-batched-release.md) | Phase 5: Batched Python API, frozen RL integration & E1 certification |
