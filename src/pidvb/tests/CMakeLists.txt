# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 11.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Unit tests for the digital television (DVB-S / DVB-S2) transmitter
# ----------------------------------------------------------
add_executable(pidvb_tests
    test_dvb_encoder.cpp
    test_dvbs2_code_rate.cpp
    test_dvbs2_encoder.cpp
    test_dvbs_encoder.cpp
    test_pidvb.cpp
    test_qpsk_modulator.cpp
    test_ts_source.cpp
)

target_link_libraries(pidvb_tests
    PRIVATE
        pidvb_lib
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(pidvb_tests)

# Labels of every test of this directory: gtest_discover_tests would keep the first one only
set_directory_properties(PROPERTIES LABELS "unit;pidvb")
