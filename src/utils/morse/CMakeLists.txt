# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 25.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared Morse code utility library
# ----------------------------------------------------------
# Provides the Morse code of the Morse-keying binaries: the table of the
# characters (letters, digits, space and punctuation), the conversion of a
# character into the on-off keying symbols of its dits, dahs and gaps, and the
# length of a symbol at a speed in words per minute.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_morse_utils)

add_library(${LIBRARY_NAME} STATIC
    morse_encoder.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
