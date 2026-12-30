FROM mcr.microsoft.com/devcontainers/cpp:ubuntu-24.04

ARG DEBIAN_FRONTEND=noninteractive

# Headless build & runtime dependencies for:
#   - rcsoccersim/rcssserver (CMake & Autotools): autoconf, automake, libtool, m4, flex, bison, Boost, zlib
#   - helios-base/librcsc (CMake & Autotools, C++20): pkg-config, Boost, zlib, libdeflate, CppUnit (tests)
#   - helios-base/helios-base (CMake & Autotools, C++20): build-essential, cmake (in base image), librcsc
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
        bison \
        libboost-dev \
        libboost-system-dev \
        libboost-filesystem-dev \
        zlib1g-dev \
        libdeflate-dev \
        libcppunit-dev \
        procps \
        iproute2 \
    && apt-get autoremove -y \
    && apt-get clean -y \
    && rm -rf /var/lib/apt/lists/*

# Ensure default librcsc install prefixes (~/.local and ~/local) exist and are discoverable
RUN mkdir -p /home/vscode/.local/bin /home/vscode/.local/lib/pkgconfig \
    && chown -R vscode:vscode /home/vscode/.local

ENV PATH="/home/vscode/.local/bin:/home/vscode/local/bin:${PATH}" \
    PKG_CONFIG_PATH="/home/vscode/.local/lib/pkgconfig:/home/vscode/local/lib/pkgconfig:${PKG_CONFIG_PATH}"
