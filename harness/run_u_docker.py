"""Host-side Docker launcher for Clean Upstream Runtime (U) matching parity.py runner contract."""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

from harness.manifest import load_manifest


def main() -> int:
    seed = os.environ.get("SEED")
    output_dir = os.environ.get("OUTPUT_DIR")
    diagnostics_dir = os.environ.get("DIAGNOSTICS_DIR")
    manifest_path = os.environ.get("MANIFEST_PATH")
    run_id = os.environ.get("LISAN_RUN_ID", "manual-u-run")
    collect_silence = os.environ.get("LISAN_DIAGNOSTIC_COLLECT_SILENCE", "0")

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
    image_tag = manifest["docker"]["image_tag"]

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
        "-e",
        f"LISAN_DIAGNOSTIC_COLLECT_SILENCE={collect_silence}",
        "-v",
        f"{man_path}:/run/lisan/manifest.ro.json:ro",
        "-v",
        f"{out_path}:/run/lisan/artifacts:rw",
        "-v",
        f"{diag_path}:/run/lisan/diagnostics:rw",
        image_tag,
    ]
    res = subprocess.run(cmd, check=False)
    return res.returncode


if __name__ == "__main__":
    raise SystemExit(main())
