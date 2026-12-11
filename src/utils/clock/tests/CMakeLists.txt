# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 10.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the shared clock utility library
# ----------------------------------------------------------
add_executable(rpitx_clock_utils_tests
    test_carrier_pll.cpp
    test_pll_step_feedback.cpp
)

target_link_libraries(rpitx_clock_utils_tests
    PRIVATE
        rpitx_clock_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(rpitx_clock_utils_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;clock")
