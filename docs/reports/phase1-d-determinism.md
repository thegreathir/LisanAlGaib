# Phase 1 Report — Deterministic Distributed Reference (**D**) Verification

Verification report for **Profile E1 Runtime D** (`E1-D-reference-phase1`), proving byte-for-byte determinism (`D1 == D2`) for live 11v11 + 2 online coaches matches (`rcssserver` 19.0.0 + unmodified `helios-base` `sample_player` & `sample_coach` + unmodified `librcsc`) across **10 diverse seeds**, **8 adversarial stress invariance runs**, and **6 fail-closed negative tests**.

---

## 1. Frozen Build Provenance & Patch Summary (`x86_64`)

- **Profile:** `E1-D-reference-phase1` (`runtime_kind: "D"`, `schedule_version: "e1-d-poll-isolated-v1"`)
- **Scenario Manifest:** [`scenarios/e1_d_reference.json`](../../scenarios/e1_d_reference.json)
- **Frozen Docker Image Tag / Digest:** `lisan-al-gaib/d-reference:phase1` (`sha256:675b1cd921dddd3563dacd97be03225bdb27a1ace1bf74521cc19f4700facea3`)
- **Base Image Digest:** `ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09`
- **Toolchain / Triplet:** `Ubuntu 24.04.5 LTS` (`x86_64`), `g++ 13.3.0`, `libstdc++6 14.2.0`, `vcpkg 2026.10.16`, `x64-linux-e1` (`-fno-fast-math -ffp-contract=off`, `FE_TONEAREST`, `LC_ALL=C`, `LANG=C`, `TZ=UTC`)

### Pinned Binaries (Unmodified Stock HELIOS Base Clients)

| Binary | Size (bytes) | SHA-256 | Relation to Phase 0 Clean U |
|---|---:|---|---|
| `/opt/lisan/d/rcssserver/rcssserver` | `2,998,161` | `d54125bf7c474f19508c27907c91e470b0162e19ab614f8c3a2859cc88a331d4` | Carries reviewed `D-reference` patches `0002`–`0004` (not stock) |
| `/opt/lisan/d/helios-base/sample_player` | `3,179,153` | `c0bbf8e7febd427e6881881029023d710432ff6ab80f7870792fddc2323040a8` | **Bit-for-bit identical** to Phase 0 Clean U (`0` client patches) |
| `/opt/lisan/d/helios-base/sample_coach` | `1,060,337` | `c99c4eb90b2db4b8d116c7594824e354737668e13cf72fc1ffcc40a83a3fac46` | **Bit-for-bit identical** to Phase 0 Clean U (`0` client patches) |
| `/opt/lisan/d/librcsc/rcgvalidator` | `1,281,729` | `cab05b488e9da837b433290e7a6ae84f477d0832a5dca178995061598e4802b6` | **Bit-for-bit identical** to Phase 0 Clean U |

### Reviewed `D-reference` Overlay Patches (`battlefield/ports/rcssserver/patches/`)

| Patch | Category | SHA-256 | Purpose |
|---|---|---|---|
| [`0002-deterministic-seed-contract.patch`](../../battlefield/ports/rcssserver/patches/0002-deterministic-seed-contract.patch) | `D-reference` | `b983cd473365d6c6c36bed57072726c64f6e940bc66b2a401bd3ce1e2c3779c6` | Registers `random_seed` & reference options at param version `1000` (omitted from v18/ULG6 wire params); validates `[0, 2147483647]` seed; forbids `std::time(0)` and `std::random_device` fallbacks; pins `M_start_time = 0` (`197001010000` UTC) in `deterministic_mode` to prevent wall-clock rollover in ULG6 `(result ...)`. |
| [`0003-deterministic-pointer-order.patch`](../../battlefield/ports/rcssserver/patches/0003-deterministic-pointer-order.patch) | `D-reference` | `06be46bff462eae8b6f90af203ac591972be9d3772e3c222b40f3acd6ed64c3d` | Replaces raw `const Player*` pointer-address ordering in `AudioSenderPlayerv8::M_player_msgs` and `OnlineCoach::change_player_types` with canonical `(side, unum)` ordering, eliminating ASLR/heap-layout nondeterminism in `irand()` audio selection and batch substitutions. |
| [`0004-deterministic-startup-and-sync-round.patch`](../../battlefield/ports/rcssserver/patches/0004-deterministic-startup-and-sync-round.patch) | `D-reference` | `4158faf02b875a9edf0ddfbbbf96683eea70a17d310f1e6f41ece110b9138615` | Pre-tick 24-agent admission & setup barrier; canonical `sendPlayerClangVer()` order; container canonicalization; poll-isolated raw UDP intake queues (0 shuffles / 0 `DefaultRNG` draws during polling); quote-aware `(done)`/`(bye)` scanner; single canonical seeded-shuffle commit with JSONL diagnostics; clean `time_up` `(bye)` drain; fail-closed watchdog/privilege non-zero exit. |

---

