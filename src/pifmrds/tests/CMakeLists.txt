# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the wide-band FM with RDS transmitter
# ----------------------------------------------------------
add_executable(pifmrds_tests
    test_fmrds_processor.cpp
    test_pifmrds.cpp
    test_rds_encoder.cpp
    test_rds_modulator.cpp
    test_rds_pulse.cpp
)

target_link_libraries(pifmrds_tests
    PRIVATE
        pifmrds_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pifmrds_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pifmrds")
