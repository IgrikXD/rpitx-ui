# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the wideband RF generator transmitter
# ----------------------------------------------------------
add_executable(pirfgen_tests
    test_pirfgen.cpp
    test_rfgen_processor.cpp
)

target_link_libraries(pirfgen_tests
    PRIVATE
        pirfgen_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pirfgen_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pirfgen")
