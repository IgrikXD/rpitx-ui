# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# WFM + RDS transmitter (audio file -> librpitx ngfmdmasync)
# ----------------------------------------------------------
add_executable(pifmrds
    fmrds_processor.cpp
    pifmrds.cpp
    rds_encoder.cpp
    rds_modulator.cpp
    rds_pulse.cpp
)
target_link_libraries(pifmrds
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_dsp_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pifmrds RUNTIME DESTINATION bin)
