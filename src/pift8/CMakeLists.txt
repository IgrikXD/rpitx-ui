# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# FT8 transmitter (text message -> librpitx iqdmasync)
# ----------------------------------------------------------
add_executable(pift8
    ft8_encoder.cpp
    ft8_message.cpp
    pift8.cpp
)
target_link_libraries(pift8
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pift8 RUNTIME DESTINATION bin)
