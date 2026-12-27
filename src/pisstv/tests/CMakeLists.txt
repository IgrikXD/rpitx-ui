# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Unit tests for the slow-scan television (SSTV) transmitter
# ----------------------------------------------------------
add_executable(${MODULE_NAME}_tests
    test_pisstv.cpp
    test_sstv_encoder.cpp
    test_sstv_mode.cpp
    test_tone_sampler.cpp
)

target_link_libraries(${MODULE_NAME}_tests
    PRIVATE
        ${MODULE_NAME}_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(${MODULE_NAME}_tests)

set_directory_properties(PROPERTIES LABELS "unit;${MODULE_NAME}")
