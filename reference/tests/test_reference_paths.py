"""Exercise the reference CLI from outside the checkout, without Docker."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import parity
from harness.manifest import load_manifest, verify_runtime_environment


class ReferencePathsTest(unittest.TestCase):
    def test_bundled_inputs_match_frozen_manifest(self) -> None:
        manifest = load_manifest(parity.DEFAULT_MANIFEST)
        self.assertEqual(manifest["runtime_kind"], "D")
        self.assertTrue(os.access(parity.DEFAULT_RUNNER, os.X_OK))
        # Check both path roots without requiring the test host to match the image CPU.
        toolchain = manifest["toolchain"]
        with (
            patch.dict(os.environ, {"LANG": "C", "LC_ALL": "C", "TZ": "UTC"}),
            patch("harness.manifest.platform.machine", return_value=toolchain["target_arch"]),
            patch("harness.manifest.read_cpu_flags", return_value=set(toolchain["required_cpu_flags"])),
        ):
            verify_runtime_environment(manifest, repo_root=parity.REFERENCE_ROOT.parent)

    def test_scripts_refuse_to_replace_existing_output(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "existing"
            dest.mkdir()
            marker = dest / "keep"
            marker.write_text("untouched")
            for script, mode in (
                ("verify_d_determinism.py", "--skip-stress"),
                ("freeze_snapshots.py", "--run-docker"),
            ):
                with self.subTest(script=script):
                    path = parity.REFERENCE_ROOT / "scripts" / script
                    result = subprocess.run(
                        [sys.executable, str(path), mode, "--runner", "unused", "--out", str(dest)],
                        cwd=tmp,
                        capture_output=True,
                        text=True,
                    )
                    self.assertEqual(result.returncode, 2, result.stderr)
                    self.assertIn("Output already exists", result.stderr)
                    self.assertEqual(marker.read_text(), "untouched")
