# Patch Ledger

Living ledger of every overlay patch maintained under `battlefield/ports/<port>/patches/`.

## Policy

1. **Every patch must be logged here before merge**, alongside bumping `"port-version"` in `battlefield/ports/<port>/vcpkg.json` and listing it in `battlefield/ports/<port>/portfile.cmake`.
2. **Never describe a modified server or client as stock.** Clearly separate:
   - `build-only` — CMake/vcpkg packaging and build compatibility changes that do **not** alter simulation physics, scheduling, RNG, perception, or protocol behaviour.
   - `D-reference` — Phase 1 changes required for the deterministic distributed reference (**D**): seed input, 24-agent scripted startup/readiness (22 players + 2 online coaches), poll-isolated intake queues, canonical single-shuffle commit, competition-legal protocol / out-of-band isolation enforcement, and fail-closed error handling.
   - `isolation` — Phase 2+ changes extracting mutable static/global state into instance-owned contexts inside `namespace lisan_al_gaib` (including per-team `CoachContext`).
   - `client-profile` — Any client modification required if readiness or UDP packet ordering cannot be achieved with unmodified HELIOS Base binaries (`sample_player`, `sample_coach`) — automatically disqualifies a "stock-player"/"stock-coach" claim and must be applied symmetrically to both teams.
3. **Independent review required** for every `D-reference` and `isolation` patch so a shared bug cannot silently become the reference specification.
4. **If D changes**, issue a new E1 profile revision and re-run full D self-comparison (`D1 = D2`) before comparing Q or T.

5. **Vendored forks are not port patches but must be ledgered.** Copying upstream source into `battlefield/src/` and modifying it bypasses the numbered-patch mechanism, so every such fork is recorded below under category `isolation` with its pin, scope, and stock-label impact.

---

## Active Patches

| Port | Patch File | Upstream Pin | Category | Stock-Label Impact | Summary | Reviewed By |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `rcssserver` | [`0001-vcpkg-cmake-support.patch`](../battlefield/ports/rcssserver/patches/0001-vcpkg-cmake-support.patch) | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`19.0.0`) | `build-only` | Packaging/CMake only; no runtime behaviour changes intended (verify clean U baseline in Phase 0) | Updates CMake minimum/policies, Boost/zlib discovery, and install/export targets for vcpkg. | Initial port setup |
| `rcssserver` | [`0002-deterministic-seed-contract.patch`](../battlefield/ports/rcssserver/patches/0002-deterministic-seed-contract.patch) | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`19.0.0#1`) | `D-reference` | **Disqualifies stock-server claim** when `deterministic_mode=true`; profile `E1-D-reference-phase1`. | Registers `random_seed` and E1 reference options at param version `1000` (omitted from v18/ULG6 wire params); validates `[0, 2147483647]` seed, disables `std::time(0)` / `std::random_device` fallbacks, and pins `M_start_time = 0` (`197001010000` UTC) in `deterministic_mode` so ULG6 `(result ...)` has no wall-clock minute rollover. | Phase 1 review |
| `rcssserver` | [`0003-deterministic-pointer-order.patch`](../battlefield/ports/rcssserver/patches/0003-deterministic-pointer-order.patch) | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`19.0.0#1`) | `D-reference` | **Disqualifies stock-server claim**; eliminates heap-address/ASLR nondeterminism. | Orders `AudioSenderPlayerv8::M_player_msgs` multimap and `OnlineCoach::change_player_types` map canonically by `(side, unum)` instead of raw `const Player*` heap addresses. | Phase 1 review |
| `rcssserver` | [`0004-deterministic-startup-and-sync-round.patch`](../battlefield/ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch) | `ce870013f2c6b31b9e93774abb2822c2f346c287` (`19.0.0#1`) | `D-reference` | **Disqualifies stock-server claim** when `deterministic_mode=true`; profile `E1-D-reference-phase1`. | Adds pre-tick 24-agent admission & setup barrier, canonical `sendPlayerClangVer()` order, container canonicalization, poll-isolated raw UDP intake queues (zero shuffles/RNG during polling), quote-aware `(done)`/`(bye)` scanner, single canonical seeded-shuffle commit + JSONL diagnostics, clean `time_up` `(bye)` drain, and non-zero fail-closed watchdog/privilege abort. | Phase 1 review |
| `librcsc` | [`0001-vcpkg-cmake-support.patch`](../battlefield/ports/librcsc/patches/0001-vcpkg-cmake-support.patch) | `a29e97a4c6cc18f231deed0d3465eab9421113e8` | `build-only` | Packaging/CMake only; no runtime behaviour changes intended (verify clean U baseline in Phase 0) | Prefers relocatable vcpkg `libdeflate` CMake config package and adjusts install/export rules. | Initial port setup |
| `helios-base` | [`0001-expose-libraries-and-install.patch`](../battlefield/ports/helios-base/patches/0001-expose-libraries-and-install.patch) | `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37` (`port-version: 1`) | `build-only` | Packaging/CMake only; no runtime behaviour changes intended (verify clean U baseline in Phase 0) | Exposes `helios-base::{player,coach,trainer}` CMake targets, supports static `librcsc`, installs formations once under `share/helios-base/` (exported via `HELIOS_BASE_DATADIR`), and stages scripts/sample configs to `tools/helios-base/`. | Initial port setup + asset hardening |

