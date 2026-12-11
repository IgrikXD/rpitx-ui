# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the radioteletype (RTTY) transmitter
# ----------------------------------------------------------
add_executable(pirtty_tests
    test_baudot_encoder.cpp
    test_pirtty.cpp
)

target_link_libraries(pirtty_tests
    PRIVATE
        pirtty_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pirtty_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pirtty")
