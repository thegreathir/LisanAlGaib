# Phase 0 Report — Clean Upstream Runtime (**U**) Diagnostic Runs

Diagnostic baseline verification for **Profile E1 Phase 0** ([`docs/phases/phase-0-baseline-and-tooling.md`](../phases/phase-0-baseline-and-tooling.md)), executing live 11v11 + 2 online coaches competition-legal clean upstream (**U**) matches inside the pinned Docker images on both **`x86_64`** and **`aarch64`** via [`parity.py`](../../parity.py) and [`run-u-docker`](../../run-u-docker).

---

## 1. Build Provenance, Source Pins & Linkage Verification (`x86_64` Native Verification)

- **Profile:** `E1-U-baseline-phase0` (zero behavioural patches; only `build-only` CMake/vcpkg patches listed in [`docs/PATCH_LEDGER.md`](../PATCH_LEDGER.md))
- **Scenario Manifest:** [`scenarios/e1_u_baseline.json`](../../scenarios/e1_u_baseline.json)
- **Clean-Tree & Patch Verification:** All 3 upstream overlay ports checked against pinned commit SHAs and patch SHA-256s in `build-metadata.json` (`rcssserver` `ce870013f2c6b31b9e93774abb2822c2f346c287`, `librcsc` `a29e97a4c6cc18f231deed0d3465eab9421113e8`, `helios-base` `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37`).
- **Docker Base Image Digest:** `ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09` (multi-arch `amd64` + `arm64/v8`)
- **Built Image Tag / Digest:** `lisan-al-gaib/u-baseline:phase0` (`sha256:85d61855a71cece987165af429c1c379002236abaa059502957628376bc94cc2`)
- **OS / Toolchain:** `Ubuntu 24.04.5 LTS` (`x86_64`), `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0`, `libstdc++6 14.2.0-4ubuntu2~24.04.2`
- **vcpkg / Triplet & Key Dependencies:** `vcpkg 2026.10.16`, triplet `x64-linux-e1` (`-fno-fast-math -ffp-contract=off`, rounding `FE_TONEAREST`, `LC_ALL=C`, `LANG=C`, `TZ=UTC`), 75 installed packages including `rcssserver 19.0.0`, `librcsc 2026-12-29` (`20261229.01`), `helios-base 2026-12-29`, `boost-* 1.92.0`, `zlib 1.3.2#2`, `libdeflate 1.26`.

### Pinned Binaries & SHA-256 Hashes (`x64-linux-e1`)

| Binary | Size (bytes) | SHA-256 | Dynamic `librcsc` Shadowing |
|---|---:|---|---|
| `/opt/lisan/u/rcssserver/rcssserver` | `2,960,985` | `2f479720a93b6bff4ea29940459d458d6d5614865c1c7bdba746812bd0b5edbc` | N/A (`libstdc++`, `libm`, `libgcc_s`, `libc` only) |
| `/opt/lisan/u/helios-base/sample_player` | `3,179,153` | `c0bbf8e7febd427e6881881029023d710432ff6ab80f7870792fddc2323040a8` | **None** — statically linked `librcsc 20261229.01` (`ldd` + `--help` verified) |
| `/opt/lisan/u/helios-base/sample_coach` | `1,060,337` | `c99c4eb90b2db4b8d116c7594824e354737668e13cf72fc1ffcc40a83a3fac46` | **None** — statically linked `librcsc 20261229.01` (`ldd` + `--help` verified) |
| `/opt/lisan/u/librcsc/rcgvalidator` | `1,281,729` | `cab05b488e9da837b433290e7a6ae84f477d0832a5dca178995061598e4802b6` | **None** — statically linked `librcsc 20261229.01` |

*(Offline `sample_trainer` is explicitly excluded from the runtime Docker stage.)*

### Live 24-Agent Competition Diagnostic Runs (`x86_64`, `U1` and `U2`)

Command executed:

```sh
python3 parity.py \
  --reference ./run-u-docker \
  --manifest scenarios/e1_u_baseline.json \
  --seed 42 \
  --out /tmp/phase0_u_diag_x86_64
```

