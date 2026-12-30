"""Immutable scenario manifest loader, validator, and runtime verifier."""

from __future__ import annotations

import ctypes
import hashlib
import json
import os
import platform
from pathlib import Path
from typing import Any

EXPECTED_ROSTER: tuple[str, ...] = tuple(
    [f"L{i:02d}" for i in range(1, 12)] + [f"R{i:02d}" for i in range(1, 12)]
)

VALID_RUNTIME_KINDS = frozenset({"U", "D", "D-isolated", "Q", "T"})
VALID_PATCH_CATEGORIES = frozenset({"build-only", "D-reference", "isolation", "client-profile"})

# Standard IEEE-754 FE_TONEAREST constant on Linux x86-64 (glibc <fenv.h>)
FE_TONEAREST = 0


class ManifestError(ValueError):
    """Raised when a scenario manifest is invalid, mutated, or mismatches runtime state."""


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def canonical_manifest_bytes(manifest: dict[str, Any]) -> bytes:
    """Serialize manifest deterministically for content hashing."""
    return json.dumps(manifest, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("utf-8")


def manifest_sha256(manifest: dict[str, Any]) -> str:
    return hashlib.sha256(canonical_manifest_bytes(manifest)).hexdigest()


def load_manifest(path: Path) -> dict[str, Any]:
    if not path.is_file():
        raise ManifestError(f"Manifest file does not exist: {path}")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise ManifestError(f"Malformed JSON in manifest {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise ManifestError(f"Manifest root must be a JSON object: {path}")
    validate_manifest_structure(data)
    return data


def _require_type(obj: dict[str, Any], key: str, expected_type: type | tuple[type, ...], ctx: str) -> Any:
    if key not in obj:
        raise ManifestError(f"Missing required field '{ctx}{key}'")
    val = obj[key]
    # Note: bool is a subclass of int in Python
    if expected_type is int and isinstance(val, bool):
        raise ManifestError(f"Field '{ctx}{key}' must be integer, got bool")
    if not isinstance(val, expected_type):
        raise ManifestError(f"Field '{ctx}{key}' has invalid type {type(val).__name__}")
    return val


def _is_hex(s: str, length: int) -> bool:
    return isinstance(s, str) and len(s) == length and all(c in "0123456789abcdef" for c in s)


def validate_manifest_structure(manifest: dict[str, Any]) -> None:
    """Strictly validate all required Profile E1 scenario manifest invariants."""
    ver = _require_type(manifest, "manifest_schema_version", int, "")
    if ver != 1:
        raise ManifestError(f"Unsupported manifest_schema_version: {ver} (expected 1)")

    _require_type(manifest, "scenario_id", str, "")
    _require_type(manifest, "profile", str, "")
    runtime_kind = _require_type(manifest, "runtime_kind", str, "")
    if runtime_kind not in VALID_RUNTIME_KINDS:
        raise ManifestError(f"Invalid runtime_kind: {runtime_kind!r}")

    _require_type(manifest, "schedule_version", str, "")
    trace_ver = _require_type(manifest, "trace_schema_version", int, "")
    if trace_ver != 1:
        raise ManifestError(f"Unsupported trace_schema_version: {trace_ver} (expected 1)")

    # Docker section
    docker = _require_type(manifest, "docker", dict, "")
    _require_type(docker, "image_tag", str, "docker.")
    _require_type(docker, "image_digest", str, "docker.")
    base_digest = _require_type(docker, "base_image_digest", str, "docker.")
    if not (base_digest.startswith("sha256:") and _is_hex(base_digest[7:], 64)):
        raise ManifestError(f"Invalid docker.base_image_digest: {base_digest!r}")

    # Sources section
    sources = _require_type(manifest, "sources", dict, "")
    for comp in ("rcssserver", "librcsc", "helios_base"):
        c = _require_type(sources, comp, dict, "sources.")
        _require_type(c, "repo", str, f"sources.{comp}.")
        commit = _require_type(c, "commit", str, f"sources.{comp}.")
        if not _is_hex(commit, 40):
            raise ManifestError(f"Invalid 40-char git SHA in sources.{comp}.commit: {commit!r}")
    _require_type(sources, "vcpkg_version", str, "sources.")
    patches = _require_type(sources, "patches", list, "sources.")
    for idx, p in enumerate(patches):
        if not isinstance(p, dict):
            raise ManifestError(f"sources.patches[{idx}] must be an object")
        _require_type(p, "port", str, f"sources.patches[{idx}].")
        _require_type(p, "path", str, f"sources.patches[{idx}].")
        cat = _require_type(p, "category", str, f"sources.patches[{idx}].")
        if cat not in VALID_PATCH_CATEGORIES:
            raise ManifestError(f"Invalid patch category in sources.patches[{idx}]: {cat!r}")
        h = _require_type(p, "sha256", str, f"sources.patches[{idx}].")
        if not _is_hex(h, 64):
            raise ManifestError(f"Invalid sha256 in sources.patches[{idx}]: {h!r}")

    # Toolchain section
    tc = _require_type(manifest, "toolchain", dict, "")
    for k in ("os", "compiler", "cxx_stdlib", "target_arch", "vcpkg_triplet"):
        _require_type(tc, k, str, "toolchain.")
    _require_type(tc, "required_cpu_flags", list, "toolchain.")
    fp_flags = _require_type(tc, "fp_flags", list, "toolchain.")
    if "-fno-fast-math" not in fp_flags or "-ffp-contract=off" not in fp_flags:
        raise ManifestError("toolchain.fp_flags must include '-fno-fast-math' and '-ffp-contract=off'")
    if _require_type(tc, "rounding_mode", str, "toolchain.") != "FE_TONEAREST":
        raise ManifestError("toolchain.rounding_mode must be 'FE_TONEAREST'")

    # Runtime env section
    env = _require_type(manifest, "runtime_env", dict, "")
    if _require_type(env, "LC_ALL", str, "runtime_env.") != "C":
        raise ManifestError("runtime_env.LC_ALL must be 'C'")
    if _require_type(env, "LANG", str, "runtime_env.") != "C":
        raise ManifestError("runtime_env.LANG must be 'C'")
    if _require_type(env, "TZ", str, "runtime_env.") != "UTC":
        raise ManifestError("runtime_env.TZ must be 'UTC'")
    _require_type(env, "inference_backend", str, "runtime_env.")
    threads = _require_type(env, "threads", int, "runtime_env.")
    if threads < 1:
        raise ManifestError("runtime_env.threads must be >= 1")

    # Match section
    match = _require_type(manifest, "match", dict, "")
    if _require_type(match, "protocol_version", int, "match.") != 18:
        raise ManifestError("match.protocol_version must be 18")
    if _require_type(match, "game_log_format", str, "match.") != "ULG6":
        raise ManifestError("match.game_log_format must be 'ULG6'")
    if _require_type(match, "game_log_compression", int, "match.") != 0:
        raise ManifestError("match.game_log_compression must be 0 (uncompressed)")

    for flag in ("synch_mode", "synch_see", "penalty_shoot_outs"):
        _require_type(match, flag, bool, "match.")
    for forbidden_flag in (
        "use_communication",
        "allow_coaches",
        "allow_trainers",
        "allow_monitors",
        "allow_fullstate",
        "allow_debug",
    ):
        if _require_type(match, forbidden_flag, bool, "match.") is not False:
            raise ManifestError(f"Profile E1 requires match.{forbidden_flag} == false")

    for int_field in ("nr_normal_halfs", "half_time", "nr_extra_halfs"):
        val = _require_type(match, int_field, int, "match.")
        if val < 0:
            raise ManifestError(f"match.{int_field} must be >= 0")

    for overlay_key in ("server_overlay", "player_overlay"):
        ov = _require_type(match, overlay_key, dict, "match.")
        _require_type(ov, "path", str, f"match.{overlay_key}.")
        h = _require_type(ov, "sha256", str, f"match.{overlay_key}.")
        if not _is_hex(h, 64):
            raise ManifestError(f"Invalid sha256 in match.{overlay_key}.sha256: {h!r}")

    _require_type(match, "formations_dir", str, "match.")
    teams = _require_type(match, "teams", dict, "match.")
    team_names = set()
    for side in ("L", "R"):
        t = _require_type(teams, side, dict, "match.teams.")
        name = _require_type(t, "name", str, f"match.teams.{side}.")
        if not name:
            raise ManifestError(f"match.teams.{side}.name must be non-empty")
        team_names.add(name)
        _require_type(t, "profile", str, f"match.teams.{side}.")
        if _require_type(t, "goalie_unum", int, f"match.teams.{side}.") != 1:
            raise ManifestError(f"match.teams.{side}.goalie_unum must be 1")
    if len(team_names) != 2:
        raise ManifestError("Left and right teams must have distinct names")

    roster = _require_type(match, "expected_roster", list, "match.")
    if tuple(roster) != EXPECTED_ROSTER:
        raise ManifestError(f"match.expected_roster must equal canonical 22-player roster L01..L11, R01..R11")

    model_hashes = _require_type(match, "model_hashes", dict, "match.")
    for k, v in model_hashes.items():
        if not _is_hex(v, 64):
            raise ManifestError(f"Invalid sha256 in match.model_hashes[{k!r}]")


def get_fp_rounding_mode() -> int:
    """Query current hardware FP rounding mode via libm fegetround()."""
    libm = ctypes.CDLL("libm.so.6")
    libm.fegetround.restype = ctypes.c_int
    return int(libm.fegetround())


def read_cpu_flags() -> set[str]:
    cpuinfo = Path("/proc/cpuinfo")
    if not cpuinfo.is_file():
        return set()
    for line in cpuinfo.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("flags"):
            _, rhs = line.split(":", 1)
            return set(rhs.strip().split())
    return set()


def verify_runtime_environment(
    manifest: dict[str, Any],
    build_metadata: dict[str, Any] | None = None,
    repo_root: Path | None = None,
) -> dict[str, Any]:
    """Verify effective runtime environment & build artifacts match the immutable manifest."""
    errors: list[str] = []
    env_spec = manifest["runtime_env"]

    for var in ("LC_ALL", "LANG", "TZ"):
        actual = os.environ.get(var)
        expected = env_spec[var]
        if actual != expected:
            errors.append(f"Environment variable {var}={actual!r} != manifest {expected!r}")

    actual_round = get_fp_rounding_mode()
    if actual_round != FE_TONEAREST:
        errors.append(f"FP rounding mode {actual_round} != FE_TONEAREST ({FE_TONEAREST})")

    actual_arch = platform.machine()
    expected_arch = manifest["toolchain"]["target_arch"]
    if actual_arch != expected_arch:
        errors.append(f"Architecture {actual_arch!r} != manifest {expected_arch!r}")

    cpu_flags = read_cpu_flags()
    missing_flags = [f for f in manifest["toolchain"]["required_cpu_flags"] if f not in cpu_flags]
    if missing_flags:
        errors.append(f"Missing required CPU flags: {missing_flags}")

    if repo_root is not None:
        for ov_key in ("server_overlay", "player_overlay"):
            ov = manifest["match"][ov_key]
            ov_path = repo_root / ov["path"]
            if not ov_path.is_file():
                errors.append(f"Missing overlay file: {ov_path}")
            else:
                actual_hash = sha256_file(ov_path)
                if actual_hash != ov["sha256"]:
                    errors.append(
                        f"Overlay {ov['path']} sha256 mismatch: actual={actual_hash}, manifest={ov['sha256']}"
                    )
        if build_metadata is None:
            for p in manifest["sources"]["patches"]:
                p_path = repo_root / p["path"]
                if not p_path.is_file():
                    errors.append(f"Missing patch file: {p_path}")
                else:
                    actual_hash = sha256_file(p_path)
                    if actual_hash != p["sha256"]:
                        errors.append(
                            f"Patch {p['path']} sha256 mismatch: actual={actual_hash}, manifest={p['sha256']}"
                        )

    if build_metadata is not None:
        if build_metadata.get("vcpkg_triplet") != manifest["toolchain"]["vcpkg_triplet"]:
            errors.append(
                f"build_metadata.vcpkg_triplet={build_metadata.get('vcpkg_triplet')!r} "
                f"!= manifest {manifest['toolchain']['vcpkg_triplet']!r}"
            )
        if build_metadata.get("vcpkg_version") != manifest["sources"]["vcpkg_version"]:
            errors.append(
                f"build_metadata.vcpkg_version={build_metadata.get('vcpkg_version')!r} "
                f"!= manifest {manifest['sources']['vcpkg_version']!r}"
            )
        # Verify patch hashes baked into the image match the manifest
        meta_patches = {p["path"]: p["sha256"] for p in build_metadata.get("patches", [])}
        for p in manifest["sources"]["patches"]:
            if meta_patches.get(p["path"]) != p["sha256"]:
                errors.append(
                    f"Image patch hash mismatch for {p['path']}: "
                    f"image={meta_patches.get(p['path'])}, manifest={p['sha256']}"
                )

    if errors:
        raise ManifestError("Runtime manifest verification failed:\n  - " + "\n  - ".join(errors))

    return {
        "LC_ALL": os.environ.get("LC_ALL"),
        "LANG": os.environ.get("LANG"),
        "TZ": os.environ.get("TZ"),
        "rounding_mode": "FE_TONEAREST",
        "arch": actual_arch,
        "manifest_sha256": manifest_sha256(manifest),
    }


def compare_common_manifest_fields(manifest_a: dict[str, Any], manifest_b: dict[str, Any]) -> list[str]:
    """Compare scenario-defining fields that MUST match across compared runs."""
    diffs: list[str] = []
    common_paths = [
        ("manifest_schema_version",),
        ("scenario_id",),
        ("schedule_version",),
        ("trace_schema_version",),
        ("runtime_env", "LC_ALL"),
        ("runtime_env", "LANG"),
        ("runtime_env", "TZ"),
        ("toolchain", "rounding_mode"),
        ("toolchain", "fp_flags"),
        ("match",),
    ]
    for path in common_paths:
        va: Any = manifest_a
        vb: Any = manifest_b
        for k in path:
            va = va[k]
            vb = vb[k]
        if va != vb:
            diffs.append(f"Common manifest field {'.'.join(path)} differs: A={va!r} vs B={vb!r}")
    return diffs
