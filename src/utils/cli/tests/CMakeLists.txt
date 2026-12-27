# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Unit tests for the shared CLI parsing utility library
# ----------------------------------------------------------
add_executable(${LIBRARY_NAME}_tests
    test_crystal_error.cpp
    test_decimal_text.cpp
    test_parse_frequency.cpp
    test_parse_cli_app.cpp
    test_validators.cpp
)

target_link_libraries(${LIBRARY_NAME}_tests
    PRIVATE
        ${LIBRARY_NAME}
        rpitx_common_test_utils
        GTest::gtest
        GTest::gtest_main
)

gtest_discover_tests(${LIBRARY_NAME}_tests)

set_directory_properties(PROPERTIES LABELS "unit;cli")
