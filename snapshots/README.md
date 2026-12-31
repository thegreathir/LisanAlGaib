# Frozen match snapshots

[`e1-d-reference-phase1/`](e1-d-reference-phase1/) is the ground truth for the [C++ tests](../battlefield/README.md#testing). It holds ten regulation matches between HELIOS_L and HELIOS_R, each ending at cycle 6000. The [distributed reference](../reference/README.md) played every seed twice using a deterministically patched server and independent HELIOS Base players and coaches.

The [index](e1-d-reference-phase1/index.json) lists seeds `0`, `1`, `7`, `42`, `1337`, `2026`, `99999`, `1234567`, `1000000007` and `2147483647`. It records each score, round count, archive size and digest. Stopped cycles can give a match more decision rounds than simulation cycles. For example, [seed 42](e1-d-reference-phase1/seed_42/) ended 4–5 after 7,069 rounds.

## Contents

The [manifest](e1-d-reference-phase1/manifest.json) is a byte-for-byte copy of the [reference scenario](../reference/scenarios/e1_d_reference.json). It identifies the image, source revisions, patches, formation hashes and match settings. [configs/](e1-d-reference-phase1/configs/) holds the three overlays. [build_provenance.json](e1-d-reference-phase1/build_provenance.json) records the binaries, toolchain and dependencies.

Each `seed_<N>/` directory contains the following files.

| File | Contents |
| --- | --- |
| `match.rcg.xz` | Original uncompressed ULG6 game log, stored with xz compression |
| `obs.tar.xz` | 24 [Trace v1](../docs/TRACE_V1_SCHEMA.md) observation streams, one per player and online coach |
| `cmd.tar.xz` | 24 corresponding command streams |
| `commit_diag.jsonl.xz` | Per-round cycle, stoppage, play mode, player permutation, RNG checkpoints and datagram counts |
| `completion_report.json` | Match summary including effective seeds, roster, exit status and validation results |
| `artifacts.sha256` | Hashes of all 49 uncompressed match files plus the canonical round diagnostic |
| `checksums.sha256` | Hashes of the other six files as stored on disk |

The 49 required files are `match.rcg` and one `.obs` and `.cmd` pair for each of `L01`–`L11`, `R01`–`R11`, `LC` and `RC`. All bytes and event order are significant. The freezer removes poll counts from round diagnostics, elapsed time and total polls from the summary, and transient load addresses from build metadata. It preserves the match files exactly. Raw timestamped UDP captures stay in the live run diagnostics.

## Verify the archives

Run these commands from the repository root. Check every stored seed file with GNU coreutils, then decompress and validate one complete match with Python.

```sh
set -e
profile=snapshots/e1-d-reference-phase1
for seed in "$profile"/seed_*; do
  (cd "$seed" && sha256sum --quiet -c checksums.sha256)
done
python3 reference/parity.py --reference-snapshot "$profile" --seed 42
```

For a deep check of the entire profile, including the index and all extracted artifacts, run the following command.

```sh
PYTHONPATH=reference python3 - <<'PY'
from pathlib import Path
from harness.snapshots import verify_snapshot_profile

print(verify_snapshot_profile(Path("snapshots/e1-d-reference-phase1"), deep=True))
PY
```

To inspect the game log with an external viewer, extract it outside the profile.

```sh
work=$(mktemp -d)
xz -dc snapshots/e1-d-reference-phase1/seed_42/match.rcg.xz > "$work/match.rcg"
```

The [Python loader](../reference/harness/snapshots.py) also supports partial extraction with `extract_snapshot_seed` and the component names `rcg`, `obs`, `cmd` and `commit_diag`.

## Compare a rebuild

Use the [reference workflow](../reference/README.md#reproduce-the-frozen-matches) to produce and verify a fresh candidate under `$work/frozen`. For a rebuild with a different image ID, compare the uncompressed outputs independently of profile metadata.

```sh
set -e
for seed in snapshots/e1-d-reference-phase1/seed_*; do
  cmp "$seed/artifacts.sha256" "$work/frozen/${seed##*/}/artifacts.sha256"
done
```

The checksum comparison assumes both profiles passed deep verification. For a different hash, extract both versions and inspect the first differing bytes and corresponding event. Keep the run diagnostics for diagnosis.

**Never overwrite a frozen profile to clear a failing test.** An intentional [upstream change](../reference/README.md#update-upstream-versions) gets its own manifest, independent repeatability check and new profile directory. Review the differences before switching test expectations.
