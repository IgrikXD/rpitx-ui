# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 05.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Unit tests for the shared DSP utility library
# ----------------------------------------------------------
add_executable(${LIBRARY_NAME}_tests
    test_agc.cpp
    test_biquad.cpp
    test_hilbert.cpp
    test_iq_sample.cpp
)

target_link_libraries(${LIBRARY_NAME}_tests
    PRIVATE
        ${LIBRARY_NAME}
        GTest::gtest
        GTest::gtest_main
)

# CTest integration: discover each TEST/TEST_P/TEST_F as an individual ctest
# entry so a failing case is reported by name instead of being lumped under
# the whole binary.
gtest_discover_tests(${LIBRARY_NAME}_tests)

set_directory_properties(PROPERTIES LABELS "unit;dsp")
