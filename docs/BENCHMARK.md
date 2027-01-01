# E1 Benchmarks

## Intel Core i9-14900K single-core baseline (2026-12-31)

Measured closed-loop rollout throughput of the HELIOS agents on the frozen E1 seeds. Raw data: [e1-bench-2026-12-31.csv](assets/e1-bench-2026-12-31.csv).

### Environment

| Item | Value |
|---|---|
| Date (UTC) | 2026-12-31 |
| Git revision | `19fe39ceaea50743f65828bda7b62f2bb082efee` plus the benchmark changes in the commit that adds this report |
| Compiler | GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04) |
| Flags | `-O3 -DNDEBUG -fno-fast-math -ffp-contract=off` (preset `e1-bench`) |
| Catch2 | 3.16.0 |
| OS | Ubuntu 24.04.3 LTS, kernel 7.0.0-56-generic |
| Hardware | Intel Core i9-14900K, 24 cores, 32 logical CPUs, about 91 GiB RAM |
| Pinning | `taskset` to logical CPU 2, one thread, C locale, UTC, round-to-nearest |

Host scheduling and frequency scaling can affect the measurements (the CPU scaling governor reported about 69% of maximum MHz at the time of the check).

### Method

- 10 frozen seeds, 3 measured complete matches each: 30 matches, 180,000 cycles, 208,557 decision rounds.
- Each match has 22 live players and 2 live coaches, with no recorded decisions and no shortened matches.
- Timed region: agent reset, registration, decisions and complete match execution. Excluded: one-time formation loading, kick-table construction, snapshot decompression and artifact serialization.
- Final cycle, score and decision rounds were validated against the frozen snapshots outside the timed region.
- The agent breakdown comes from 10 separate instrumented matches, so profiling overhead does not affect the throughput numbers. Total profiled time was within 0.7% of the uninstrumented total (ratio 1.007).
- Before benchmarking, the optimized `e1-test` suite passed all 27 checks (490 match files byte for byte and 10 round diagnostics). The 35 Python reference tests also passed.

### Per-seed results

| Seed | Score | Decision rounds | Run 1 (s) | Run 2 (s) | Run 3 (s) | Mean (s) | Rounds/s |
|---|---|---|---|---|---|---|---|
| 0 | 3–1 | 6,849 | 17.576 | 17.492 | 17.413 | 17.493 | 391.5 |
| 1 | 5–4 | 6,919 | 17.283 | 17.302 | 17.329 | 17.305 | 399.8 |
| 7 | 2–5 | 6,999 | 17.872 | 17.836 | 17.854 | 17.854 | 392.0 |
| 42 | 4–5 | 7,069 | 17.924 | 17.948 | 17.924 | 17.932 | 394.2 |
| 1337 | 5–3 | 7,078 | 18.331 | 18.406 | 18.367 | 18.368 | 385.3 |
| 2026 | 4–4 | 6,989 | 17.520 | 17.610 | 17.586 | 17.572 | 397.7 |
| 99999 | 1–1 | 6,869 | 17.700 | 17.687 | 17.693 | 17.693 | 388.2 |
| 1234567 | 2–1 | 6,769 | 17.492 | 17.479 | 17.538 | 17.503 | 386.7 |
| 1000000007 | 4–5 | 7,039 | 17.697 | 17.699 | 17.699 | 17.698 | 397.7 |
| 2147483647 | 1–3 | 6,939 | 17.770 | 17.777 | 17.778 | 17.775 | 390.4 |

### Aggregate (30 matches)

| Metric | Value |
|---|---|
| Mean seconds per match | 17.719 |
| Median | 17.698 |
| Standard deviation | 0.285 |
| Minimum / maximum | 17.283 / 18.406 |
| Largest within-seed spread | 0.93% of the seed mean |
| Matches per hour | 203.2 |
| Simulation cycles per second | 338.6 |
| Decision rounds per second | 392.3 |
| Milliseconds per decision round | 2.549 |
| Real-time multiplier (600 s / match time) | 33.9x |
| Decision rounds per day | 33.9 million |

