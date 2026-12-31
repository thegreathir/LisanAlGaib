# LisanAlGaib — Phase Index (Profile E1)

Step-by-step execution roadmap implementing [`docs/SPEC.md`](../SPEC.md) inside `battlefield/` (`namespace lisan_al_gaib`) and its future Python RL training interface.

> **Current status:** **Phase 0 and Phase 1 complete** — clean **U** Docker baseline, immutable manifests, 24-agent UDP capture harness, Trace v1 schema, 49-artifact `parity.py` comparator, and **frozen deterministic distributed reference (D)** verified (`10/10` diverse seeds byte-for-byte identical across all 49 artifacts, `8/8` adversarial stress invariance passes, `6/6` fail-closed negative tests, unmodified HELIOS Base clients; see [`docs/reports/phase1-d-determinism.md`](../reports/phase1-d-determinism.md)). Ready to begin **Phase 2**.

---

## Runtime Progression

| Runtime | Definition | Primary Phase | Parity Target |
| :--- | :--- | :--- | :--- |
| **U · upstream** | Clean upstream `rcssserver` + separately launched HELIOS Base players & online coaches over normal UDP. | [Phase 0](phase-0-baseline-and-tooling.md) | Diagnostic observation only (failure to repeat does not block E1) |
| **D · distributed reference** | Minimally patched server, real UDP, independent player & online coach processes, synchronous logical schedule, competition-legal protocol only, ULG6 logging. | [Phase 1](phase-1-distributed-reference.md) | `D1 == D2` across all 49 files under load & poll perturbation; **freeze before Phase 2** |
| **D-isolated (UDP)** | `battlefield` instance-owned match/team/player/coach state with UDP frontend still active. | [Phase 2](phase-2-state-isolation.md) | Matches frozen `D1` across all 49 files; zero unclassified mutable state |
| **Q · in-memory text** | Single C++ process, isolated state (22 players + 2 online coaches), original protocol strings over memory queues. | [Phase 3](phase-3-in-memory-text.md) | `Q1 == Q2 == D1` at both payload and 49-file boundaries |
| **T · typed embedded** | Single C++ process (`battlefield`), typed sensors/commands with wire fidelity, original ULG6 logger. | [Phase 4](phase-4-typed-embedded.md) | `T1 == T2 == Q1 == D1` across all 49 files; zero sockets/text parsing in training path |
| **Python batched release** | Preallocated batched `reset`/`step` Python API over `battlefield`, frozen RL actor & multi-worker scaling. | [Phase 5](phase-5-python-batched-release.md) | Full 48-run release matrix + isolation/negative/tamper tests + benchmarks |

---

## Phase Overview & Stop Conditions

| Phase | Document | Primary Deliverable | Hard Stop Condition | Status |
| :--- | :--- | :--- | :--- | :--- |
| **Phase 0** | [Baseline & Tooling](phase-0-baseline-and-tooling.md) | Clean Docker **U** build, immutable scenario manifest, capture harness, Trace v1 schema, `parity.py` comparator, empty-poll repro | Unknown effective seed, unsupported protocol, missing input, or inability to launch a clean baseline | Completed |
| **Phase 1** | [Distributed Reference (**D**)](phase-1-distributed-reference.md) | Two matching **D** runs (`D1 == D2`) under contention, delays, and extra empty polls; 24-agent competition roster (22 players + 2 online coaches); frozen **D** image | Any dependence on receive poll count, registration race, wall-clock deadline, incomplete round, or illegal/out-of-band channel | Completed ([report](../reports/phase1-d-determinism.md)) |
| **Phase 2** | [State Isolation (UDP)](phase-2-state-isolation.md) | Exhaustive mutable-state inventory & instance-owned `lisan_al_gaib` state while retaining UDP | Any reset leak, A–B–A seed drift, cross-player state contamination, or diff vs frozen **D** | Not Started |
| **Phase 3** | [In-Memory Text (**Q**)](phase-3-in-memory-text.md) | Single-process **Q** over memory queues preserving original protocol strings | Any protocol payload discrepancy, reset drift, or diff vs frozen **D** | Not Started |
| **Phase 4** | [Typed Embedded Core (**T**)](phase-4-typed-embedded.md) | `battlefield` typed sensor/command engine preserving wire rounding & narrow actor interface | Any lost field, wire-conversion/rounding mismatch, truth leak, or single differing byte | Not Started |
| **Phase 5** | [Python Batched API & E1 Release](phase-5-python-batched-release.md) | Batched Python bindings over `battlefield`, frozen RL parity, multi-worker scaling, full E1 matrix & benchmarks | Batch interference, worker-dependent output, or any failed isolation/negative/tamper test | Not Started |

---

## Key Risk Gate

The single largest engineering uncertainty is achieving a complete, unambiguous live input round with unmodified UDP clients in **Phase 1**. Validate **D** end-to-end under load and freeze it before investing in the larger **Phase 2** state migration. Re-estimate timelines only after completing Phase 1 and the Phase 2 mutable-state audit.