## 2. Multi-Seed Verification Matrix (`10/10` Seeds, `20` Full Matches, `980` Artifacts)

Command executed:

```sh
python3 scripts/verify_d_determinism.py \
  --manifest scenarios/e1_d_reference.json \
  --seeds 0 1 7 42 1337 2026 99999 1234567 1000000007 2147483647 \
  --stress-seeds 42 2026 \
  --jobs 5 \
  --out /tmp/d_verify/final_matrix
```

Every run executed all 6,000 cycles to `time_over`, passed `rcgvalidator`, verified outgoing-vs-intake datagram accounting with `0` discrepancies, verified OS-level OOB isolation (`tmp_write`, `shm_write`, `vartmp_write`, `run_write`, `private_read` all kernel-blocked for agent UIDs), and matched `commit_diag.jsonl` (every round's permutation, `rng_before`, `rng_after`, and per-agent datagram count).

| Seed | Final Score (`L - R`) | Commit Rounds | Round Datagrams | Socket Polls (`D1` / `D2`) | `match.rcg` Bytes | `match.rcg` SHA-256 | Parity (`D1 == D2`) |
|---:|---|---:|---:|---|---:|---|---|
| `0` | `3 - 1` | `6,849` | `164,417` | `68,420` / `68,778` | `22,772,958` | `b6f0a6dd9a36f17b...` | **49/49 PASS** |
| `1` | `5 - 4` | `6,919` | `166,098` | `68,352` / `68,102` | `22,971,139` | `da59494cc32ac128...` | **49/49 PASS** |
| `7` | `2 - 5` | `6,999` | `168,018` | `69,983` / `69,951` | `23,201,274` | `15c794f5f77aafbd...` | **49/49 PASS** |
| `42` | `4 - 5` | `7,069` | `169,697` | `70,012` / `70,176` | `23,468,704` | `c52c8d8141a21a8f...` | **49/49 PASS** |
| `1337` | `5 - 3` | `7,078` | `169,908` | `72,069` / `72,217` | `23,531,581` | `ba69d7e2d09f6ff6...` | **49/49 PASS** |
| `2026` | `4 - 4` | `6,989` | `167,769` | `68,471` / `69,196` | `23,219,970` | `c35900b6ee4c53c5...` | **49/49 PASS** |
| `99999` | `1 - 1` | `6,869` | `164,897` | `69,478` / `69,408` | `22,892,182` | `42cbe609826aff54...` | **49/49 PASS** |
| `1234567` | `2 - 1` | `6,769` | `162,496` | `68,873` / `67,855` | `22,438,239` | `ba4a5826698bace0...` | **49/49 PASS** |
| `1000000007` | `4 - 5` | `7,039` | `168,978` | `70,162` / `69,175` | `23,406,579` | `a9b5f9dfa1d70000...` | **49/49 PASS** |
| `2147483647` | `1 - 3` | `6,939` | `166,582` | `69,443` / `69,718` | `23,050,372` | `d2f8676099acccad...` | **49/49 PASS** |

- **Result:** **`10/10` PASS** (`980/980` artifacts byte-for-byte identical), **`10/10` distinct `match.rcg` hashes** (non-degenerate simulation across the full 31-bit seed range `[0, 2147483647]`).

---

## 3. Adversarial Stress Invariance Suite (`8/8` PASS vs. Clean `D1`)

Each stressed run was compared byte-for-byte across all 49 artifacts AND `commit_diag.jsonl` against the clean `D1` baseline for the same seed (running minutes later to also verify wall-clock invariance):

| Stress Case | Seed | Perturbation | Socket Polls (`Clean -> Stressed`) | `commit_diag.jsonl` | Parity vs. Clean `D1` |
|---|---:|---|---:|---|---|
| `extra_empty_polls` | `42` | `LISAN_EXTRA_POLLS=5` (~27k extra empty polls) | `70,012 -> 97,638` | Identical | **49/49 PASS** |
| `flipped_arrival_order` | `42` | Interleaved `R/L` admission, `RC` before `LC`, alternating 8 ms team flip every round | `70,012 -> 960,163` | Identical | **49/49 PASS** |
| `delayed_clients` | `42` | 25–40 ms injected latency on `L03`, `R09`, `LC` every 5th round | `70,012 -> 969,127` | Identical | **49/49 PASS** |
| `cpu_contention` | `42` | 16 competing busy CPU stress workers | `70,012 -> 72,613` | Identical | **49/49 PASS** |
| `extra_empty_polls` | `2026` | `LISAN_EXTRA_POLLS=5` | `68,471 -> 96,635` | Identical | **49/49 PASS** |
| `flipped_arrival_order` | `2026` | Interleaved `R/L` admission, `RC` before `LC`, alternating 8 ms team flip every round | `68,471 -> 957,198` | Identical | **49/49 PASS** |
| `delayed_clients` | `2026` | 25–40 ms injected latency on `L03`, `R09`, `LC` every 5th round | `68,471 -> 958,579` | Identical | **49/49 PASS** |
| `cpu_contention` | `2026` | 16 competing busy CPU stress workers | `68,471 -> 70,964` | Identical | **49/49 PASS** |

---

## 4. Fail-Closed Negative Tests (`6/6` PASS)

| Negative Test | Expected | Actual Exit Code | Result |
|---|---|---:|---|
| `invalid_seed_-1` | Reject out-of-range seed `< 0` | `2` | **PASS** |
| `invalid_seed_2147483648` | Reject out-of-range seed `> INT_MAX` | `2` | **PASS** |
| `missing_player_L07` | Abort on missing/stalled player (`watchdog=3000ms`) | `1` | **PASS** |
| `missing_coach_RC` | Abort on missing/stalled online coach (`watchdog=3000ms`) | `1` | **PASS** |
| `forbidden_fullstate_l` | Reject `server::fullstate_l=true` fail-closed | `1` | **PASS** |
| `forbidden_offline_trainer` | Reject `server::coach=true` fail-closed | `1` | **PASS** |

---

## 5. Experimental Findings & Root Causes Resolved

Auditing the pinned upstream trees and executing live multi-seed + adversarial stress comparisons uncovered and eliminated **six** concrete sources of nondeterminism while preserving unmodified stock `helios-base` (`sample_player` & `sample_coach`) and `librcsc` binaries:

1. **Unregistered `random_seed` & wall-clock fallbacks (`serverparam.cpp`, `stadium.cpp`, `heteroplayer.cpp`):** `server::random_seed` registration was commented out upstream, forcing `std::time(0)` fallback. Fixed in `0002` by registering `random_seed` and E1 options at param version `1000` (invisible to v18 clients and ULG6 `999`) and forbidding `std::time(0)` / `std::random_device` fallbacks.
2. **ULG6 `(result YYYYMMDDHHMM ...)` wall-clock rollover (`logger.cpp:569`, `stadium.cpp:180`):** Discovered when stress runs executed minutes after clean `D1` matched 48/48 agent streams and 23,468,639 bytes of `match.rcg`, differing only on the final `(msg 6000 1 "(result ...)")` minute timestamp. Fixed in `0002` by pinning `M_start_time = 0` (`197001010000` UTC) in `deterministic_mode`.
3. **Heap-pointer-ordered audio & substitution maps (`audio.h:381`, `coach.cpp:1652`):** `AudioSenderPlayerv8::M_player_msgs` (`std::multimap<const Player*, char*>`) is sampled via `irand(msgs.size())`, making teammate `hear` selection depend on raw heap pointer addresses (ASLR). Fixed in `0003` with canonical `(side, unum)` comparators.
4. **Startup tick race & connection-order `sendPlayerClangVer()` (`synctimer.cpp`, `stadium.cpp`, `initsenderonlinecoach.cpp:72`):** Upstream ticked `SyncTimer` before clients finished connecting and emitted `(clang (ver ...))` to online coaches in `M_remote_players` connection order. Fixed in `0004` via the pre-tick 24-agent admission/setup barrier, container canonicalization, and canonical `stadium().players()` iteration in `sendPlayerClangVer()`.
5. **Poll-count RNG/order mutation & arrival-order command execution (`stadium.cpp:2470-2581,2946`):** Upstream shuffled `M_remote_players` and `M_remote_online_coaches` using `DefaultRNG` on every socket poll (including empty polls) and executed commands immediately on arrival. Fixed in `0004` via poll-isolated raw UDP intake queues (`RemoteClient::recvRaw`) and a single canonical seeded-shuffle commit once all 24 `(done)` markers arrive.
6. **`time_up` / `time_over` double-`(bye)` shutdown race & `CoachAgent::handleTimeout()` (`referee.cpp:524`, `player_agent.cpp:1878`, `coach_agent.cpp:726`):** Sending `"time_over"` immediately after `"time_up"` raced with `PlayerAgent::handleMessage()` packet coalescing (producing 1 vs. 2 `(bye)` datagrams); fixed in `0004` by draining all 24 `(bye)` packets immediately after `sendRefereeAudio("time_up")`. On the online coach, `CoachAgent::handleTimeout()` lacks a `synchMode()` guard; setting `interval_msec : 5000` and `server_wait_seconds : 60` in `coach_d_e1.conf` eliminates premature wall-clock timeout decisions without modifying the `sample_coach` binary.

---

## 6. Reproducing This Verification

```sh
# Single-seed D1 == D2 comparison (all 49 mandatory artifacts + commit_diag.jsonl)
python3 parity.py \
  --reference ./run-docker \
  --manifest scenarios/e1_d_reference.json \
  --seed 42 \
  --out /tmp/d_seed42

# Full 10-seed matrix + 8 adversarial stress tests + 6 fail-closed negative tests
python3 scripts/verify_d_determinism.py \
  --manifest scenarios/e1_d_reference.json \
  --seeds 0 1 7 42 1337 2026 99999 1234567 1000000007 2147483647 \
  --stress-seeds 42 2026 \
  --jobs 5 \
  --out /tmp/d_matrix
```