### Time breakdown (instrumented matches)

| Component | Share | Seconds per match | ms per round |
|---|---|---|---|
| Player callbacks | 90.60% | 16.160 | 2.325 |
| Coach callbacks | 0.84% | 0.149 | 0.021 |
| Simulation and runner | 8.56% | 1.527 | 0.220 |

Player decision-making dominates. Optimizing the players would pay off far more than optimizing the simulator.

### Estimated collection time

One environment step is one decision round, so a step covers all 22 players at once. Each step holds 22 player transitions, which is 8,631 player transitions per second (4,316 per second counting 11 players).

| Environment steps | Seconds | Time |
|---|---|---|
| 1 million | 2,549 | 42.5 minutes |
| 10 million | 25,488 | 7.08 hours |
| 100 million | 254,885 | 70.8 hours (2.95 days) |

### Limitations

- This is the current HELIOS rollout baseline on one core. Multicore scaling is not assumed.
- Neural-network inference, Python bindings, reward calculation, replay buffers and gradient updates were not measured.
- Results come from a single host and a single session.

## Apple M1 measurement setup

The Linux ARM64 host has four Firestorm performance cores, four Icestorm efficiency cores and 7.3 GiB RAM. It runs Ubuntu 24.04.3 in a development container on Asahi Linux 6.19.14-400.asahi.fc42.aarch64+16k. The [ARM64 commands](../battlefield/README.md#single-core-benchmark) use GCC 13.3.0, Catch2 3.16.0, Release `-O3 -DNDEBUG -fno-fast-math -ffp-contract=off`, round-to-nearest, C locale and UTC. Single-core runs use CPU 4, a performance core, with the schedutil governor.

The single-core workload and profiling method match the Intel run. Each seed contributes three accepted Catch2 samples and one separate instrumented match. Each match includes reset and registration, and checks cycle, score and round count outside the timer. These are separate hosts, so use the M1 baseline to measure changes on this machine.

The first ARM build diverged at seed 0, cycle 0/99, command 304 for L02. Sequencing the localization draws in the reference order restored exact parity before measurement. All 28 native tests passed, including the 490 files and ten canonical round diagnostics. All 35 Python reference tests passed.

## M1 single-core results before the refactor (2027-01-01)

Revision `d975709` · [Raw samples and profiles](assets/e1-arm64-before-2027-01-01.csv)

| Seed | Score | Rounds | Run 1 (s) | Run 2 (s) | Run 3 (s) | Mean (s) | Rounds/s |
|---|---|---|---|---|---|---|---|
| 0 | 3–1 | 6,849 | 22.541 | 22.556 | 22.507 | 22.535 | 303.93 |
| 1 | 5–4 | 6,919 | 22.343 | 22.366 | 22.368 | 22.359 | 309.45 |
| 7 | 2–5 | 6,999 | 23.160 | 23.326 | 23.107 | 23.198 | 301.71 |
| 42 | 4–5 | 7,069 | 23.492 | 23.530 | 23.488 | 23.503 | 300.77 |
| 1337 | 5–3 | 7,078 | 24.072 | 24.135 | 24.097 | 24.102 | 293.67 |
| 2026 | 4–4 | 6,989 | 23.033 | 23.028 | 23.025 | 23.029 | 303.49 |
| 99999 | 1–1 | 6,869 | 22.940 | 22.908 | 23.031 | 22.960 | 299.18 |
| 1234567 | 2–1 | 6,769 | 22.687 | 22.704 | 22.665 | 22.685 | 298.39 |
| 1000000007 | 4–5 | 7,039 | 22.922 | 22.917 | 22.927 | 22.922 | 307.08 |
| 2147483647 | 1–3 | 6,939 | 23.045 | 23.025 | 23.024 | 23.031 | 301.29 |

The 30 matches completed 208,557 decision rounds in 690.969 seconds, averaging **301.83 rounds/s** and **156.30 matches/hour**. That is 260.50 simulation cycles/s and 3.313 ms per decision round.

| Match duration | Seconds |
|---|---:|
| Mean | 23.032 |
| Median | 23.024 |
| Sample standard deviation | 0.482 |
| Minimum | 22.343 |
| Maximum | 24.135 |

| Instrumented component | Share | Seconds/match | ms/round |
|---|---:|---:|---:|
| Players | 89.95% | 20.818 | 2.995 |
| Coaches | 0.74% | 0.172 | 0.025 |
| Simulation and runner | 9.31% | 2.155 | 0.310 |

At this measured rate, one million decision rounds would take 55.2 minutes, ten million would take 9.20 hours and 100 million would take 3.83 days. These estimates exclude policy inference and training.

## M1 single-core results after the refactor (2027-01-01)

Revision `5ae2a18` · [Raw samples and profiles](assets/e1-arm64-after-2027-01-01.csv)

`MatchRunner::run` now averages **313.65 rounds/s** and **162.42 matches/hour**. Throughput changed by **+3.91%** from the M1 baseline of 301.83 rounds/s. This comparison includes the memory changes. The embedded players now omit an unused archive of full world states and share immutable kick paths, so the difference cannot be attributed solely to the new session API.

| Seed | Score | Rounds | Run 1 (s) | Run 2 (s) | Run 3 (s) | Mean (s) | Rounds/s |
|---|---|---|---|---|---|---|---|
| 0 | 3–1 | 6,849 | 21.800 | 21.815 | 21.800 | 21.805 | 314.11 |
| 1 | 5–4 | 6,919 | 21.601 | 21.733 | 21.600 | 21.645 | 319.67 |
| 7 | 2–5 | 6,999 | 22.370 | 22.371 | 22.375 | 22.372 | 312.85 |
| 42 | 4–5 | 7,069 | 22.424 | 22.436 | 22.438 | 22.433 | 315.12 |
| 1337 | 5–3 | 7,078 | 23.005 | 22.991 | 22.990 | 22.995 | 307.80 |
| 2026 | 4–4 | 6,989 | 21.883 | 21.881 | 21.930 | 21.898 | 319.16 |
| 99999 | 1–1 | 6,869 | 22.132 | 22.136 | 22.193 | 22.153 | 310.06 |
| 1234567 | 2–1 | 6,769 | 21.920 | 21.909 | 21.924 | 21.918 | 308.84 |
| 1000000007 | 4–5 | 7,039 | 22.187 | 22.185 | 22.202 | 22.191 | 317.20 |
| 2147483647 | 1–3 | 6,939 | 22.245 | 22.218 | 22.245 | 22.236 | 312.06 |

The 30 measured matches took 664.937 s in total for 208,557 decision rounds and 180,000 cycles. Mean duration was 22.165 s, median 22.186 s and sample standard deviation 0.373 s. Durations ranged from 21.600 to 23.005 s.

| Instrumented component | Share | Seconds/match | ms/round |
|---|---:|---:|---:|
| Players | 89.68% | 19.939 | 2.868 |
| Coaches | 0.75% | 0.166 | 0.024 |
| Simulation and runner | 9.58% | 2.130 | 0.306 |

At this rate, one million decision rounds would take 53.1 minutes, ten million would take 8.86 hours and 100 million would take 3.69 days.

### Correctness before the post-change measurements

The Release build passed all 31 CTest cases and the reference harness passed all 35 Python tests. The separate [schedule matrix](../battlefield/README.md#extended-verification) played 140 complete matches. Every run matched all 49 mandatory files and the canonical round diagnostics byte for byte. ThreadSanitizer reported no race in the three focused session and pool tests (40 assertions). The full schedule matrix ran without sanitizer instrumentation.

| Mode | Coverage | Matches |
|---|---|---:|
| Standalone | All ten seeds with single steps, chunks of 8, 32 and 128, and deterministic random chunks | 50 |
| Interleaved | Five pairs of seeds with forced handoff to another thread | 10 |
| Parallel | All ten seeds at 1, 2, 4, 8 and 16 workers with 32-round chunks, plus 8 workers with chunks of 1, 128 and complete matches | 80 |
