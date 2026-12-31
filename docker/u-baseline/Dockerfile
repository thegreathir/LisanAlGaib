# syntax=docker/dockerfile:1.7
# Clean Upstream Runtime (U) — Profile E1 Phase 0 Baseline (x86_64 & arm64)
# Zero behavioural patches: only build-only CMake/vcpkg patches logged in docs/PATCH_LEDGER.md.

ARG BASE_IMAGE=ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09
ARG VCPKG_VERSION=2026.10.16
ARG VCPKG_TRIPLET=""
ARG VCPKG_MAX_CONCURRENCY=2

FROM ${BASE_IMAGE} AS builder

ARG DEBIAN_FRONTEND=noninteractive
ARG TARGETARCH
ARG VCPKG_VERSION
ARG VCPKG_TRIPLET
ARG VCPKG_MAX_CONCURRENCY

ENV LC_ALL=C \
    LANG=C \
    TZ=UTC \
    VCPKG_ROOT=/usr/local/vcpkg \
    VCPKG_DISABLE_METRICS=1 \
    VCPKG_MAX_CONCURRENCY=${VCPKG_MAX_CONCURRENCY}

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        ninja-build \
        git \
        curl \
        zip \
        unzip \
        tar \
        pkg-config \
        flex \
        libfl-dev \
        bison \
        autoconf \
        automake \
        libtool \
        m4 \
        ca-certificates \
        python3 \
    && rm -rf /var/lib/apt/lists/*

RUN git -c advice.detachedHead=false clone --depth 1 --branch "${VCPKG_VERSION}" \
        https://github.com/microsoft/vcpkg.git /usr/local/vcpkg \
    && /usr/local/vcpkg/bootstrap-vcpkg.sh -disableMetrics

WORKDIR /build/battlefield
COPY battlefield/vcpkg.json battlefield/vcpkg-configuration.json ./
COPY battlefield/ports ./ports
COPY battlefield/triplets ./triplets

RUN --mount=type=cache,target=/usr/local/vcpkg/downloads \
    --mount=type=cache,target=/root/.cache/vcpkg/archives \
    set -eux; \
    TRIPLET="${VCPKG_TRIPLET}"; \
    if [ -z "${TRIPLET}" ]; then \
        case "${TARGETARCH}" in \
            amd64) TRIPLET="x64-linux-e1" ;; \
            arm64) TRIPLET="arm64-linux-e1" ;; \
            *) echo "Unsupported TARGETARCH: ${TARGETARCH}" >&2; exit 1 ;; \
        esac; \
    fi; \
    echo "${TRIPLET}" > /tmp/vcpkg_triplet; \
    /usr/local/vcpkg/vcpkg install \
        --triplet="${TRIPLET}" \
        --overlay-triplets=./triplets \
        --x-install-root=/opt/u-baseline

# Stage lean runtime binaries + exact 13 active formation files (single copy from share/helios-base/)
RUN set -eux; \
    TRIPLET="$(cat /tmp/vcpkg_triplet)"; \
    mkdir -p /opt/lisan/u/rcssserver /opt/lisan/u/helios-base/formations-dt /opt/lisan/u/librcsc; \
    cp -a "/opt/u-baseline/${TRIPLET}/tools/rcssserver/rcssserver" /opt/lisan/u/rcssserver/; \
    cp -a "/opt/u-baseline/${TRIPLET}/tools/helios-base/sample_player" /opt/lisan/u/helios-base/; \
    cp -a "/opt/u-baseline/${TRIPLET}/tools/helios-base/sample_coach" /opt/lisan/u/helios-base/; \
    cp -a "/opt/u-baseline/${TRIPLET}/tools/librcsc/rcgvalidator" /opt/lisan/u/librcsc/; \
    test ! -e "/opt/u-baseline/${TRIPLET}/tools/helios-base/formations-dt"; \
    for f in \
        before-kick-off.conf \
        defense-formation.conf \
        goal-kick-opp.conf \
        goal-kick-our.conf \
        goalie-catch-opp.conf \
        goalie-catch-our.conf \
        indirect-freekick-opp-formation.conf \
        indirect-freekick-our-formation.conf \
        kickin-our-formation.conf \
        normal-formation.conf \
        offense-formation.conf \
        setplay-opp-formation.conf \
        setplay-our-formation.conf; \
    do \
        cp -a "/opt/u-baseline/${TRIPLET}/share/helios-base/formations-dt/${f}" \
              "/opt/lisan/u/helios-base/formations-dt/${f}"; \
    done

RUN python3 - <<'PY'
import hashlib, json, platform, subprocess
from pathlib import Path

def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()

def run(cmd: list[str]) -> str:
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    return (res.stdout + res.stderr).strip()

triplet = Path("/tmp/vcpkg_triplet").read_text(encoding="utf-8").strip()

patches = []
for patch_path in sorted(Path("/build/battlefield/ports").glob("*/patches/*.patch")):
    rel = "battlefield/" + str(patch_path.relative_to("/build/battlefield"))
    port = patch_path.parts[-3]
    patches.append({"port": port, "path": rel, "category": "build-only", "sha256": sha256(patch_path)})

binaries = {}
ldd_info = {}
for name, p in [
    ("rcssserver", Path("/opt/lisan/u/rcssserver/rcssserver")),
    ("sample_player", Path("/opt/lisan/u/helios-base/sample_player")),
    ("sample_coach", Path("/opt/lisan/u/helios-base/sample_coach")),
    ("rcgvalidator", Path("/opt/lisan/u/librcsc/rcgvalidator")),
]:
    if not p.is_file():
        raise SystemExit(f"ERROR: Expected binary missing: {p}")
    binaries[name] = {"path": str(p), "sha256": sha256(p), "size_bytes": p.stat().st_size}
    ldd_info[name] = run(["ldd", str(p)]).splitlines()

# Verify no dynamic librcsc shadowing in sample_player or sample_coach
for agent_bin in ("sample_player", "sample_coach"):
    if any("librcsc" in line for line in ldd_info[agent_bin]):
        raise SystemExit(f"ERROR: {agent_bin} unexpectedly dynamically links librcsc!")

# Verify rcssserver does not link libexpat (guarantees compiled-in standard pitch landmarks)
if any("expat" in line.lower() for line in ldd_info["rcssserver"]):
    raise SystemExit("ERROR: rcssserver unexpectedly links libexpat (landmark_file XML I/O would activate)!")

# Hash all 13 staged formation files and verify no stray files (e.g. kick-table) exist
formations_dt = Path("/opt/lisan/u/helios-base/formations-dt")
formations = {}
for fp in sorted(formations_dt.iterdir()):
    if not fp.is_file() or fp.is_symlink():
        raise SystemExit(f"ERROR: Unexpected non-regular formation entry: {fp}")
    formations[fp.name] = sha256(fp)
if len(formations) != 13 or "kick-table" in formations:
    raise SystemExit(f"ERROR: Unexpected formation set in {formations_dt}: {sorted(formations)}")

player_banner = run(["/opt/lisan/u/helios-base/sample_player", "--help"]).splitlines()[:10]
if not any("librcsc 20261229.01" in line for line in player_banner):
    raise SystemExit(f"ERROR: Unexpected librcsc banner in sample_player: {player_banner}")

coach_banner = run(["/opt/lisan/u/helios-base/sample_coach", "--help"]).splitlines()[:10]
if not any("librcsc 20261229.01" in line for line in coach_banner):
    raise SystemExit(f"ERROR: Unexpected librcsc banner in sample_coach: {coach_banner}")

vcpkg_list = run([
    "/usr/local/vcpkg/vcpkg",
    "list",
    f"--x-install-root=/opt/u-baseline",
]).splitlines()

meta = {
    "profile": "E1-U-baseline-phase0",
    "runtime_kind": "U",
    "vcpkg_version": "2026.10.16",
    "vcpkg_triplet": triplet,
    "vcpkg_packages": vcpkg_list,
    "fp_flags": ["-fno-fast-math", "-ffp-contract=off"],
    "arch": platform.machine(),
    "os_release": Path("/etc/os-release").read_text(encoding="utf-8").splitlines(),
    "gxx_version": run(["g++", "--version"]).splitlines()[0],
    "libstdcxx_pkg": run(["dpkg-query", "-W", "-f=${Package} ${Version}", "libstdc++6"]),
    "patches": patches,
    "binaries": binaries,
    "formations": formations,
    "ldd": ldd_info,
    "sample_player_banner": player_banner,
    "sample_coach_banner": coach_banner,
}
Path("/opt/lisan/u/build-metadata.json").write_text(json.dumps(meta, indent=2, sort_keys=True) + "\n", encoding="utf-8")
PY

# ---- Minimal headless runtime stage ----
FROM ${BASE_IMAGE} AS runtime

ARG DEBIAN_FRONTEND=noninteractive

ENV LC_ALL=C \
    LANG=C \
    TZ=UTC \
    PYTHONDONTWRITEBYTECODE=1 \
    PYTHONPATH=/opt/lisan/app

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        libstdc++6 \
        libgcc-s1 \
        python3 \
        ca-certificates \
        procps \
    && rm -rf /var/lib/apt/lists/* \
    && for i in $(seq 0 23); do \
         uid=$((10002 + i)); \
         name=$(printf "agent%02d" "${i}"); \
         groupadd -g "${uid}" "${name}"; \
         useradd -u "${uid}" -g "${uid}" -M -s /usr/sbin/nologin "${name}"; \
       done

COPY --from=builder /opt/lisan/u /opt/lisan/u
COPY harness /opt/lisan/app/harness
COPY scenarios/overlays /opt/lisan/app/scenarios/overlays
COPY docker/u-baseline/entrypoint_u.py /opt/lisan/app/entrypoint_u.py

RUN chmod -R a+rX /opt/lisan/u /opt/lisan/app

ENTRYPOINT ["python3", "/opt/lisan/app/entrypoint_u.py"]
