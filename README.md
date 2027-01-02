<p align="center">
  <img src="docs/assets/logo.png" alt="LisanAlGaib logo" width="180" />
</p>

# LisanAlGaib

LisanAlGaib runs a RoboCup 2D soccer match in a single C++20 process. The engine implements the simulation behavior of `rcssserver` and runs two HELIOS Base teams, each with 11 players and an online coach.

[Resumable sessions and the match pool](battlefield/README.md#resuming-a-match) let one process advance independent matches in parallel. See the [E1 performance measurements](docs/BENCHMARK.md).

The expected results come from independent matches played over UDP with a deterministically patched `rcssserver` and separate HELIOS Base processes. The C++ tests play the same matches from seed and compare the game log and every agent’s inputs and commands byte for byte.

| Directory | What it contains |
| --- | --- |
| [battlefield/](battlefield/README.md) | Embedded engine, modified HELIOS Base and librcsc code, CMake targets and C++ tests |
| [reference/](reference/README.md) | Docker build, original client executables built from pinned sources, Python capture and comparison tools, and instructions for updating upstream versions |
| [snapshots/](snapshots/README.md) | Frozen results for ten seeds, with configuration, provenance and checksums |

## Build and test

Use the [development container](.devcontainer/devcontainer.json) or a Linux x86-64 or ARM64 environment with the [build prerequisites](battlefield/README.md#build). From the repository root, run the following commands to build and test against the checked-in snapshots. These tests run without Docker.

```sh
cd battlefield
cmake --preset e1-test
cmake --build --preset e1-test
ctest --preset e1-test
```

On ARM64 use `e1-arm64-test` instead of `e1-test` in all three commands.

To verify a single snapshot without compiling the engine, run this from the repository root with Python 3.

```sh
python3 reference/parity.py --reference-snapshot snapshots/e1-d-reference-phase1 --seed 42
```

For live verification, see [reproducing the reference](reference/README.md#reproduce-the-frozen-matches). For changes to upstream code, see the [port workflow](battlefield/ports/README.md), [patch ledger](docs/PATCH_LEDGER.md) and [state inventory](docs/STATE_INVENTORY.md).

Python bindings and reinforcement learning integration are future work. The current Python tools capture and verify matches.
