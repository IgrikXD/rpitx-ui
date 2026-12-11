# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the sinusoidal FM chirp transmitter
# ----------------------------------------------------------
add_executable(pichirp_tests
    test_chirp_generator.cpp
    test_pichirp.cpp
)

target_link_libraries(pichirp_tests
    PRIVATE
        pichirp_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pichirp_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pichirp")
