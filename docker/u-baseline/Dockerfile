# syntax=docker/dockerfile:1.7
# Clean Upstream Runtime (U) — Profile E1 Phase 0 Baseline
# Zero behavioural patches: only build-only CMake/vcpkg patches logged in docs/PATCH_LEDGER.md.

ARG BASE_IMAGE=ubuntu@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09
ARG VCPKG_VERSION=2026.10.16

FROM ${BASE_IMAGE} AS builder

ARG DEBIAN_FRONTEND=noninteractive
ARG VCPKG_VERSION

ENV LC_ALL=C \
    LANG=C \
    TZ=UTC \
    VCPKG_ROOT=/usr/local/vcpkg \
    VCPKG_DISABLE_METRICS=1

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
    /usr/local/vcpkg/vcpkg install \
        --triplet=x64-linux-e1 \
        --overlay-triplets=./triplets \
        --x-install-root=/opt/u-baseline

# Stage binaries and collect build provenance metadata
RUN mkdir -p /opt/lisan/u/rcssserver /opt/lisan/u/helios-base /opt/lisan/u/librcsc \
    && cp -a /opt/u-baseline/x64-linux-e1/tools/rcssserver/. /opt/lisan/u/rcssserver/ \
    && cp -a /opt/u-baseline/x64-linux-e1/tools/helios-base/. /opt/lisan/u/helios-base/ \
    && cp -a /opt/u-baseline/x64-linux-e1/tools/librcsc/. /opt/lisan/u/librcsc/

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
    ("rcgvalidator", Path("/opt/lisan/u/librcsc/rcgvalidator")),
]:
    binaries[name] = {"path": str(p), "sha256": sha256(p), "size_bytes": p.stat().st_size}
    ldd_info[name] = run(["ldd", str(p)]).splitlines()

# Verify no dynamic librcsc shadowing in sample_player
if any("librcsc" in line for line in ldd_info["sample_player"]):
    raise SystemExit("ERROR: sample_player unexpectedly dynamically links librcsc!")

banner = run(["/opt/lisan/u/helios-base/sample_player", "--help"]).splitlines()[:10]
if not any("librcsc 20261229.01" in line for line in banner):
    raise SystemExit(f"ERROR: Unexpected librcsc banner in sample_player: {banner}")

meta = {
    "profile": "E1-U-baseline-phase0",
    "runtime_kind": "U",
    "vcpkg_version": "2026.10.16",
    "vcpkg_triplet": "x64-linux-e1",
    "fp_flags": ["-fno-fast-math", "-ffp-contract=off"],
    "arch": platform.machine(),
    "os_release": Path("/etc/os-release").read_text(encoding="utf-8").splitlines(),
    "gxx_version": run(["g++", "--version"]).splitlines()[0],
    "libstdcxx_pkg": run(["dpkg-query", "-W", "-f=${Package} ${Version}", "libstdc++6"]),
    "patches": patches,
    "binaries": binaries,
    "ldd": ldd_info,
    "sample_player_banner": banner,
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
        iputils-ping \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd -g 10002 player \
    && useradd -u 10002 -g 10002 -M -s /usr/sbin/nologin player

COPY --from=builder /opt/lisan/u /opt/lisan/u
COPY harness /opt/lisan/app/harness
COPY scenarios/overlays /opt/lisan/app/scenarios/overlays
COPY docker/u-baseline/entrypoint_u.py /opt/lisan/app/entrypoint_u.py

RUN chmod -R a+rX /opt/lisan/u /opt/lisan/app

ENTRYPOINT ["python3", "/opt/lisan/app/entrypoint_u.py"]
