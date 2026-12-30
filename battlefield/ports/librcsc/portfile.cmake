vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO helios-base/librcsc
    REF a29e97a4c6cc18f231deed0d3465eab9421113e8
    SHA512 a73ad15459d3a3b7b9960d074f3fefaec27becb07a5c070403b491b4682e5c5729013f05bdece0c107d86c7a0cd8e709ec2fbbf7c0ec11399c2b4f3d94704de4
    HEAD_REF develop
    PATCHES
        patches/0001-vcpkg-cmake-support.patch
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DBUILD_TESTING=OFF
        -DENABLE_LIBDEFLATE=ON
        -DLIBRCSC_BUILD_EXAMPLES=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/librcsc")
vcpkg_fixup_pkgconfig()

# Remove Autotools-style config wrapper scripts superseded by CMake config & pkg-config
file(REMOVE
    "${CURRENT_PACKAGES_DIR}/bin/librcsc-config"
    "${CURRENT_PACKAGES_DIR}/bin/librcscenv"
    "${CURRENT_PACKAGES_DIR}/debug/bin/librcsc-config"
    "${CURRENT_PACKAGES_DIR}/debug/bin/librcscenv"
)

vcpkg_copy_tools(
    TOOL_NAMES
        rclmscheduler
        rclmtableprinter
        rcg2csv
        rcg2txt
        rcgrenameteam
        rcgresultprinter
        rcgreverse
        rcgvalidator
        rcgverconv
        rcgversion
    AUTO_CLEAN
)

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
)

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/COPYING.LESSER")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
