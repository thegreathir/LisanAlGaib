# Frozen Profile E1 Snapshots (`snapshots/`)

Immutable, byte-verified ground-truth snapshots generated from frozen **Runtime D** (`E1-D-reference-phase1`) for unit-testing and regression-testing the embedded single-process, multithreaded C++20 library (`battlefield/`, `namespace lisan_al_gaib`) across **Phases 2–5** (`D-isolated → Q → T → Python`) without spinning up Docker on every test run.

---

## Directory Layout

```text
snapshots/
├── README.md                                  # This file
└── e1-d-reference-phase1/                     # Scoped to frozen profile E1-D-reference-phase1
    ├── index.json                             # Master registry: profile, manifest SHA-256, all 10 seeds & hashes
    ├── manifest.json                          # Exact frozen copy of scenarios/e1_d_reference.json
    ├── build_provenance.json                  # Pinned binary SHA-256s, Docker digest, toolchain & vcpkg packages
    ├── configs/                               # Frozen read-only match overlays (SHA-256 verified vs manifest.json)
    │   ├── server_d_e1.conf
    │   ├── player_d_e1.conf
    │   └── coach_d_e1.conf
    └── seed_<N>/                              # 10 seeds: 0, 1, 7, 42, 1337, 2026, 99999, 1234567, 1000000007, 2147483647
        ├── completion_report.json             # Canonicalized match summary (wall-clock & poll counts stripped)
        ├── checksums.sha256                   # sha256sum -c for committed files in seed_<N>/
        ├── artifacts.sha256                   # sha256sum -c for all 49 uncompressed artifacts + commit_diag.jsonl
        ├── match.rcg.xz                       # Compressed ULG6 game log (~3.2 MB; ~23 MB raw)
        ├── cmd.tar.xz                         # Compressed 24 Trace v1 .cmd streams: L01..L11, R01..R11, LC, RC
        ├── obs.tar.xz                         # Compressed 24 Trace v1 .obs streams: L01..L11, R01..R11, LC, RC
        └── commit_diag.jsonl.xz               # Compressed canonical poll-free round schedule & RNG checkpoints
```

### What Is Included and Why

- **Inputs (`manifest.json` + `configs/` + `build_provenance.json`):** Pin the exact upstream commits, reviewed `D-reference` patches (`0002`–`0004`), FP/compiler settings, team/roster rules, overlay configs, and cryptographic SHA-256 hashes of all 13 `formations-dt/*.conf` files (never duplicating `formations-dt` files in the repo).
- **`match.rcg.xz` (game log):** Uncompressed ULG6 game log bytes verifying exact server physics, referee rules, heteroplayer types, scores, and original ULG6 logger serialization across all 6,000 cycles.
- **`cmd.tar.xz` (24 Trace v1 `.cmd` streams):** S-expression-free binary typed streams of every command submitted by `L01..L11`, `R01..R11`, `LC`, and `RC`.
- **`obs.tar.xz` (24 Trace v1 `.obs` streams):** S-expression-free binary typed streams of every observation delivered to `L01..L11`, `R01..R11`, `LC`, and `RC` — required by Profile E1's 49-artifact contract and essential in Phase 4 (**T**) for testing wire-rounding fidelity and isolated HELIOS agent (`obs → cmd`) unit tests.
- **`commit_diag.jsonl.xz` (schedule & RNG checkpoints):** Poll-independent per-round `(round, cycle, stopped, playmode, rng_before, rng_after, perm, dgrams)` stream enabling exact-round localization of any embedded scheduler or RNG mismatch.
- **Excluded:** `raw_udp.bin` is excluded (~1.85 GB raw / ~300 MB compressed across 10 seeds, host-timestamped, unused by final Runtime **T**); regenerate any seed's raw UDP capture on demand in ~40 s with `./run-docker` during Phase 3 (**Q**) debugging.

---

## Using Snapshots in Unit Tests

### 1. Compare an Embedded Candidate Runner (`parity.py`)

```sh
python3 parity.py \
  --reference-snapshot snapshots/e1-d-reference-phase1 \
  --embedded ./run-embedded \
  --seed 42 \
  --out results/embedded_seed42
```

Validate a single frozen snapshot seed standalone:

```sh
python3 parity.py \
  --reference-snapshot snapshots/e1-d-reference-phase1 \
  --seed 42
```

### 2. Python / CTest Lazy Component Extraction (`harness.snapshots`)

Unit tests can extract only the components they need (`"rcg"`, `"cmd"`, `"obs"`, `"commit_diag"`) with fail-closed SHA-256 verification:

```python
from pathlib import Path
from harness.snapshots import extract_snapshot_seed

# Fast physics / RNG-only test (~3.5 MB compressed, <0.2s extract)
artifacts_dir, diagnostics_dir = extract_snapshot_seed(
    Path("snapshots/e1-d-reference-phase1"),
    seed=42,
    dest_root=Path("/tmp/test_seed42"),
    components=("rcg", "commit_diag"),
)
```

For C++ tests in `battlefield/tests/` (Phases 2–5), CTest fixtures can invoke a short Python extraction step into `${CMAKE_CURRENT_BINARY_DIR}/test_scratch/seed_42` (or decompress individual `.xz` files via `liblzma`) and compare raw `match.rcg`, `*.obs`, `*.cmd`, and `commit_diag.jsonl` bytes directly.

### 3. On-Disk Integrity Check

```sh
for d in snapshots/e1-d-reference-phase1/seed_*; do
  (cd "$d" && sha256sum -c checksums.sha256)
done
```

---

## Immutability & Regeneration Policy

Snapshots under `snapshots/e1-d-reference-phase1/` are **frozen** — never mutate them to clear a test failure. If Runtime **D** intentionally changes, issue a new profile revision under `snapshots/<new-profile>/` and repeat full `D1 == D2` verification.

To regenerate or verify from scratch against the frozen Docker image:

```sh
python3 scripts/freeze_snapshots.py \
  --run-docker \
  --manifest scenarios/e1_d_reference.json \
  --out /tmp/refrozen_check \
  --jobs 5
```
