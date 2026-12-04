# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# NFM transmitter (audio file -> librpitx ngfmdmasync)
# ----------------------------------------------------------
set(MODULE_NAME pinfm)

add_executable(${MODULE_NAME}
    nfm_processor.cpp
    pinfm.cpp
)
target_link_libraries(${MODULE_NAME}
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_dsp_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS ${MODULE_NAME} RUNTIME DESTINATION bin)
