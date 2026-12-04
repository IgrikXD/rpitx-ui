# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# SSTV transmitter (PPM picture -> librpitx ngfmdmasync)
# ----------------------------------------------------------
add_executable(pisstv
    pisstv.cpp
    sstv_encoder.cpp
)
target_link_libraries(pisstv
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_image_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pisstv RUNTIME DESTINATION bin)
