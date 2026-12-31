# Phase 0 Report — Empty-Poll Experiment Reproduction

Reproduction of the 90-invocation empty-poll experiment from [`docs/SPEC.md`](../SPEC.md) Appendix against pinned `rcsoccersim/rcssserver` commit `ce870013f2c6b31b9e93774abb2822c2f346c287` using [`scripts/reproduce_empty_poll.sh`](../../scripts/reproduce_empty_poll.sh).

## Verified Environments

1. **`x86_64` (Ubuntu 24.04 LTS):**
   - **CPU / Kernel:** Intel Core i9-14900K, Kernel `7.0.0-56-generic`
   - **Compiler:** `g++ (Ubuntu 13.3.0-6ubuntu2~24.04) 13.3.0`
   - **Flags:** `-std=c++17 -fno-fast-math -ffp-contract=off`
2. **`aarch64` (Ubuntu 24.04 LTS devcontainer):**
   - **Kernel:** `6.19.14-400.asahi.fc42.aarch64+16k`
   - **Compiler:** `g++ (Ubuntu 13.3.0-6ubuntu2~24.04) 13.3.0`
   - **Flags:** `-std=c++17 -fno-fast-math -ffp-contract=off`

- **Upstream Commit:** `ce870013f2c6b31b9e93774abb2822c2f346c287` (`git diff --exit-code HEAD -- src/random.h src/stadium.cpp` verified clean on both architectures)

## Observed Table (90 Fresh Invocations per Architecture: 9 Rows × 10 `cmp`-Verified Repetitions)

| Seed | Empty Polls | First Client Index | Next `drand(-0.1, 0.1)` Draw | Intra-Row `cmp` (`x86_64` & `aarch64`) |
|---:|---:|---:|---:|---|
| 1 | 0 | 0 | `0.09943696164605312` | Byte-identical (10/10 on both) |
| 1 | 1 | 9 | `-0.06274795772523709` | Byte-identical (10/10 on both) |
| 1 | 2 | 19 | `0.004909632573147277` | Byte-identical (10/10 on both) |
| 42 | 0 | 0 | `0.0593085968575692` | Byte-identical (10/10 on both) |
| 42 | 1 | 1 | `-0.08838327778037755` | Byte-identical (10/10 on both) |
| 42 | 2 | 14 | `0.04439975432911467` | Byte-identical (10/10 on both) |
| 2026 | 0 | 0 | `0.05332180886619473` | Byte-identical (10/10 on both) |
| 2026 | 1 | 18 | `-0.06037178278798903` | Byte-identical (10/10 on both) |
| 2026 | 2 | 3 | `0.03557303470546852` | Byte-identical (10/10 on both) |

## Conclusion

- All 90 invocations on both `x86_64` and `aarch64` match the reference table in [`docs/SPEC.md`](../SPEC.md) §2.2 digit-for-digit.
- Every additional empty `recv_from_clients()` poll mutates both the persistent client iteration order and the subsequent `DefaultRNG` physics draw across all three seeds, confirming the poll-isolation requirement targeted in Phase 1.
