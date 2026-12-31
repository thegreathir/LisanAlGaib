vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO helios-base/helios-base
    REF 6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37
    SHA512 71877afb7edb70c90dd0deaf6d78b8cef582c8896b4f96e80478c39d29cc1cd0b6d5afc4dd55acb17f9d05837ef5811c077a7bf86bf37e0f39eef0131a9d3ffa
    HEAD_REF develop
    PATCHES
        patches/0001-expose-libraries-and-install.patch
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DBUILD_TESTING=OFF
        -DHELIOS_BASE_EMBED_LIBRCSC_LIBDIR=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/helios-base")

vcpkg_copy_tools(
    TOOL_NAMES
        sample_player
        sample_coach
        sample_trainer
    AUTO_CLEAN
)

# Stage runtime launcher scripts and sample configs alongside agent binaries in tools/${PORT}/
# Formations remain installed once under share/${PORT}/ (exported via HELIOS_BASE_DATADIR) with zero duplication.
if(EXISTS "${CURRENT_PACKAGES_DIR}/share/helios-base/runtime")
    file(COPY "${CURRENT_PACKAGES_DIR}/share/helios-base/runtime/"
        DESTINATION "${CURRENT_PACKAGES_DIR}/tools/${PORT}"
        USE_SOURCE_PERMISSIONS
    )
    file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/share/helios-base/runtime")
endif()

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
)

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