| Metric | Run `U1` (`ref1`) | Run `U2` (`ref2`) |
|---|---|---|
| Supplied `SEED` | `42` | `42` |
| Effective Simulator Seed (`time(0)` fallback) | `1798726263` | `1798726304` |
| Effective Heteroplayer Seed (inherited) | `1798726263` | `1798726304` |
| Wall-clock Match + Decode Time | `40.524 s` | `38.760 s` |
| All 25 Processes Exited `0` (1 server + 22 players + 2 coaches) | Yes | Yes |
| Competition Roster (`24/24`, Protocol v18) | `L01..L11, R01..R11, LC, RC` | `L01..L11, R01..R11, LC, RC` |
| Observed Registration Order | `L01..L11, LC, R01..R11, RC` | `L01..L11, LC, R01..R11, RC` |
| Online Coaches / Offline Trainers / Monitors | `2 / 0 / 0` | `2 / 0 / 0` |
| OS Isolation (24 dedicated UIDs `10002..10025`, `0700` staging) | Active | Active |
| Legal Comms Decoded (Player `say` / Coach `say` / Coach subs / Total `hear`) | `27,407` / `12` / `28` / `215,945` | `26,255` / `6` / `26` / `205,704` |
| Illegal Protocol / Privilege Violations | **`0`** | **`0`** |
| UDP Endpoint Violations | **`0`** | **`0`** |
| Effective `server_param` Manifest Verification | Pass (`0` errors) | Pass (`0` errors) |
| `match.rcg` Format & Size | Uncompressed ULG6, `23,135,058` bytes (`6,872` lines, `6,749` shows) | Uncompressed ULG6, `22,016,756` bytes (`6,515` lines, `6,419` shows) |
| Final Cycle / Playmode / Score | `6000` / `time_over` / `HELIOS_L 0 - 3 HELIOS_R` | `6000` / `time_over` / `HELIOS_L 2 - 1 HELIOS_R` |
| `rcgvalidator` Check | Exit `0` (valid ULG6) | Exit `0` (valid ULG6) |
| Kickoff / First `play_on` Cycle | `(playmode 1 kick_off_l)` -> `(playmode 28 play_on)` | `(playmode 1 kick_off_l)` -> `(playmode 35 play_on)` |
| Mandatory Artifacts Produced & Validated | `49 / 49` non-empty | `49 / 49` non-empty |

- **Earliest Divergence (`x86_64`, `parity.py` exit `1`):**
  - `L01.obs`..`R11.obs` byte offset `6031` (`stream_index=2`, `cycle=0`, `phase=PARAM_SETUP`, `OBS_PLAYER_PARAM`): `0x77` vs `0xa0` (the low byte of `int64` `random_seed` `1798726263` vs `1798726304`).
  - `LC.obs` / `RC.obs` byte offset `6013` (`stream_index=2`, `cycle=0`, `phase=PARAM_SETUP`, `OBS_PLAYER_PARAM`): `0x77` vs `0xa0`.
  - `match.rcg` byte offset `4854` (line 3, `player_param`): `0x32` vs `0x33`.

---

## 2. Build Provenance, Source Pins & Linkage Verification (`aarch64` Native Verification)

