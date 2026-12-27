# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 09.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared image utility library
# ----------------------------------------------------------
# Provides the picture front-end shared by the picture-transmitting binaries:
# a streaming reader for binary PGM (P5) grayscale and PPM (P6) color images
# (PnmReader) that accepts a file or stdin, 8- and 16-bit samples, and streams
# of concatenated images, so the binaries parse a trivial text header instead
# of linking an image-decoding library - ImageMagick converts the user's
# picture up front.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_image_utils)

add_library(${LIBRARY_NAME} STATIC
    pnm_reader.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
