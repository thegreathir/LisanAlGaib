"""Immutable scenario manifest loader, validator, and runtime verifier."""

from __future__ import annotations

import ctypes
import hashlib
import json
import os
import platform
import re
from pathlib import Path
from typing import Any

EXPECTED_PLAYER_ROSTER: tuple[str, ...] = tuple(
    [f"L{i:02d}" for i in range(1, 12)] + [f"R{i:02d}" for i in range(1, 12)]
)
EXPECTED_COACH_ROSTER: tuple[str, ...] = ("LC", "RC")
EXPECTED_ROSTER: tuple[str, ...] = EXPECTED_PLAYER_ROSTER + EXPECTED_COACH_ROSTER
assert len(EXPECTED_ROSTER) == 24

# Exact 13 formation files loaded by helios-base Strategy::read() (src/player/strategy.cpp)
REQUIRED_HELIOS_FORMATION_FILES: frozenset[str] = frozenset(
    {
        "before-kick-off.conf",
        "defense-formation.conf",
        "goal-kick-opp.conf",
        "goal-kick-our.conf",
        "goalie-catch-opp.conf",
        "goalie-catch-our.conf",
        "indirect-freekick-opp-formation.conf",
        "indirect-freekick-our-formation.conf",
        "kickin-our-formation.conf",
        "normal-formation.conf",
        "offense-formation.conf",
        "setplay-opp-formation.conf",
        "setplay-our-formation.conf",
    }
)
assert len(REQUIRED_HELIOS_FORMATION_FILES) == 13

VALID_RUNTIME_KINDS = frozenset({"U", "D", "D-isolated", "Q", "T"})
VALID_PATCH_CATEGORIES = frozenset({"build-only", "D-reference", "isolation", "client-profile"})
VALID_TARGET_ARCHS = frozenset({"x86_64", "aarch64"})

# Standard IEEE-754 FE_TONEAREST constant on Linux x86-64 and aarch64 (glibc <fenv.h>)
FE_TONEAREST = 0

_PENDING_DIGEST_RE = re.compile(r"^PENDING_[A-Z0-9_]+$")

_TOP_LEVEL_KEYS = frozenset(
    {
        "manifest_schema_version",
        "scenario_id",
        "profile",
        "runtime_kind",
        "schedule_version",
        "trace_schema_version",
        "docker",
        "sources",
        "toolchain",
        "runtime_env",
        "match",
    }
)
_DOCKER_KEYS = frozenset({"image_tag", "image_digest", "base_image_digest"})
_SOURCES_KEYS = frozenset({"rcssserver", "librcsc", "helios_base", "vcpkg_version", "patches"})
_PATCH_KEYS = frozenset({"port", "path", "category", "sha256"})
_TOOLCHAIN_KEYS = frozenset(
    {
        "os",
        "compiler",
        "cxx_stdlib",
        "target_arch",
        "required_cpu_flags",
        "fp_flags",
        "rounding_mode",
        "vcpkg_triplet",
    }
)
_RUNTIME_ENV_KEYS = frozenset({"LC_ALL", "LANG", "TZ", "inference_backend", "threads"})
_MATCH_KEYS = frozenset(
    {
        "protocol_version",
        "game_log_format",
        "game_log_compression",
        "synch_mode",
        "synch_see",
        "use_communication",
        "allow_online_coaches",
        "allow_offline_trainers",
        "allow_monitors",
        "allow_fullstate",
        "allow_debug",
        "nr_normal_halfs",
        "half_time",
        "nr_extra_halfs",
        "penalty_shoot_outs",
        "server_overlay",
        "player_overlay",
        "coach_overlay",
        "formations",
        "expected_player_params",
        "teams",
        "expected_roster",
        "model_hashes",
    }
)
_OVERLAY_KEYS = frozenset({"path", "sha256"})
_FORMATIONS_KEYS = frozenset({"dir", "files"})
_EXPECTED_PLAYER_PARAMS_KEYS = frozenset(
    {"player_types", "pt_max", "subs_max", "allow_mult_default_type"}
)
_TEAM_KEYS = frozenset({"name", "profile", "coach_profile", "goalie_unum"})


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


