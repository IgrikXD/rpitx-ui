# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Morse transmitter (text message -> librpitx ookburst)
# ----------------------------------------------------------
add_executable(pimorse pimorse.cpp)
target_link_libraries(pimorse
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_morse_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pimorse RUNTIME DESTINATION bin)
