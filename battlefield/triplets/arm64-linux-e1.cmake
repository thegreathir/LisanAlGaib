# Profile E1 deterministic arm64-linux static triplet
# Pins IEEE-754 floating-point behaviour (no -ffast-math, no FP contraction).
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

set(VCPKG_C_FLAGS "-fno-fast-math -ffp-contract=off")
set(VCPKG_CXX_FLAGS "-fno-fast-math -ffp-contract=off")
