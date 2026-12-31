# Trace v1, Comparison Harness & Release Matrix

Operational specification for the E1 parity comparator, capture contract, Trace v1 binary format, failure triage procedure, and release certification matrix (distilled from [`SPEC.md`](SPEC.md) §1 and §6).

> **Status:** Implemented in **Phase 0** ([`parity.py`](../parity.py), [`harness/`](../harness/), [`docs/TRACE_V1_SCHEMA.md`](TRACE_V1_SCHEMA.md), [`tests/harness/`](../tests/harness/)) and extended in **Phase 1** with frozen **D** runner [`run-docker`](../run-docker), `commit_diag.jsonl` permutation/RNG checkpoint verification, proxy jitter hooks, and multi-seed driver [`scripts/verify_d_determinism.py`](../scripts/verify_d_determinism.py).

---

## 1. Runner & Comparator CLI Contract

Target command interface:

```sh
python3 parity.py \
  --reference ./run-docker \
  --embedded ./run-embedded \
  --seed 42 \
  --out results/seed42
```

### Runner Execution Rules

- Each runner receives:
  - `SEED` — single nonnegative integer in `[0, 2147483647]`
  - `OUTPUT_DIR` — existing, empty, absolute directory path
  - Immutable scenario manifest mounted / supplied **read-only**
- Use a fresh root directory per invocation; **deny runners read/write access to other runs' outputs**.
- Execute **independent live matches** (for each case: `D1`, `D2`, `Candidate1`, `Candidate2`). Never replay recorded decisions or synthesize embedded traces from D.
- Verify on every run:
  - Effective simulator seed and heteroplayer seed match `SEED`
  - Exact 24-agent competition roster (`L01`–`L11`, `R01`–`R11`, `LC`, `RC`), distinct team names, goalkeepers, both online coaches (`2`), zero offline trainers/monitors
  - Legal competition protocol traffic only (allow official `rcssserver` player `say`/`pointto`/`ear`/`attentionto`/audio and online coach port-6002 commands; fail-closed on `fullstate`, offline trainer, cross-role/unauthorized commands, server `(error ...)`, and out-of-band file/socket/shared-memory channels)
  - Complete input rounds and command accounting
  - Normal match end condition, cleanly closed ULG6 game log, and exit code 0 for all processes
- On failure: preserve diagnostics and cleanly tear down all child processes and Docker containers.

---

## 2. The 49 Mandatory Artifacts

Every valid run MUST produce exactly these 49 non-empty files inside `OUTPUT_DIR`:

| Artifact | Count | Format & Comparison Rule |
| :--- | ---: | :--- |
| `match.rcg` | 1 | Complete, uncompressed **ULG6** game log bytes (only staging filename changes). Compared **byte-for-byte**. |
| `L01.obs` … `L11.obs`, `R01.obs` … `R11.obs` | 22 | **Trace v1** (`agent_role=PLAYER`) lossless stream of all delivered player inputs in exact arrival/delivery order (init, control, referee/player/coach audio, visual, body). Compared **byte-for-byte**. |
| `L01.cmd` … `L11.cmd`, `R01.cmd` … `R11.cmd` | 22 | **Trace v1** (`agent_role=PLAYER`) lossless stream of all submitted player commands in exact order (init, `say`, `pointto`, `ear`, `attentionto`, view changes, protocol controls, `done`, gameplay commands). Compared **byte-for-byte**. |
| `LC.obs`, `RC.obs` | 2 | **Trace v1** (`agent_role=ONLINE_COACH`) lossless stream of all delivered online coach inputs in exact order (`init ok`, params, `see_global`, heard audio, `clang`, `change_player_type`, `ok`, `think`). Compared **byte-for-byte**. |
| `LC.cmd`, `RC.cmd` | 2 | **Trace v1** (`agent_role=ONLINE_COACH`) lossless stream of all submitted online coach commands in exact order (`init`, `eye`, `ear`, `team_names`, `say`/CLang/freeform, `change_player_type`, `team_graphic`, `look`, `check_ball`, `done`, `bye`). Compared **byte-for-byte**. |

**Required equality checks per seed & scenario:**
- `D1 == D2` (reference repeatability)
- `Candidate1 == Candidate2` (candidate repeatability: `Q1 == Q2` in Phase 3; `T1 == T2` in Phases 4–5)
- `D1 == Candidate1` (cross-runtime equivalence)

**Prohibited shortcuts:** Never strip metadata, sort captured events, regenerate logs, replay decisions, accept equal empty files, treat a hash match as proof of completion, or apply floating-point tolerances.

