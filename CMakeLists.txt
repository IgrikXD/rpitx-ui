# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

cmake_minimum_required(VERSION 3.26)
project(rpitx-ui
    VERSION 1.64
    DESCRIPTION "RF transmitter for Raspberry Pi with improved UI functionality, built with CMake."
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ----------------------------------------------------------
# Compiler version check
# ----------------------------------------------------------
# Floating-point std::from_chars (used in src/utils/cli/cli_common.cpp) requires
# libstdc++ >= 11, which ships with GCC 11+.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    if(CMAKE_CXX_COMPILER_VERSION VERSION_LESS 11)
        message(FATAL_ERROR
            "rpitx-ui requires GCC >= 11 (detected ${CMAKE_CXX_COMPILER_VERSION}). "
            "Floating-point std::from_chars is unsupported on older libstdc++. "
            "Upgrade the toolchain to GCC 11 or newer to build rpitx-ui!"
        )
    endif()
else()
    message(WARNING
        "rpitx-ui requires GCC >= 11. Detected compiler: "
        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}. "
        "Build may fail on floating-point std::from_chars."
    )
endif()

# ----------------------------------------------------------
# Target architecture check
# ----------------------------------------------------------
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm|aarch64)")
    message(FATAL_ERROR
        "rpitx-ui requires an ARM target architecture (arm / aarch64). "
        "Detected processor: ${CMAKE_SYSTEM_PROCESSOR}"
    )
endif()

# ----------------------------------------------------------
# Local third-party dependencies build configuration
# ----------------------------------------------------------
set(THIRD_PARTY_DIR "${CMAKE_BINARY_DIR}/third-party")
set(THIRD_PARTY_SOURCE_DIR "${THIRD_PARTY_DIR}/src")
set(THIRD_PARTY_INSTALL_DIR "${THIRD_PARTY_DIR}/install")

include(cmake/librpitx-build.cmake)

# ----------------------------------------------------------
# Test infrastructure
# ----------------------------------------------------------
# Tests are opt-in: production users running install.sh must not pay the
# GoogleTest FetchContent cost, but contributors building locally enable the
# suite via -DENABLE_TESTING=ON.
option(ENABLE_TESTING "Build unit tests for the shared utility libraries and the transmitter modules" OFF)
if(ENABLE_TESTING)
    enable_testing()
    include(cmake/googletest-build.cmake)
endif()

# ----------------------------------------------------------
# Compile options of the project code
# ----------------------------------------------------------
# Set behind the third-party includes, so that GoogleTest keeps its own options;
# optimization and -g come from CMAKE_BUILD_TYPE.
add_compile_options(
    -Wall
    -Wextra
)

add_subdirectory(src)

# ----------------------------------------------------------
# Install shell scripts to /usr/bin
# ----------------------------------------------------------
# Main UI entry point (installed as 'rpitx-ui')
install(PROGRAMS easytest.sh
    DESTINATION bin
    RENAME rpitx-ui
)

# UI-related scripts in the source root
install(PROGRAMS ft8menu.sh rtlmenu.sh DESTINATION bin)

# Helper scripts in the scripts/ subdirectory
add_subdirectory(scripts)