---

## Planned Patch Groups (Not Yet Implemented)

| Target Phase | Port | Planned Patch Scope | Category |
| :--- | :--- | :--- | :--- |
| Phase 1 | `rcssserver` | Reference-only validated seed input (`0..2,147,483,647`), reject time fallback, verify heteroplayer inheritance | `D-reference` (Implemented: `0002`) |
| Phase 1 | `rcssserver` | Canonical `(side, unum)` ordering for audio multimap and coach batch substitution maps (eliminating heap pointer order) | `D-reference` (Implemented: `0003`) |
| Phase 1 | `rcssserver` | Scripted 24-agent roster admission, poll-isolated UDP intake queues, `done`-gated single canonical seeded-shuffle commit, clean `time_over` drain, fail-closed watchdog/privilege abort | `D-reference` (Implemented: `0004`) |
| Phase 1 (if required) | `helios-base` / `librcsc` | Only if live readiness or UDP packet ordering cannot be verified unmodified — requires new client profile label | `client-profile` |
| Phase 2 | `rcssserver`, `librcsc`, `helios-base` | Extract static/global/singleton state into instance-owned objects (see [`STATE_INVENTORY.md`](STATE_INVENTORY.md)) | `isolation` |

---

## Vendored Forks (`isolation`, in-tree under `battlefield/src/`)

These are **not** overlay-port patches (`battlefield/ports/` is unchanged by `feat/battlefield-cpp-engine`). They are modified copies of pinned upstream sources compiled into `battlefield_agent`. They **disqualify any "stock helios-base / librcsc" claim** for the embedded runtime; equivalence to the stock **D** clients is established only by the byte-for-byte Catch2 suite (all 10 frozen seeds, 490 artifacts + 10 `commit_diag.jsonl`).

| ID | Source Pin | In-tree Location | Category | Stock-Label Impact | Summary | Reviewed By |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `V-01` | `librcsc` `a29e97a4c6cc18f231deed0d3465eab9421113e8` | `battlefield/src/agent/world/` (~50 files: `world_model`, `self_object`, `object_table`, `localization_default`, `intercept_*`, `see_state`, `view_grid_map`, `say_message_builder`, ...) | `isolation` | **Disqualifies stock-librcsc claim** for embedded runtime. | Every static/singleton moved into instance-owned context (`LocalizationDefault` private `mt19937(49827140)`, `ViewGridMap`, `SeeState`, teammate history); s-expression `parse()` replaced by typed `protocol::Obs*` ingestion; `ActionEffector` emits typed `protocol::Cmd*`; `rcsc::dlog` replaced by a zero-I/O stub; upstream quirks preserved (`M_fullstate_time` default `(0,0)`, `BodySensor::parseAttentionto` `%7[^)]`). | Pending independent review |
| `V-02` | `helios-base` `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37` | `battlefield/src/agent/player/` (~230 files: `Strategy`, planners, `Body_*`/`Neck_*`/`Bhv_*`, roles, `SampleCommunication`) and `battlefield/src/agent/coach/` | `isolation` | **Disqualifies stock-helios-base claim** for embedded runtime. | ~40 mutable statics/singletons (`Strategy::instance()`, `ActionChainHolder`, `FieldAnalyzer`, `KickTable`, generators, `Bhv_BasicTackle`, `Bhv_GoalieFreeKick`, `SampleCoach` first-sub flag, per-process latched `SHOOT_ANGLE_THRESHOLD`) made instance-owned; kick table and formations shared only as immutable `KickTableData` / `FormationSet`; `InterceptEvaluator::create()` returns `nullptr` to match the frozen D binary (static-archive linkage drops the registrar). | Pending independent review |

Policy 3 (independent review) is **not yet satisfied** for `V-01` / `V-02`; byte-exact parity against **D** is the only current evidence.
