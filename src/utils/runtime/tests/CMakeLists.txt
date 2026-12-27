# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 06.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Unit tests for the shared runtime utility library
# ----------------------------------------------------------
add_executable(${LIBRARY_NAME}_tests
    test_flush_to_zero.cpp
    test_realtime_scheduling.cpp
    test_stop_signals.cpp
    test_transmitter_lock.cpp
)

target_link_libraries(${LIBRARY_NAME}_tests
    PRIVATE
        ${LIBRARY_NAME}
        rpitx_dsp_utils
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(${LIBRARY_NAME}_tests)

set_directory_properties(PROPERTIES LABELS "unit;runtime")