### Separate Archived Diagnostics (Not Byte-Compared Across Runtimes)

Archive alongside each run (inaccessible to live agents):
- Immutable scenario manifest copy & validated common fields
- Completion report (effective seeds, roster mapping, cycle count, exit status)
- Original raw UDP datagrams (for **D** runs) and sequence accounting
- Diagnostic round commit permutations & RNG checkpoints
- Binary SHA-256 hashes, Docker image digests, and artifact checksums
- Host wall-clock timestamps (strictly excluded from Trace v1 and `match.rcg` comparisons)

---

## 3. Trace v1 Binary Schema Requirements

Checked-in schema specification to be finalized in **Phase 0**:

1. **Stream header:**
   - Fixed magic bytes + schema version (`1`)
   - Agent identity (`side`, `uniform` `1..11` for players / `0` for online coaches, `agent_role`: `0=player`, `1=online_coach`)
   - Stream direction (`obs` vs `cmd`)
2. **Record framing (per event):**
   - Length prefix
   - Zero-based monotonically increasing stream index
   - Signed simulation cycle (with a reserved pre-initialization cycle sentinel)
   - Stopped-cycle count
   - Event phase
   - Message ordinal within phase
   - Event kind enum
   - Field presence bitmap (explicitly preserving missing/optional fields)
   - Ordered typed fields
3. **Encoding rules:**
   - Explicit widths, network byte order (big-endian), explicit string lengths
   - Exact IEEE 754 bit patterns for floating-point values per protocol field (no formatting ambiguity)
   - **Fail closed** on any unknown protocol field or unrecognized event kind until explicitly supported
   - **Zero host timestamps** inside Trace v1 streams
4. **Producers:**
   - **D** produces `.obs` / `.cmd` via an **independent decoder** operating on captured player and online coach boundary traffic.
   - **T** records the **exact typed values** crossing its API boundary (separate from the actor path; disabled during timed training benchmarks).

---

## 4. Failure Triage Procedure

When any comparison fails:

1. Compare full byte lengths and contents, including trailing bytes.
2. Report:
   - Affected artifact filename
   - First zero-based differing byte offset
   - Expected vs actual byte (or EOF)
   - Decoded player, cycle, stopped count, and event phase
3. Locate the **earliest causal mismatch** across all 49 streams using the synchronous schedule.
4. Inspect in strict causal order:
   1. Initialization & heterogeneous player types
   2. Sensor delivery & wire rounding/parsing
   3. `librcsc` perception & `WorldModel`
   4. Policy / HELIOS decision output
   5. Submitted commands & framing
   6. Round commit permutation
   7. Simulation RNG state
   8. Physics / referee update
   9. ULG6 game logger
5. Use replay **only** for local diagnosis. Archive the first divergence seed and add a focused regression test before accepting any fix.

---

## 5. E1 Release Certification Matrix

| Category | Test Suite | Required Result |
| :--- | :--- | :--- |
| **Core 11v11 Parity** | Seeds `1`, `42`, `2026` × both side assignments (`L`/`R`) × two matchups (`HELIOS vs HELIOS`, then `frozen RL vs HELIOS`), with both online coaches (`LC`, `RC`) active | 12 cases × 4 live runs (`D1`, `D2`, `T1`, `T2`) = **48 executions per target execution mode**. Distinct team identities even for identical teams. All 49 files byte-identical. |
| **Execution & Scheduling Invariance** | Serial vs multi-worker runs, fresh vs reused match slots, worker-migrated matches, deliberately delayed clients, injected extra empty polls | Every candidate matches the same frozen **D** scenario; actual worker configuration logged in report. |
| **Information Isolation** | Hold legal protocol input history (including legal `hear` / coach messages) fixed; perturb hidden server truth, unrelated agent private memory, other batch rows, or neighbouring concurrent matches | Target agent's observations, features, masks, and decisions remain bit-identical. |
| **Negative / Fail-Closed** | Inject out-of-band file/socket/shared-memory access, `fullstate`, offline trainer, cross-role/unauthorized command (e.g., player sending coach command or receiving `see_global`), server `error`, missing agent, watchdog timeout, or dropped trace | Explicit rejection and failed run status. |
| **Comparator Tamper Checks** | Mutate 1 byte of `match.rcg`, alter 1 player or coach observation field, truncate a stream, delete 1 `.cmd` file, or mutate a manifest field | Comparator / validator MUST fail and identify the exact corrupted artifact. |
