# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 10.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared DMA utility library
# ----------------------------------------------------------
# Provides the start and the stop of a librpitx DMA transmission: the first
# sample is the first one on the air instead of being lost in the start-up
# burst of the engine, every slot of the ring holds the idle sample until the
# input reaches it, and when the input has ended the samples still queued in
# the ring are played before the engine stops instead of being cut.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_dma_utils)

add_library(${LIBRARY_NAME} STATIC
    dma_transmission.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${LIBRARY_NAME} PUBLIC librpitx::librpitx)

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
