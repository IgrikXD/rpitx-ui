# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Project-specific shared utility libraries
# ----------------------------------------------------------
# Shared test utilities go first so the rpitx_common_test_utils INTERFACE
# target is already declared when per-utility test subdirectories link
# against it.
if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()

add_subdirectory(dsp)
add_subdirectory(audio)
add_subdirectory(cli)
add_subdirectory(clock)
add_subdirectory(dma)
add_subdirectory(image)
add_subdirectory(morse)
add_subdirectory(runtime)
add_subdirectory(ui)
