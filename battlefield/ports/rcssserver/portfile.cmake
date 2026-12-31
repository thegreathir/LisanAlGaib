vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO rcsoccersim/rcssserver
    REF "rcssserver-${VERSION}"
    SHA512 a516089b8ddcba821699e358e0e7831451985c6dbc84a315702d02df7b168a0f0575317a798b2bd5fc710af4436326e1eae56be05357f5f776213bfb11bac39c
    HEAD_REF master
    PATCHES
        patches/0001-vcpkg-cmake-support.patch
        patches/0002-deterministic-seed-contract.patch
        patches/0003-deterministic-pointer-order.patch
        patches/0004-deterministic-startup-and-sync-round.patch
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/rcssserver")

# Stage launcher script into tools/${PORT} before AUTO_CLEAN checks bin/
if(EXISTS "${CURRENT_PACKAGES_DIR}/bin/rcsoccersim")
    file(INSTALL "${CURRENT_PACKAGES_DIR}/bin/rcsoccersim"
        DESTINATION "${CURRENT_PACKAGES_DIR}/tools/${PORT}"
        USE_SOURCE_PERMISSIONS
    )
    file(REMOVE "${CURRENT_PACKAGES_DIR}/bin/rcsoccersim")
endif()
if(EXISTS "${CURRENT_PACKAGES_DIR}/debug/bin/rcsoccersim")
    file(REMOVE "${CURRENT_PACKAGES_DIR}/debug/bin/rcsoccersim")
endif()

vcpkg_copy_tools(
    TOOL_NAMES
        rcssserver
        rcssclient
    AUTO_CLEAN
)

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
)

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/COPYING.LESSER")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