def _reject_extra_keys(obj: dict[str, Any], allowed: frozenset[str], ctx: str) -> None:
    extra = sorted(set(obj.keys()) - allowed)
    if extra:
        prefix = f"{ctx}: " if ctx else ""
        raise ManifestError(f"{prefix}unexpected additional properties not allowed by schema: {extra}")


def _require_type(obj: dict[str, Any], key: str, expected_type: type | tuple[type, ...], ctx: str) -> Any:
    if key not in obj:
        raise ManifestError(f"Missing required field '{ctx}{key}'")
    val = obj[key]
    if expected_type is int and isinstance(val, bool):
        raise ManifestError(f"Field '{ctx}{key}' must be integer, got bool")
    if not isinstance(val, expected_type):
        raise ManifestError(f"Field '{ctx}{key}' has invalid type {type(val).__name__}")
    return val


def _is_hex(s: str, length: int) -> bool:
    return isinstance(s, str) and len(s) == length and all(c in "0123456789abcdef" for c in s)


def _is_sha256_digest(s: str) -> bool:
    return isinstance(s, str) and s.startswith("sha256:") and _is_hex(s[7:], 64)


def validate_manifest_structure(manifest: dict[str, Any]) -> None:
    """Strictly validate all required Profile E1 scenario manifest invariants."""
    _reject_extra_keys(manifest, _TOP_LEVEL_KEYS, "manifest")

    ver = _require_type(manifest, "manifest_schema_version", int, "")
    if ver != 1:
        raise ManifestError(f"Unsupported manifest_schema_version: {ver} (expected 1)")

    if not _require_type(manifest, "scenario_id", str, ""):
        raise ManifestError("scenario_id must be non-empty")
    if not _require_type(manifest, "profile", str, ""):
        raise ManifestError("profile must be non-empty")
    runtime_kind = _require_type(manifest, "runtime_kind", str, "")
    if runtime_kind not in VALID_RUNTIME_KINDS:
        raise ManifestError(f"Invalid runtime_kind: {runtime_kind!r}")

    if not _require_type(manifest, "schedule_version", str, ""):
        raise ManifestError("schedule_version must be non-empty")
    trace_ver = _require_type(manifest, "trace_schema_version", int, "")
    if trace_ver != 1:
        raise ManifestError(f"Unsupported trace_schema_version: {trace_ver} (expected 1)")

    # Docker section
    docker = _require_type(manifest, "docker", dict, "")
    _reject_extra_keys(docker, _DOCKER_KEYS, "docker")
    if not _require_type(docker, "image_tag", str, "docker."):
        raise ManifestError("docker.image_tag must be non-empty")
    img_digest = _require_type(docker, "image_digest", str, "docker.")
    if not (_is_sha256_digest(img_digest) or _PENDING_DIGEST_RE.match(img_digest)):
        raise ManifestError(
            f"Invalid docker.image_digest: {img_digest!r} (expected 'sha256:<64 hex>' or 'PENDING_*')"
        )
    base_digest = _require_type(docker, "base_image_digest", str, "docker.")
    if not _is_sha256_digest(base_digest):
        raise ManifestError(f"Invalid docker.base_image_digest: {base_digest!r}")

    # Sources section
    sources = _require_type(manifest, "sources", dict, "")
    _reject_extra_keys(sources, _SOURCES_KEYS, "sources")
    rcss = _require_type(sources, "rcssserver", dict, "sources.")
    _reject_extra_keys(rcss, frozenset({"repo", "ref", "commit"}), "sources.rcssserver")
    _require_type(rcss, "repo", str, "sources.rcssserver.")
    _require_type(rcss, "ref", str, "sources.rcssserver.")
    rcss_commit = _require_type(rcss, "commit", str, "sources.rcssserver.")
    if not _is_hex(rcss_commit, 40):
        raise ManifestError(f"Invalid 40-char git SHA in sources.rcssserver.commit: {rcss_commit!r}")

    for comp in ("librcsc", "helios_base"):
        c = _require_type(sources, comp, dict, "sources.")
        _reject_extra_keys(c, frozenset({"repo", "commit"}), f"sources.{comp}")
        _require_type(c, "repo", str, f"sources.{comp}.")
        commit = _require_type(c, "commit", str, f"sources.{comp}.")
        if not _is_hex(commit, 40):
            raise ManifestError(f"Invalid 40-char git SHA in sources.{comp}.commit: {commit!r}")

    if not _require_type(sources, "vcpkg_version", str, "sources."):
        raise ManifestError("sources.vcpkg_version must be non-empty")
    patches = _require_type(sources, "patches", list, "sources.")
    for idx, p in enumerate(patches):
        if not isinstance(p, dict):
            raise ManifestError(f"sources.patches[{idx}] must be an object")
        _reject_extra_keys(p, _PATCH_KEYS, f"sources.patches[{idx}]")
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
    _reject_extra_keys(tc, _TOOLCHAIN_KEYS, "toolchain")
    for k in ("os", "compiler", "cxx_stdlib", "vcpkg_triplet"):
        _require_type(tc, k, str, "toolchain.")
    target_arch = _require_type(tc, "target_arch", str, "toolchain.")
    if target_arch not in VALID_TARGET_ARCHS:
        raise ManifestError(f"Invalid toolchain.target_arch: {target_arch!r}")
    req_flags = _require_type(tc, "required_cpu_flags", list, "toolchain.")
    if not all(isinstance(f, str) for f in req_flags):
        raise ManifestError("toolchain.required_cpu_flags entries must be strings")
    fp_flags = _require_type(tc, "fp_flags", list, "toolchain.")
    if "-fno-fast-math" not in fp_flags or "-ffp-contract=off" not in fp_flags:
        raise ManifestError("toolchain.fp_flags must include '-fno-fast-math' and '-ffp-contract=off'")
    if _require_type(tc, "rounding_mode", str, "toolchain.") != "FE_TONEAREST":
        raise ManifestError("toolchain.rounding_mode must be 'FE_TONEAREST'")

    # Runtime env section
    env = _require_type(manifest, "runtime_env", dict, "")
    _reject_extra_keys(env, _RUNTIME_ENV_KEYS, "runtime_env")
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
    _reject_extra_keys(match, _MATCH_KEYS, "match")
    if _require_type(match, "protocol_version", int, "match.") != 18:
        raise ManifestError("match.protocol_version must be 18")
    if _require_type(match, "game_log_format", str, "match.") != "ULG6":
        raise ManifestError("match.game_log_format must be 'ULG6'")
    if _require_type(match, "game_log_compression", int, "match.") != 0:
        raise ManifestError("match.game_log_compression must be 0 (uncompressed)")

    for flag in ("synch_mode", "synch_see", "penalty_shoot_outs"):
        _require_type(match, flag, bool, "match.")
    for required_true_flag in ("use_communication", "allow_online_coaches"):
        if _require_type(match, required_true_flag, bool, "match.") is not True:
            raise ManifestError(f"Profile E1 requires match.{required_true_flag} == true")
    for forbidden_flag in (
        "allow_offline_trainers",
        "allow_monitors",
        "allow_fullstate",
        "allow_debug",
    ):
        if _require_type(match, forbidden_flag, bool, "match.") is not False:
            raise ManifestError(f"Profile E1 requires match.{forbidden_flag} == false")

    if _require_type(match, "nr_normal_halfs", int, "match.") < 1:
        raise ManifestError("match.nr_normal_halfs must be >= 1")
    if _require_type(match, "half_time", int, "match.") < 1:
        raise ManifestError("match.half_time must be >= 1")
    if _require_type(match, "nr_extra_halfs", int, "match.") < 0:
        raise ManifestError("match.nr_extra_halfs must be >= 0")

    for overlay_key in ("server_overlay", "player_overlay", "coach_overlay"):
        ov = _require_type(match, overlay_key, dict, "match.")
        _reject_extra_keys(ov, _OVERLAY_KEYS, f"match.{overlay_key}")
        _require_type(ov, "path", str, f"match.{overlay_key}.")
        h = _require_type(ov, "sha256", str, f"match.{overlay_key}.")
        if not _is_hex(h, 64):
            raise ManifestError(f"Invalid sha256 in match.{overlay_key}.sha256: {h!r}")

    formations = _require_type(match, "formations", dict, "match.")
    _reject_extra_keys(formations, _FORMATIONS_KEYS, "match.formations")
    f_dir = _require_type(formations, "dir", str, "match.formations.")
    if not f_dir or "/" in f_dir or "\\" in f_dir or f_dir in (".", ".."):
        raise ManifestError(f"match.formations.dir must be a safe single directory name, got {f_dir!r}")
    f_files = _require_type(formations, "files", dict, "match.formations.")
    if set(f_files.keys()) != REQUIRED_HELIOS_FORMATION_FILES:
        missing_f = sorted(REQUIRED_HELIOS_FORMATION_FILES - set(f_files.keys()))
        extra_f = sorted(set(f_files.keys()) - REQUIRED_HELIOS_FORMATION_FILES)
        raise ManifestError(
            f"match.formations.files must match exact 13 Strategy::read() formation files "
            f"(missing={missing_f}, extra={extra_f})"
        )
    for fname, fhash in f_files.items():
        if not _is_hex(fhash, 64):
            raise ManifestError(f"Invalid sha256 in match.formations.files[{fname!r}]: {fhash!r}")

    epp = _require_type(match, "expected_player_params", dict, "match.")
    _reject_extra_keys(epp, _EXPECTED_PLAYER_PARAMS_KEYS, "match.expected_player_params")
    if _require_type(epp, "player_types", int, "match.expected_player_params.") < 1:
        raise ManifestError("match.expected_player_params.player_types must be >= 1")
    if _require_type(epp, "pt_max", int, "match.expected_player_params.") < 1:
        raise ManifestError("match.expected_player_params.pt_max must be >= 1")
    if _require_type(epp, "subs_max", int, "match.expected_player_params.") < 0:
        raise ManifestError("match.expected_player_params.subs_max must be >= 0")
    _require_type(epp, "allow_mult_default_type", bool, "match.expected_player_params.")
    teams = _require_type(match, "teams", dict, "match.")
    _reject_extra_keys(teams, frozenset({"L", "R"}), "match.teams")
    team_names = set()
    for side in ("L", "R"):
        t = _require_type(teams, side, dict, "match.teams.")
        _reject_extra_keys(t, _TEAM_KEYS, f"match.teams.{side}")
        name = _require_type(t, "name", str, f"match.teams.{side}.")
        if not name:
            raise ManifestError(f"match.teams.{side}.name must be non-empty")
        team_names.add(name)
        _require_type(t, "profile", str, f"match.teams.{side}.")
        _require_type(t, "coach_profile", str, f"match.teams.{side}.")
        if _require_type(t, "goalie_unum", int, f"match.teams.{side}.") != 1:
            raise ManifestError(f"match.teams.{side}.goalie_unum must be 1")
    if len(team_names) != 2:
        raise ManifestError("Left and right teams must have distinct names")

    roster = _require_type(match, "expected_roster", list, "match.")
    if tuple(roster) != EXPECTED_ROSTER:
        raise ManifestError(
            "match.expected_roster must equal canonical 24-agent competition roster "
            "L01..L11, R01..R11, LC, RC"
        )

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
    """Parse CPU feature flags from /proc/cpuinfo (supports both x86_64 'flags' and aarch64 'Features')."""
    cpuinfo = Path("/proc/cpuinfo")
    if not cpuinfo.is_file():
        return set()
    for line in cpuinfo.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("flags") or line.startswith("Features"):
            _, rhs = line.split(":", 1)
            return set(rhs.strip().split())
    return set()


