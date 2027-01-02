# Distributed reference

This is the independent source of [snapshot data](../snapshots/README.md). A Docker container runs the patched `rcssserver` and 24 separate HELIOS Base clients. The [scenario manifest](scenarios/e1_d_reference.json) pins the image, upstream revisions, patch hashes, configuration, formation data, toolchain and roster. The embedded engine takes no part in generating expected results.

Run these examples from the repository root. Use Linux x86-64, Python 3.10+ with the standard library, and a local Docker daemon with BuildKit. The daemon must be able to bind-mount the working directory. The original ten-seed verification matrix used about 11 GB. Allow extra space for the Docker build and temporary extraction.

## Reproduce the frozen matches

The original profile is `E1-D-reference-phase1`. The launcher compares Docker’s local image ID (`.Id`) against `docker.image_digest` in the manifest before starting a match. The image itself is external to Git.

```sh
docker image inspect --format '{{.Id}}' lisan-al-gaib/d-reference:phase1
```

The expected ID is `sha256:675b1cd921dddd3563dacd97be03225bdb27a1ace1bf74521cc19f4700facea3`. If the image is missing, load an archived copy with `docker image load -i reference-image.tar` and check the ID again. If only source is available, follow [building a new image](#build-a-new-image) and use a separate manifest. The [offline checks](../snapshots/README.md#verify-the-archives) work without either image.

### Check one seed

```sh
set -e
work=$(mktemp -d)
python3 reference/parity.py --reference reference/run-docker \
  --seed 42 --out "$work/pair"
```

The comparator runs two independent matches and writes `$work/pair/parity_report.json`. Each run has an `artifacts/` directory for comparison and a `diagnostics/` directory for the raw UDP capture, manifest, completion report, build metadata, round records and logs.

To compare those saved runs again without launching Docker, use the same shell.

```sh
python3 reference/parity.py --compare-dirs "$work/pair/runs/ref1" "$work/pair/runs/ref2" --seed 42
```

### Verify and freeze all ten seeds

```sh
set -e
work=$(mktemp -d)
manifest=reference/scenarios/e1_d_reference.json
python3 reference/scripts/verify_d_determinism.py \
  --manifest "$manifest" --out "$work/matrix" --jobs 4
python3 reference/scripts/freeze_snapshots.py \
  --manifest "$manifest" --from-matrix "$work/matrix" \
  --out "$work/frozen" --jobs 4
diff -qr snapshots/e1-d-reference-phase1 "$work/frozen"
```

Keep the matrix until verification finishes. Both scripts refuse to replace an existing output directory. Reduce `--jobs` if resources are limited.

The original verification recorded ten matching pairs with ten distinct game logs. Eight stress runs on seeds 42 and 2026 matched their corresponding clean runs under extra empty polls, changed arrival order, delayed clients and CPU contention. The six negative tests rejected two invalid seeds, a missing player, a missing coach, fullstate and an offline trainer. Check `d_verification_summary.json` for `all_passed` and the individual results before freezing.

The freezer rechecks each pair, packages one copy, compares build provenance across seeds and verifies the resulting archives. A successful `diff` produces no output. For a quick one-seed capture without the stress and negative tests, use `python3 reference/scripts/freeze_snapshots.py --run-docker --seeds 42 --out "$work/one"`. Compare its `seed_42/` directory with the corresponding frozen directory.

## How the reference works

1. [The launcher](harness/run_d_docker.py) mounts a read-only manifest and separate output directories. [The entrypoint](entrypoint.py) checks the environment, binaries’ build metadata, the three [overlays](scenarios/overlays/) and 13 formation hashes. Each agent gets a private work directory and a separate unprivileged UID.
2. The server accepts a seed from 0 through 2147483647. The player-type generator inherits that seed. All 22 players and both online coaches register before the first simulation tick.
3. The [UDP proxy](harness/udp_capture.py) records protocol v18 messages in both directions. Players communicate with the server on port 6000 and online coaches on 6002. Legal speech, pointing, hearing and coaching are part of the match. Fullstate, trainer, monitor and cross-role traffic are forbidden.
4. Polling queues incoming datagrams without consuming simulation randomness. After all agents send `done`, the server shuffles the canonical player roster once, preserves command order within each client and commits coaches in side order. A watchdog can abort an incomplete round. The [patch ledger](../docs/PATCH_LEDGER.md) explains the other determinism fixes.
5. The server drains shutdown messages and closes the original uncompressed ULG6 log. The harness checks the roster, effective seeds, command accounting, normal termination at cycle 6000 and process exits. It validates the log and [decodes captured traffic](harness/protocol_decoder.py) into [Trace v1](../docs/TRACE_V1_SCHEMA.md).
6. [The comparator](harness/comparator.py) checks the 49 mandatory files and compares round diagnostics separately. On failure, preserve both run directories. Inspect the earliest differing event, then trace the cause through initialization, sensors, decisions, command order, RNG, physics and logging.

## Build a new image

Use a distinct tag even when rebuilding the same source. The [Dockerfile](Dockerfile) uses the repository root as its build context. It enables the vcpkg `legacy-ports-check` feature to install the standalone server alongside the clients.

```sh
set -e
work=$(mktemp -d)
profile=E1-D-reference-r2
image=lisan-al-gaib/d-reference:r2
docker build -f reference/Dockerfile --build-arg REFERENCE_PROFILE="$profile" -t "$image" .
docker image inspect --format '{{.Id}}' "$image"
docker run --rm --network=none --entrypoint cat "$image" \
  /opt/lisan/d/build-metadata.json > "$work/build-metadata.json"
```

Review `$work/build-metadata.json` against the [frozen provenance](../snapshots/e1-d-reference-phase1/build_provenance.json). If the source pins, toolchain and configuration are unchanged, continue in the same shell to create a temporary manifest for the new image. For an upstream upgrade, follow [the update procedure](#update-upstream-versions) instead.

```sh
python3 - "$work" "$image" <<'PY'
import json
import pathlib
import subprocess
import sys

work = pathlib.Path(sys.argv[1])
image = sys.argv[2]
manifest = json.loads(pathlib.Path("reference/scenarios/e1_d_reference.json").read_text())
metadata = json.loads((work / "build-metadata.json").read_text())
manifest["profile"] = metadata["profile"]
manifest["docker"]["image_tag"] = image
manifest["docker"]["image_digest"] = subprocess.check_output(
    ["docker", "image", "inspect", "--format", "{{.Id}}", image], text=True
).strip()
(work / "candidate.json").write_text(json.dumps(manifest, indent=2) + "\n")
PY
python3 reference/parity.py --reference-snapshot snapshots/e1-d-reference-phase1 \
  --embedded reference/run-docker --embedded-manifest "$work/candidate.json" \
  --seed 42 --out "$work/compare"
```

Here `--embedded` names the candidate runner. It runs the rebuilt Docker image twice, compares both runs, then compares the first run with frozen seed 42. The comparator requires matching scenario settings. For all ten seeds, use the matrix and freeze commands with the candidate manifest and [compare the uncompressed artifacts](../snapshots/README.md#compare-a-rebuild).

## Update upstream versions

1. Follow the [port workflow](../battlefield/ports/README.md) for each changed source. Review the vendored player and world-model changes separately. Inspect server, client and log-format changes for effects on the embedded implementation.
2. Choose a unique profile name and image tag. Update any changed version checks, formation allowlist, base image or toolchain settings in the Dockerfile. Put changed overlays under new names in `reference/scenarios/overlays/` before building the image.
3. Build and inspect the image as above. Create a separate manifest in `reference/scenarios/`. Record exact source commits, server ref, vcpkg version, patches and hashes, image ID, base digest, compiler, standard library, architecture, triplet, floating-point settings, formation hashes and overlay hashes. Verify against [the schema](scenarios/manifest.schema.json) and build metadata. Update the scenario or schedule identifier when its semantics change.
4. Use `scenarios/overlays/...` paths relative to `reference/` and `battlefield/ports/...` paths relative to the repository root. The image uses the same overlay paths under its app directory. Preserve the original profile and its inputs.
5. Run the full verification and freezing commands with `manifest` set to the new file. A different manifest will make the final directory diff report differences. Review the metadata and [compare the match files](../snapshots/README.md#compare-a-rebuild) separately. Publish the verified output under a new `snapshots/<profile-slug>/` directory. Keep earlier profiles intact.
6. When adopting it in the engine, explicitly review the CMake snapshot path, fixture profile, seed list, overlay names, round counts, log hashes and embedded defaults. Update the [state inventory](../docs/STATE_INVENTORY.md) and tests for intentional changes. Run both test suites before accepting the new baseline.

## Harness tests

```sh
python3 -m unittest discover -s reference/tests -t reference
```

The [historical baseline fixtures](tests/fixtures/scenarios/) exercise manifest and comparator validation only. The live runner defaults to the deterministic scenario. The built-in C++ engine uses [Catch2](../battlefield/README.md#testing) directly.

The ARM64 U fixture pins the local image ID of a Linux ARM64 rebuild from commit `9e69481`. That revision contains the matching U Dockerfile, build-only patches, overlays and formation hashes. To produce a candidate under a new tag, use `git archive 9e69481 | docker buildx build --load --platform linux/arm64 --provenance=false --build-arg VCPKG_MAX_CONCURRENCY=1 -f docker/u-baseline/Dockerfile -t lisan-al-gaib/u-baseline:arm64-candidate -`. A fresh build can have a different ID. Verify the candidate with that revision’s runtime and formation checks before using it. The D reference and frozen snapshots have independent provenance.
