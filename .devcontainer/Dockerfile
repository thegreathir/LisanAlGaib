FROM mcr.microsoft.com/devcontainers/cpp:ubuntu-24.04

ARG DEBIAN_FRONTEND=noninteractive
ARG VCPKG_VERSION=2026.10.16

# Headless build & runtime dependencies for:
#   - rcsoccersim/rcssserver (CMake & Autotools, C++17): autoconf, automake, libtool, m4, flex, bison, Boost, zlib
#   - helios-base/librcsc (CMake & Autotools, C++20): pkg-config, Boost, zlib, libdeflate, CppUnit (tests)
#   - helios-base/helios-base (CMake & Autotools, C++20): build-essential, cmake (in base image), librcsc
#   - vcpkg prerequisites: curl, zip, unzip, tar, pkg-config, ninja-build, git (in base image)
# Intentionally headless: --no-install-recommends and no Qt/X11/OpenGL packages.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        autoconf \
        automake \
        libtool \
        m4 \
        pkg-config \
        ninja-build \
        ccache \
        flex \
        libfl-dev \
        bison \
        curl \
        zip \
        unzip \
        tar \
        libboost-dev \
        libboost-system-dev \
        libboost-filesystem-dev \
        zlib1g-dev \
        libdeflate-dev \
        libcppunit-dev \
        procps \
        iproute2 \
        patchelf \
        git-lfs \
    && apt-get autoremove -y \
    && apt-get clean -y \
    && rm -rf /var/lib/apt/lists/*

# Replace base-image vcpkg with a pinned curated release (2026.10.16, vcpkg-tool 2026-09-26)
RUN rm -rf /usr/local/vcpkg \
    && git -c advice.detachedHead=false clone --depth 1 --branch "${VCPKG_VERSION}" https://github.com/microsoft/vcpkg.git /usr/local/vcpkg \
    && /usr/local/vcpkg/bootstrap-vcpkg.sh -disableMetrics \
    && mkdir -p /usr/local/vcpkg-downloads \
    && chown -R root:vcpkg /usr/local/vcpkg /usr/local/vcpkg-downloads \
    && chmod -R g+rwX /usr/local/vcpkg /usr/local/vcpkg-downloads \
    && find /usr/local/vcpkg /usr/local/vcpkg-downloads -type d -exec chmod g+s {} + \
    && git config --system --add safe.directory /usr/local/vcpkg

# Ensure default librcsc install prefixes (~/.local and ~/local) and vcpkg binary cache exist
RUN mkdir -p \
        /home/vscode/.local/bin \
        /home/vscode/.local/lib/pkgconfig \
        /home/vscode/.cache/vcpkg/archives \
    && chown -R vscode:vscode /home/vscode/.local /home/vscode/.cache

ENV VCPKG_ROOT="/usr/local/vcpkg" \
    VCPKG_DOWNLOADS="/usr/local/vcpkg-downloads" \
    VCPKG_DEFAULT_BINARY_CACHE="/home/vscode/.cache/vcpkg/archives" \
    VCPKG_DISABLE_METRICS="1" \
    PATH="/home/vscode/.local/bin:/home/vscode/local/bin:${PATH}" \
    PKG_CONFIG_PATH="/home/vscode/.local/lib/pkgconfig:/home/vscode/local/lib/pkgconfig"
