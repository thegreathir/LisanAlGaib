# Working on LisanAlGaib

Read the [engine guide](battlefield/README.md) before changing simulation or agent behavior. For changes to capture, protocol or expected results, also read the [reference guide](reference/README.md), [snapshot guide](snapshots/README.md) and [Trace v1 schema](docs/TRACE_V1_SCHEMA.md).

## Build and verify

Run the C++ commands from `battlefield/`. Use `e1` for the runtime library and `e1-test` for snapshot tests.

```sh
cmake --preset e1-test
cmake --build --preset e1-test
ctest --preset e1-test
```

Run the reference tests from the repository root.

```sh
python3 -m unittest discover -s reference/tests -t reference
```

Run focused tests during development and the full affected suite before accepting behavior changes. Keep the independent Docker reference runnable separately.

## Engine invariants

- Use C++20 without compiler extensions and the `lisan_al_gaib` namespace for project code. Preserve the E1 floating-point flags, round-to-nearest, C locale and UTC. Never enable fast math.
- Keep mutable simulation, team, referee, logging, RNG, player and coach state instance-owned. Reset it between matches. Never use `thread_local` for per-agent isolation. Share only proven immutable data.
- Preserve protocol v18 wire rounding, truncation, parsing, field presence, order and timing in typed events. Preserve the private localization MT19937 seed `49827140` for each player.
- Keep player and online coach interfaces role-specific. Actors receive only legal observations and issue only their own commands. Keep simulator state, diagnostics, other agents’ memory and simulation RNG out of actor interfaces.
- Allow official server-mediated communication, including speech, pointing, attention, hearing and both online coaches. Reject unauthorized and cross-role traffic, fullstate, trainer, monitor and debug privileges. Prohibit out-of-band communication via files, sockets, IPC, shared memory or timing.

## Reference integrity

- Treat the [frozen profile](snapshots/e1-d-reference-phase1/) as read-only. Write captures and candidate profiles to fresh directories. Preserve historical profile names, manifest bytes and checksums.
- Compare all 49 mandatory files byte for byte and check the canonical round diagnostics. Any missing event, illegal command, incomplete match or differing byte fails verification. Never normalize match files, reorder events, apply tolerances or reuse recorded decisions for closed-loop verification.
- Use open-loop replay for component tests and diagnosis. Preserve the first divergence, identify its cause and add a regression test. Never weaken tests or refresh expected data to hide a failure.
- Follow the [overlay port workflow](battlefield/ports/README.md). Register numbered patches, bump port versions and update the [patch ledger](docs/PATCH_LEDGER.md). Record vendored modifications separately and update the [state inventory](docs/STATE_INVENTORY.md) for newly found or migrated state.
- Identify modified builds accurately. Keep the reference clients independent of the embedded agents. For intentional reference changes, create a new profile and verify repeatability before adopting new expectations.