def verify_runtime_environment(
    manifest: dict[str, Any],
    build_metadata: dict[str, Any] | None = None,
    repo_root: Path | None = None,
    *,
    overlay_root: Path | None = None,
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

    # Manifest paths are immutable. The image stages scenarios under its app root.
    if overlay_root is None and repo_root is not None:
        overlay_root = repo_root / "reference"
    if overlay_root is not None:
        for ov_key in ("server_overlay", "player_overlay", "coach_overlay"):
            ov = manifest["match"][ov_key]
            ov_path = overlay_root / ov["path"]
            if not ov_path.is_file():
                errors.append(f"Missing overlay file: {ov_path}")
            else:
                actual_hash = sha256_file(ov_path)
                if actual_hash != ov["sha256"]:
                    errors.append(
                        f"Overlay {ov['path']} sha256 mismatch: actual={actual_hash}, manifest={ov['sha256']}"
                    )
    if repo_root is not None and build_metadata is None:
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
        if build_metadata.get("fp_flags") != manifest["toolchain"]["fp_flags"]:
            errors.append(
                f"build_metadata.fp_flags={build_metadata.get('fp_flags')!r} "
                f"!= manifest {manifest['toolchain']['fp_flags']!r}"
            )
        if build_metadata.get("gxx_version") != manifest["toolchain"]["compiler"]:
            errors.append(
                f"build_metadata.gxx_version={build_metadata.get('gxx_version')!r} "
                f"!= manifest {manifest['toolchain']['compiler']!r}"
            )
        if build_metadata.get("libstdcxx_pkg") != manifest["toolchain"]["cxx_stdlib"]:
            errors.append(
                f"build_metadata.libstdcxx_pkg={build_metadata.get('libstdcxx_pkg')!r} "
                f"!= manifest {manifest['toolchain']['cxx_stdlib']!r}"
            )
        os_lines = build_metadata.get("os_release", [])
        pretty = next((line.split("=", 1)[1].strip('"') for line in os_lines if line.startswith("PRETTY_NAME=")), None)
        if pretty is not None and pretty != manifest["toolchain"]["os"]:
            errors.append(f"build_metadata OS {pretty!r} != manifest {manifest['toolchain']['os']!r}")

        meta_patches = {p["path"]: p["sha256"] for p in build_metadata.get("patches", [])}
        for p in manifest["sources"]["patches"]:
            if meta_patches.get(p["path"]) != p["sha256"]:
                errors.append(
                    f"Image patch hash mismatch for {p['path']}: "
                    f"image={meta_patches.get(p['path'])}, manifest={p['sha256']}"
                )

        meta_formations = build_metadata.get("formations")
        manifest_formations = manifest["match"]["formations"]["files"]
        if not isinstance(meta_formations, dict):
            errors.append("build_metadata missing 'formations' SHA-256 map")
        else:
            if set(meta_formations.keys()) != set(manifest_formations.keys()):
                errors.append(
                    f"build_metadata.formations file set mismatch: "
                    f"missing={sorted(set(manifest_formations) - set(meta_formations))}, "
                    f"extra={sorted(set(meta_formations) - set(manifest_formations))}"
                )
            for fname, expected_hash in sorted(manifest_formations.items()):
                actual_meta_hash = meta_formations.get(fname)
                if actual_meta_hash != expected_hash:
                    errors.append(
                        f"Image formation hash mismatch for {fname}: "
                        f"image={actual_meta_hash}, manifest={expected_hash}"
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


def verify_formations_dir(manifest: dict[str, Any], formations_root: Path) -> Path:
    """Strictly verify the formation directory contents and SHA-256 hashes (fail-closed)."""
    f_spec = manifest["match"]["formations"]
    f_dir = formations_root / f_spec["dir"]
    if not f_dir.is_dir():
        raise ManifestError(f"Formations directory does not exist: {f_dir}")

    expected_files: dict[str, str] = f_spec["files"]
    actual_entries = {p.name: p for p in f_dir.iterdir()}
    errors: list[str] = []

    if "kick-table" in actual_entries:
        errors.append(
            f"Forbidden file '{f_dir / 'kick-table'}' present (breaks KickTable::createTables() in sample_player)"
        )

    missing = sorted(set(expected_files.keys()) - set(actual_entries.keys()))
    extra = sorted(set(actual_entries.keys()) - set(expected_files.keys()))
    if missing:
        errors.append(f"Missing required formation files in {f_dir}: {missing}")
    if extra:
        errors.append(f"Unexpected extra entries in {f_dir} (strict allowlist enforced): {extra}")

    for fname, expected_hash in sorted(expected_files.items()):
        p = actual_entries.get(fname)
        if p is None:
            continue
        if not p.is_file() or p.is_symlink():
            errors.append(f"Formation entry {p} must be a regular non-symlink file")
            continue
        actual_hash = sha256_file(p)
        if actual_hash != expected_hash:
            errors.append(
                f"Formation {fname} sha256 mismatch: actual={actual_hash}, manifest={expected_hash}"
            )

    if errors:
        raise ManifestError("Formations directory verification failed:\n  - " + "\n  - ".join(errors))
    return f_dir


def _to_bool(val: Any) -> bool | None:
    if isinstance(val, bool):
        return val
    if isinstance(val, int):
        return val != 0
    if isinstance(val, str):
        low = val.lower()
        if low in ("true", "1", "on"):
            return True
        if low in ("false", "0", "off"):
            return False
    return None


def verify_effective_server_params(manifest: dict[str, Any], server_params: dict[str, Any]) -> list[str]:
    """Verify effective rcssserver (server_param ...) values match Profile E1 manifest invariants."""
    errors: list[str] = []
    m = manifest["match"]

    def check_int(key: str, expected: int) -> None:
        if key not in server_params:
            errors.append(f"Effective server_param missing required key '{key}'")
            return
        actual = server_params[key]
        if isinstance(actual, bool) or not isinstance(actual, int) or actual != expected:
            errors.append(f"Effective server_param.{key}={actual!r} != expected {expected!r}")

    def check_bool(key: str, expected: bool) -> None:
        if key not in server_params:
            errors.append(f"Effective server_param missing required key '{key}'")
            return
        actual = _to_bool(server_params[key])
        if actual is not expected:
            errors.append(f"Effective server_param.{key}={server_params[key]!r} != expected {expected!r}")

    check_int("game_log_version", 6)
    check_int("game_log_compression", m["game_log_compression"])
    check_bool("synch_mode", bool(m["synch_mode"]))
    check_bool("fullstate_l", False)
    check_bool("fullstate_r", False)
    check_bool("coach", False)
    check_bool("coach_w_referee", False)
    check_bool("send_comms", False)
    if "max_monitors" in server_params:
        check_int("max_monitors", 0)
    check_int("nr_normal_halfs", int(m["nr_normal_halfs"]))
    check_int("half_time", int(m["half_time"]))
    check_int("nr_extra_halfs", int(m["nr_extra_halfs"]))
    check_bool("penalty_shoot_outs", bool(m["penalty_shoot_outs"]))
    if "coach_msg_file" in server_params and server_params["coach_msg_file"] != "":
        errors.append(
            f"Effective server_param.coach_msg_file={server_params['coach_msg_file']!r} != expected ''"
        )
    return errors


def verify_effective_player_params(manifest: dict[str, Any], player_params: dict[str, Any]) -> list[str]:
    """Verify effective rcssserver (player_param ...) values match Profile E1 manifest invariants."""
    errors: list[str] = []
    epp = manifest["match"]["expected_player_params"]

    for int_key in ("player_types", "pt_max", "subs_max"):
        expected = int(epp[int_key])
        if int_key not in player_params:
            errors.append(f"Effective player_param missing required key '{int_key}'")
            continue
        actual = player_params[int_key]
        if isinstance(actual, bool) or not isinstance(actual, int) or actual != expected:
            errors.append(f"Effective player_param.{int_key}={actual!r} != expected {expected!r}")

    expected_mult = bool(epp["allow_mult_default_type"])
    if "allow_mult_default_type" not in player_params:
        errors.append("Effective player_param missing required key 'allow_mult_default_type'")
    else:
        actual_mult = _to_bool(player_params["allow_mult_default_type"])
        if actual_mult is not expected_mult:
            errors.append(
                f"Effective player_param.allow_mult_default_type="
                f"{player_params['allow_mult_default_type']!r} != expected {expected_mult!r}"
            )

    return errors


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
        ("toolchain", "target_arch"),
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
