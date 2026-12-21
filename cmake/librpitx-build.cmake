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
set(LIBRPITX_CORE_CLOCK_PATCH "${CMAKE_CURRENT_LIST_DIR}/patches/librpitx-core-clock.patch")
file(SHA256 "${LIBRPITX_CORE_CLOCK_PATCH}" LIBRPITX_CORE_CLOCK_PATCH_SHA256)
set(LIBRPITX_CARRIER_DIVIDER_PATCH "${CMAKE_CURRENT_LIST_DIR}/patches/librpitx-carrier-divider.patch")
file(SHA256 "${LIBRPITX_CARRIER_DIVIDER_PATCH}" LIBRPITX_CARRIER_DIVIDER_PATCH_SHA256)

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
    # Keeps the core clock and carriers up to 600 MHz of BCM2711 at their rates; the checkout lets the patches reapply.
    PATCH_COMMAND "${GIT_EXECUTABLE}" checkout -- .
        COMMAND "${GIT_EXECUTABLE}" apply "${LIBRPITX_CORE_CLOCK_PATCH}"
        COMMAND "${GIT_EXECUTABLE}" apply "${LIBRPITX_CARRIER_DIVIDER_PATCH}"
        # A changed patch changes the step at the next configure, so that it runs again in an existing build tree.
        COMMAND "${CMAKE_COMMAND}" -E echo "[PATCH] librpitx core clock ${LIBRPITX_CORE_CLOCK_PATCH_SHA256}"
        COMMAND "${CMAKE_COMMAND}" -E echo "[PATCH] librpitx carrier divider ${LIBRPITX_CARRIER_DIVIDER_PATCH_SHA256}"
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