- **Profile:** `E1-U-baseline-phase0-arm64` (zero behavioural patches; only `build-only` CMake/vcpkg patches listed in [`docs/PATCH_LEDGER.md`](../PATCH_LEDGER.md))
- **Scenario Manifest:** [`scenarios/e1_u_baseline_arm64.json`](../../scenarios/e1_u_baseline_arm64.json)
- **Clean-Tree & Patch Verification:** All 3 upstream overlay ports checked against pinned commit SHAs and patch SHA-256s in `build-metadata.json` (`rcssserver` `ce870013f2c6b31b9e93774abb2822c2f346c287`, `librcsc` `a29e97a4c6cc18f231deed0d3465eab9421113e8`, `helios-base` `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37`).
- **Docker Base Image Digest:** `ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09` (multi-arch `amd64` + `arm64/v8`)
- **Built Image Tag / Digest:** `lisan-al-gaib/u-baseline:phase0-arm64` (`sha256:9b37e3e3e803a505710bb726c8d7a4b9ab0b7e79f896b37c33d10b5d6facc691`)
- **OS / Toolchain:** `Ubuntu 24.04.5 LTS` (`aarch64`), `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0`, `libstdc++6 14.2.0-4ubuntu2~24.04.2`
- **vcpkg / Triplet & Key Dependencies:** `vcpkg 2026.10.16`, triplet `arm64-linux-e1` (`-fno-fast-math -ffp-contract=off`, rounding `FE_TONEAREST`, `LC_ALL=C`, `LANG=C`, `TZ=UTC`), 75 installed packages including `rcssserver 19.0.0`, `librcsc 2026-12-29` (`20261229.01`), `helios-base 2026-12-29`, `boost-* 1.92.0`, `zlib 1.3.2#2`, `libdeflate 1.26`.

### Pinned Binaries & SHA-256 Hashes (`arm64-linux-e1`)

| Binary | Size (bytes) | SHA-256 | Dynamic `librcsc` Shadowing |
|---|---:|---|---|
| `/opt/lisan/u/rcssserver/rcssserver` | `2,964,993` | `a3bcb45aa5ee18cb8c47c72c7825b25b1a377f3d4ee664fcd2636800b699af15` | N/A (`libstdc++`, `libm`, `libgcc_s`, `libc` only) |
| `/opt/lisan/u/helios-base/sample_player` | `3,023,273` | `6949bb9b3ffb9858e046263368b944a17df99d0076df283ed149242351120599` | **None** — statically linked `librcsc 20261229.01` (`ldd` + `--help` verified) |
| `/opt/lisan/u/helios-base/sample_coach` | `994,681` | `52b59e3d269d105b3310aa9145a977ced2a872a95ee1eb9c64c17962cb26168f` | **None** — statically linked `librcsc 20261229.01` (`ldd` + `--help` verified) |
| `/opt/lisan/u/librcsc/rcgvalidator` | `994,769` | `70bbc621488332035d1c2d77374777db1504cdcdc01c97d7bd6656587facfe46` | **None** — statically linked `librcsc 20261229.01` |

*(Offline `sample_trainer` is explicitly excluded from the runtime Docker stage.)*

### Live 24-Agent Competition Diagnostic Runs (`aarch64`, `U1` and `U2`)

Command executed:

```sh
python3 parity.py \
  --reference ./run-u-docker \
  --manifest scenarios/e1_u_baseline_arm64.json \
  --seed 42 \
  --out /tmp/phase0_u_diag_arm64
```

| Metric | Run `U1` (`ref1`) | Run `U2` (`ref2`) |
|---|---|---|
| Supplied `SEED` | `42` | `42` |
| Effective Simulator Seed (`time(0)` fallback) | `1798684311` | `1798684369` |
| Effective Heteroplayer Seed (inherited) | `1798684311` | `1798684369` |
| Wall-clock Match + Decode Time | `56.865 s` | `57.587 s` |
| All 25 Processes Exited `0` (1 server + 22 players + 2 coaches) | Yes | Yes |
| Competition Roster (`24/24`, Protocol v18) | `L01..L11, R01..R11, LC, RC` | `L01..L11, R01..R11, LC, RC` |
| Observed Registration Order | `L01..L11, LC, R01..R11, RC` | `L01..L11, LC, R01..R11, RC` |
| Online Coaches / Offline Trainers / Monitors | `2 / 0 / 0` | `2 / 0 / 0` |
| OS Isolation (24 dedicated UIDs `10002..10025`, `0700` staging) | Active | Active |
| Legal Comms Decoded (Player `say` / Coach `say` / Coach subs / Total `hear`) | `26,508` / `11` / `28` / `212,325` | `27,673` / `15` / `28` / `218,192` |
| Illegal Protocol / Privilege Violations | **`0`** | **`0`** |
| UDP Endpoint Violations | **`0`** | **`0`** |
| Effective `server_param` Manifest Verification | Pass (`0` errors) | Pass (`0` errors) |
| `match.rcg` Format & Size | Uncompressed ULG6, `23,008,091` bytes (`6,875` lines, `6,749` shows) | Uncompressed ULG6, `23,603,885` bytes (`7,074` lines, `6,929` shows) |
| Final Cycle / Playmode / Score | `6000` / `time_over` / `HELIOS_L 2 - 1 HELIOS_R` | `6000` / `time_over` / `HELIOS_L 2 - 4 HELIOS_R` |
| `rcgvalidator` Check | Exit `0` (valid ULG6) | Exit `0` (valid ULG6) |
| Kickoff / First `play_on` Cycle | `(playmode 1 kick_off_l)` -> `(playmode 28 play_on)` | `(playmode 1 kick_off_l)` -> `(playmode 22 play_on)` |
| Mandatory Artifacts Produced & Validated | `49 / 49` non-empty | `49 / 49` non-empty |

