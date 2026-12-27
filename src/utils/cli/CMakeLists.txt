# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared CLI parsing utility library
# ----------------------------------------------------------
# Provides the command-line front-end shared by every migrated transmitter
# binary: a thin CLI11 wrapper that routes help to stdout and parse errors
# to stderr, a frequency parser that accepts decimal and scientific notation
# resolving to integer Hz, the parser of the crystal error of the board,
# reusable CLI11 validators bound to a uniform ParseResult outcome enum,
# and the decimal text of the numbers that the transmitters print together
# with the parser of a decimal number.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_cli_utils)

find_package(CLI11 CONFIG REQUIRED)
add_library(${LIBRARY_NAME} STATIC
    cli_common.cpp
    cli_crystal_error.cpp
    cli_decimal_text.cpp
    cli_validators.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${LIBRARY_NAME} PUBLIC CLI11::CLI11)

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
