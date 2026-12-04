# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# IQ transmitter (IQ samples -> librpitx iqdmasync)
# ----------------------------------------------------------
add_executable(pisendiq pisendiq.cpp)
target_link_libraries(pisendiq
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pisendiq RUNTIME DESTINATION bin)
