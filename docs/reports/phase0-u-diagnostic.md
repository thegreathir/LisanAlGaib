# Phase 0 Report — Clean Upstream Runtime (**U**) Diagnostic Runs

Diagnostic baseline verification for **Profile E1 Phase 0** ([`docs/phases/phase-0-baseline-and-tooling.md`](../phases/phase-0-baseline-and-tooling.md)), executing two live 11v11 clean upstream (**U**) matches inside the pinned Docker image via [`parity.py`](../../parity.py) and [`run-u-docker`](../../run-u-docker).

---

## 1. Build Provenance & Linkage Verification

- **Profile:** `E1-U-baseline-phase0` (zero behavioural patches; only `build-only` CMake/vcpkg patches listed in [`docs/PATCH_LEDGER.md`](../PATCH_LEDGER.md))
- **Scenario Manifest:** [`scenarios/e1_u_baseline.json`](../../scenarios/e1_u_baseline.json)
- **Docker Base Image Digest:** `ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09`
- **Built Image Tag / Digest:** `lisan-al-gaib/u-baseline:phase0` (`sha256:6cdb87af314bfe27c36c8d0eb8e0ab096af9b55598ff4e924c045ed3fe1e2e1f`)
- **OS / Toolchain:** `Ubuntu 24.04.5 LTS`, `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0`, `libstdc++6 14.2.0-4ubuntu2~24.04.2`
- **vcpkg / Triplet:** `vcpkg 2026.10.16`, triplet `x64-linux-e1` (`-fno-fast-math -ffp-contract=off`, rounding `FE_TONEAREST`, `LC_ALL=C`, `LANG=C`, `TZ=UTC`)

### Pinned Binaries & SHA-256 Hashes

| Binary | Size (bytes) | SHA-256 | Dynamic `librcsc` Shadowing |
|---|---:|---|---|
| `/opt/lisan/u/rcssserver/rcssserver` | `2,960,985` | `2f479720a93b6bff4ea29940459d458d6d5614865c1c7bdba746812bd0b5edbc` | N/A (only `libstdc++`, `libm`, `libgcc_s`, `libc`) |
| `/opt/lisan/u/helios-base/sample_player` | `3,179,153` | `c0bbf8e7febd427e6881881029023d710432ff6ab80f7870792fddc2323040a8` | **None** — statically linked `librcsc 20261229.01` (`ldd` verified) |
| `/opt/lisan/u/librcsc/rcgvalidator` | `1,281,729` | `cab05b488e9da837b433290e7a6ae84f477d0832a5dca178995061598e4802b6` | **None** — statically linked `librcsc 20261229.01` |

---

## 2. Live 11v11 Diagnostic Runs (`U1` and `U2`)

Command executed:

```sh
python3 parity.py \
  --reference ./run-u-docker \
  --manifest scenarios/e1_u_baseline.json \
  --seed 42 \
  --out /tmp/phase0_u_diag
```

| Metric | Run `U1` (`ref1`) | Run `U2` (`ref2`) |
|---|---|---|
| Supplied `SEED` | `42` | `42` |
| Effective Simulator Seed (`time(0)` fallback) | `1798671515` | `1798671547` |
| Effective Heteroplayer Seed (inherited) | `1798671515` | `1798671547` |
| Wall-clock Match + Decode Time | `31.123 s` | `30.291 s` |
| All 23 Processes Exited `0` | Yes | Yes |
| Roster (`22/22`, Protocol v18) | `L01..L11, R01..R11` | `L01..L11, R01..R11` |
| Coaches / Trainers / Monitors | `0 / 0 / 0` | `0 / 0 / 0` |
| Silence Violations (`say`, `pointto`, non-referee `hear`, `fullstate`) | **`0`** | **`0`** |
| UDP Endpoint Violations | `0` | `0` |
| `match.rcg` Format & Size | Uncompressed ULG6, `21,015,803` bytes (`6,850` lines, `6,719` shows) | Uncompressed ULG6, `20,458,823` bytes (`6,678` lines, `6,559` shows) |
| Final Cycle / Playmode / Score | `6000` / `time_over` / `HELIOS_L 5 - 1 HELIOS_R` | `6000` / `time_over` / `HELIOS_L 3 - 1 HELIOS_R` |
| `rcgvalidator` Check | Exit `0` (valid ULG6) | Exit `0` (valid ULG6) |
| Kickoff / First `play_on` Cycle | `(playmode 1 kick_off_l)` -> `(playmode 26 play_on)` | `(playmode 1 kick_off_l)` -> `(playmode 28 play_on)` |
| Mandatory Artifacts Produced & Validated | `45 / 45` non-empty | `45 / 45` non-empty |

---

## 3. Key Observations for Phase 1

1. **Unmodified `sample_player` is completely silent with `use_communication : off` and `--without-coach`:**
   - Across two full 6,000-cycle matches (~149k decision cycles per team, ~800k UDP datagrams per match), unmodified `sample_player` explicitly sent `(ear (off opp))(ear (off our))` at startup and emitted **zero `say`**, **zero `pointto`**, **zero `attentionto`**, and received **100% `referee`-only `hear`** messages.
   - This is strong evidence that Phase 1 (**D**) can start with unmodified `sample_player` binaries under the stock-player profile without immediately needing a `client-profile` patch for silence.
2. **Expected uncontrolled divergence in stock **U** (wall-clock fallback seed):**
   - `parity.py` validated all 45 artifacts on both runs and pinpointed the exact earliest divergence:
     - `match.rcg` byte offset `4855` (line 3, `player_param`): `b'(random_seed 1798671515)'` (`0x31`) vs `b'(random_seed 1798671547)'` (`0x34`).
     - `L01.obs`..`R11.obs` byte offset `6031` (`stream_index=2`, `cycle=0`, `phase=PARAM_SETUP`, `OBS_PLAYER_PARAM`): `0x9b` vs `0xbb` (the low byte of the `int64` `random_seed`).
   - Per [`docs/SPEC.md`](../SPEC.md) §1 and §3 Milestone 0, stock **U** runs with different wall-clock seeds are uncontrolled diagnostic observations; fixing seed input and poll-isolated scheduling is the objective of **Phase 1 (D)**.
3. **Protocol v18 `sense_body` coverage verified live:**
   - Live captures confirmed protocol v18 `sense_body` carries both `(focus_point <dist> <dir>)` and `(change_focus <count>)`, both explicitly typed in [`docs/TRACE_V1_SCHEMA.md`](../TRACE_V1_SCHEMA.md), and confirmed `rcssserver` sends `(ok synch_see)` automatically on protocol v18 initialization in `synch_mode`.
