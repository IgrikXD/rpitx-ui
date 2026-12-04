# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# OOK transmitter (keying sequence -> librpitx ookburst)
# ----------------------------------------------------------
set(MODULE_NAME piook)

add_executable(${MODULE_NAME}
    ook_sequence.cpp
    piook.cpp
)
target_link_libraries(${MODULE_NAME}
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS ${MODULE_NAME} RUNTIME DESTINATION bin)
