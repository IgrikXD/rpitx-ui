# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared test utility headers
# ----------------------------------------------------------
# Header-only library that exposes infrastructure shared across the unit-test
# binaries: a gtest fixture-mixin that captures stdout / stderr for the
# duration of a test (used by every test that asserts on user-visible
# diagnostics), helpers that drive parseArgs() / run() of a transmitter module
# with an inline argument list, and a stand-in for an active transmitter, next
# to which run() has to refuse. Test executables link this as an INTERFACE dep:
# the include directory propagates without an artifact of its own, together with
# the runtime library, whose lock file the stand-in locks.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_common_test_utils)

add_library(${LIBRARY_NAME} INTERFACE)
target_include_directories(${LIBRARY_NAME} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${LIBRARY_NAME} INTERFACE rpitx_runtime_utils)
