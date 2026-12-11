# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the FT8 transmitter
# ----------------------------------------------------------
add_executable(pift8_tests
    test_ft8_encoder.cpp
    test_ft8_message.cpp
    test_pift8.cpp
)

target_link_libraries(pift8_tests
    PRIVATE
        pift8_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pift8_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pift8")
