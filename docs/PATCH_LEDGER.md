# Upstream patch ledger

The [reference manifest](../reference/scenarios/e1_d_reference.json) records source commits and SHA-256 hashes for the patches below. The [port guide](../battlefield/ports/README.md) describes how to update them. Record new patches and modified in-tree copies here. Changes to reference behavior or state isolation require independent review.

## Overlay patches

The three `0001` patches change packaging. They have no intended effect on gameplay. The reference uses HELIOS Base player and coach executables without behavioral client patches. Any such patch would require a distinct `client-profile` label and review for both teams.

| Port and patch | Category | Effect |
| --- | --- | --- |
| [rcssserver 0001](../battlefield/ports/rcssserver/patches/0001-vcpkg-cmake-support.patch) | build-only | CMake policies, Boost and zlib discovery, install and export targets |
| [librcsc 0001](../battlefield/ports/librcsc/patches/0001-vcpkg-cmake-support.patch) | build-only | Relocatable libdeflate discovery and package exports |
| [helios-base 0001](../battlefield/ports/helios-base/patches/0001-expose-libraries-and-install.patch) | build-only | Library targets, static librcsc linkage, tools and a single installation of formation assets |
| [rcssserver 0002](../battlefield/ports/rcssserver/patches/0002-deterministic-seed-contract.patch) | D-reference | Registers and validates the simulator seed, controls type seeding and fixes the log result timestamp |
| [rcssserver 0003](../battlefield/ports/rcssserver/patches/0003-deterministic-pointer-order.patch) | D-reference | Orders player audio and coach substitutions by side and uniform number |
| [rcssserver 0004](../battlefield/ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch) | D-reference | Controls startup, polling, synchronous commits, diagnostics, shutdown and failure handling |

## Why the reference server is modified

The reviewed reference series `0002`–`0004` applies to [rcssserver 19.0.0](https://github.com/rcsoccersim/rcssserver/tree/ce870013f2c6b31b9e93774abb2822c2f346c287). It changes observable behavior. Identify this server by its profile, `E1-D-reference-phase1`.

- **Seeding and log time.** Upstream could fall back to the current time. The reference rejects invalid or absent seeds and initializes the simulation before generating player types. It registers reference options at parameter version 1000 to keep them out of v18 traffic and ULG6 parameter lists. The fixed start time gives the final result record a stable UTC timestamp of `197001010000`.
- **Ordering.** Pointer ordering could change which audio message a random draw selected or which substitution ran first. Canonical ordering removes heap addresses from both decisions.
- **Startup and polling.** Upstream could tick before registration finished and send CLang versions in connection order. Even empty socket polls could reshuffle clients and consume the next gameplay RNG draw. The reference waits for setup, queues datagrams per client and commits once per complete round. The round record includes the permutation and RNG checkpoints.
- **Shutdown.** Draining all 24 `bye` messages after `time_up` avoids a race with `time_over`. The [coach overlay](../reference/scenarios/overlays/coach_d_e1.conf) also sets `interval_msec` to 5000 and `server_wait_seconds` to 60 to avoid premature timeout decisions. The reference aborts on early player loss, including [dismissals](../battlefield/README.md#dismissals).

## Embedded adaptations

Both entries are classified as `isolation`. The embedded agents are modified implementations. Their compatibility evidence comes from the [snapshot tests](../battlefield/README.md#testing). Independent review of these adaptations remains pending.

| ID | Source | In-tree changes |
| --- | --- | --- |
| V-01 | [librcsc a29e97a4](https://github.com/helios-base/librcsc/tree/a29e97a4c6cc18f231deed0d3465eab9421113e8) | [World model and perception](../battlefield/src/agent/world/) use typed observations and commands, private localization randomness with explicit y, x, then candidate-index draw order, isolated visibility and teammate history, and a logging stub. The embedded build omits the full per-cycle WorldState archive, which has no readers in the embedded agents. |
| V-02 | [HELIOS Base 6fcfbf5b](https://github.com/helios-base/helios-base/tree/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37) | [Player logic](../battlefield/src/agent/player/) isolates strategy, actions, planners and caches. Loaded kick paths reference immutable KickTableData. Locally generated paths remain private. The [coach adaptation](../battlefield/src/agent/coach/) keeps substitution state private to each team. |

Keep upstream copyright and license notices. Track mutable state and reset behavior in the [state inventory](STATE_INVENTORY.md). The [embedded simulator](../battlefield/src/sim/) and [ULG6 writer](../battlefield/src/ulg6/) implement the server behavior separately from the overlay patches.
