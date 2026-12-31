# E1 Single-Core Benchmark

Measured closed-loop rollout throughput of the HELIOS agents on the frozen E1 seeds. Raw data: [e1-bench-2026-12-31.csv](assets/e1-bench-2026-12-31.csv).

## Environment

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

## Method

- 10 frozen seeds, 3 measured complete matches each: 30 matches, 180,000 cycles, 208,557 decision rounds.
- Each match has 22 live players and 2 live coaches, with no recorded decisions and no shortened matches.
- Timed region: agent reset, registration, decisions and complete match execution. Excluded: one-time formation loading, kick-table construction, snapshot decompression and artifact serialization.
- Final cycle, score and decision rounds were validated against the frozen snapshots outside the timed region.
- The agent breakdown comes from 10 separate instrumented matches, so profiling overhead does not affect the throughput numbers. Total profiled time was within 0.7% of the uninstrumented total (ratio 1.007).
- Before benchmarking, the optimized `e1-test` suite passed all 27 checks (490 match files byte for byte and 10 round diagnostics). The 35 Python reference tests also passed.

## Per-seed results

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

## Aggregate (30 matches)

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

## Time breakdown (instrumented matches)

| Component | Share | Seconds per match | ms per round |
|---|---|---|---|
| Player callbacks | 90.60% | 16.160 | 2.325 |
| Coach callbacks | 0.84% | 0.149 | 0.021 |
| Simulation and runner | 8.56% | 1.527 | 0.220 |

Player decision-making dominates. Optimizing the players would pay off far more than optimizing the simulator.

## Estimated collection time

One environment step is one decision round, so a step covers all 22 players at once. Each step holds 22 player transitions, which is 8,631 player transitions per second (4,316 per second counting 11 players).

| Environment steps | Seconds | Time |
|---|---|---|
| 1 million | 2,549 | 42.5 minutes |
| 10 million | 25,488 | 7.08 hours |
| 100 million | 254,885 | 70.8 hours (2.95 days) |

## Limitations

- This is the current HELIOS rollout baseline on one core. Multicore scaling is not assumed.
- Neural-network inference, Python bindings, reward calculation, replay buffers and gradient updates were not measured.
- Results come from a single host and a single session.
