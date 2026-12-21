# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.03.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

include(ExternalProject)

find_program(MAKE_EXECUTABLE NAMES make REQUIRED)
find_package(Git REQUIRED)
find_package(Threads REQUIRED)

set(LIBRPITX_INSTALL_DIR "${THIRD_PARTY_INSTALL_DIR}/librpitx")
set(LIBRPITX_LIBRARY "${LIBRPITX_INSTALL_DIR}/lib/librpitx.a")

# --git-dir skips the ownership check of Git, which stops root in a source tree cloned by a normal user.
set(LIBRPITX_GIT "${GIT_EXECUTABLE}" --git-dir=.git)

# Every patch of the directory is applied, in the order of the file names.
file(GLOB LIBRPITX_PATCHES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/patches/librpitx/*.patch")
if(NOT LIBRPITX_PATCHES)
    message(FATAL_ERROR "No librpitx patches found in ${CMAKE_CURRENT_LIST_DIR}/patches/librpitx")
endif()
foreach(LIBRPITX_PATCH IN LISTS LIBRPITX_PATCHES)
    cmake_path(GET LIBRPITX_PATCH STEM LIBRPITX_PATCH_NAME)
    file(SHA256 "${LIBRPITX_PATCH}" LIBRPITX_PATCH_SHA256)
    list(APPEND LIBRPITX_PATCH_COMMANDS
        COMMAND ${LIBRPITX_GIT} apply "${LIBRPITX_PATCH}"
        # A changed patch changes the step at the next configure, so that it runs again in an existing build tree.
        COMMAND "${CMAKE_COMMAND}" -E echo "[PATCH] librpitx ${LIBRPITX_PATCH_NAME} ${LIBRPITX_PATCH_SHA256}"
    )
endforeach()

file(MAKE_DIRECTORY
    "${LIBRPITX_INSTALL_DIR}/include/librpitx"
    "${LIBRPITX_INSTALL_DIR}/lib"
)

# Build only librpitx.a (skip librpitx.so, which we don't link against) and
# delegate header/archive layout to the upstream `install` target via PREFIX.
ExternalProject_Add(librpitx
    PREFIX "${THIRD_PARTY_DIR}/librpitx"
    GIT_REPOSITORY "https://github.com/F5OEO/librpitx"
    GIT_TAG "f01bdb64bcdb6207f448379193bc0a8accb9aa22"
    # We pin a known-good commit because upstream is effectively unmaintained.
    # UPDATE_DISCONNECTED avoids automatic update attempts against the remote.
    UPDATE_DISCONNECTED TRUE
    # An update reuses the build directory, so the patches of the earlier version and their objects are removed first.
    PATCH_COMMAND ${LIBRPITX_GIT} checkout -- .
        COMMAND ${LIBRPITX_GIT} clean -fdxq
        ${LIBRPITX_PATCH_COMMANDS}
    SOURCE_DIR "${THIRD_PARTY_SOURCE_DIR}/librpitx"
    BUILD_IN_SOURCE TRUE
    CONFIGURE_COMMAND ""
    BUILD_COMMAND "${MAKE_EXECUTABLE}" -C "<SOURCE_DIR>/src" librpitx.a
    INSTALL_COMMAND "${MAKE_EXECUTABLE}" -C "<SOURCE_DIR>/src" install "PREFIX=${LIBRPITX_INSTALL_DIR}"
    BUILD_BYPRODUCTS "<SOURCE_DIR>/src/librpitx.a"
    INSTALL_BYPRODUCTS "${LIBRPITX_LIBRARY}"
)

add_library(librpitx::librpitx STATIC IMPORTED GLOBAL)
set_target_properties(librpitx::librpitx PROPERTIES
    IMPORTED_LOCATION "${LIBRPITX_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${LIBRPITX_INSTALL_DIR}/include"
    INTERFACE_LINK_LIBRARIES "m;rt;Threads::Threads"
)
add_dependencies(librpitx::librpitx librpitx)