- **Earliest Divergence (`aarch64`, `parity.py` exit `1`):**
  - `L01.obs`..`R11.obs` byte offset `6031` (`stream_index=2`, `cycle=0`, `phase=PARAM_SETUP`, `OBS_PLAYER_PARAM`): `0x97` vs `0xd1` (the low byte of `int64` `random_seed` `1798684311` vs `1798684369`).
  - `LC.obs` / `RC.obs` byte offset `6013` (`stream_index=2`, `cycle=0`, `phase=PARAM_SETUP`, `OBS_PLAYER_PARAM`): `0x97` vs `0xd1`.
  - `match.rcg` byte offset `4855` (line 3, `player_param`): `0x31` vs `0x36`.

---

## 3. Key Observations for Phase 1

1. **Full official RoboCup 2D competition communication works cleanly end-to-end on both `x86_64` and `aarch64` with unmodified `sample_player` and `sample_coach`:**
   - Across full 6,000-cycle matches on both architectures, unmodified `sample_player` (`use_communication : on`) and `sample_coach` (`use_eye : on`, `hear_say : on`, `use_hetero : on`, `use_advice : on`, `use_freeform : on`) exchanged over `26,200` player `say` messages, `6–15` online coach freeform messages, `26–28` online coach `change_player_type` substitutions, and `205k–218k` `hear` messages with **zero** protocol errors or illegal/cross-role violations.
   - Live captures verified Protocol v18 online coach handshakes use `(init <l|r> ok)` (recorded as `OBS_COACH_INIT` with `uint8 side` in [`docs/TRACE_V1_SCHEMA.md`](../TRACE_V1_SCHEMA.md)), and online coaches participate synchronously in `(think)` / `(done)` rounds (`~6,600–7,000` rounds per coach per match).
2. **Expected uncontrolled divergence in stock **U** (wall-clock fallback seed):**
   - `parity.py` validated all **49/49** artifacts on every run and pinpointed the exact earliest divergence to the `OBS_PLAYER_PARAM` `random_seed` field at identical byte offsets on both `x86_64` and `aarch64` (`L01..R11.obs` byte `6031`, `LC/RC.obs` byte `6013`, `match.rcg` line 3 `player_param`).
   - Per [`docs/SPEC.md`](../SPEC.md) §1 and §3 Milestone 0, stock **U** runs with different wall-clock seeds are uncontrolled diagnostic observations; fixing seed input and poll-isolated 24-agent scheduling is the objective of **Phase 1 (D)**.
3. **OS-level out-of-band isolation verified:**
   - All 24 live agent processes ran cleanly under dedicated unprivileged UIDs (`10002..10025`) with private `0700` workdirs while `/tmp`, `/var/tmp`, `/dev/shm`, and `/run/lisan` remained locked to root-only (`0700`) for the entire match, preventing out-of-band file/shared-memory communication or premature access to `rcssserver` logs and seeds.
