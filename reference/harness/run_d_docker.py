"""Host-side Docker launcher for Deterministic Distributed Reference (D)."""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

from harness.manifest import load_manifest

_PASSTHROUGH_ENV_VARS = (
    "LISAN_EXTRA_POLLS",
    "LISAN_STRESS_DELAY_PROFILE",
    "LISAN_CPU_STRESS_WORKERS",
    "LISAN_SKIP_AGENT",
    "LISAN_SERVER_EXTRA_ARG",
    "LISAN_WATCHDOG_MS",
    "LISAN_OOB_PROBE",
    "MATCH_WATCHDOG_SEC",
)


def _verify_local_docker_digest(image_tag: str, expected_digest: str) -> None:
    if expected_digest.startswith("PENDING_"):
        raise RuntimeError(
            f"Manifest docker.image_digest is unpinned ({expected_digest!r}). "
            f"Build image {image_tag!r} on its target architecture and pin its sha256 digest first."
        )
    res = subprocess.run(
        ["docker", "image", "inspect", "--format", "{{.Id}}", image_tag],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        raise RuntimeError(f"Docker image {image_tag!r} not found locally: {res.stderr.strip()}")
    actual_digest = res.stdout.strip()
    if actual_digest != expected_digest:
        raise RuntimeError(
            f"Docker image digest mismatch for {image_tag!r}: "
            f"local={actual_digest!r} != manifest={expected_digest!r}"
        )


def main() -> int:
    seed = os.environ.get("SEED")
    output_dir = os.environ.get("OUTPUT_DIR")
    diagnostics_dir = os.environ.get("DIAGNOSTICS_DIR")
    manifest_path = os.environ.get("MANIFEST_PATH")
    run_id = os.environ.get("LISAN_RUN_ID", "manual-d-run")

    if not seed or not output_dir or not diagnostics_dir or not manifest_path:
        print(
            "ERROR: SEED, OUTPUT_DIR, DIAGNOSTICS_DIR, and MANIFEST_PATH environment variables are required.",
            file=sys.stderr,
        )
        return 2

    out_path = Path(output_dir).resolve()
    diag_path = Path(diagnostics_dir).resolve()
    man_path = Path(manifest_path).resolve()

    if not out_path.is_dir() or any(out_path.iterdir()):
        print(f"ERROR: OUTPUT_DIR must be an existing empty directory: {out_path}", file=sys.stderr)
        return 2

    manifest = load_manifest(man_path)
    if manifest["runtime_kind"] != "D":
        print(
            f"ERROR: run-docker requires runtime_kind=='D', got {manifest['runtime_kind']!r}",
            file=sys.stderr,
        )
        return 2

    image_tag = manifest["docker"]["image_tag"]
    expected_digest = manifest["docker"]["image_digest"]
    try:
        _verify_local_docker_digest(image_tag, expected_digest)
    except RuntimeError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2

    cmd = [
        "docker",
        "run",
        "--rm",
        "--network=none",
        "--label",
        f"lisan.run_id={run_id}",
        "-e",
        f"SEED={seed}",
        "-e",
        "OUTPUT_DIR=/run/lisan/artifacts",
        "-e",
        "DIAGNOSTICS_DIR=/run/lisan/diagnostics",
        "-e",
        "MANIFEST_PATH=/run/lisan/manifest.ro.json",
        "-e",
        f"HOST_UID={os.getuid()}",
        "-e",
        f"HOST_GID={os.getgid()}",
    ]
    for var in _PASSTHROUGH_ENV_VARS:
        if var in os.environ:
            cmd.extend(["-e", f"{var}={os.environ[var]}"])

    cmd.extend(
        [
            "-v",
            f"{man_path}:/run/lisan/manifest.ro.json:ro",
            "-v",
            f"{out_path}:/run/lisan/artifacts:rw",
            "-v",
            f"{diag_path}:/run/lisan/diagnostics:rw",
            image_tag,
        ]
    )
    res = subprocess.run(cmd, check=False)
    return res.returncode


if __name__ == "__main__":
    raise SystemExit(main())
