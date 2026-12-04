# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Tune transmitter (unmodulated carrier -> librpitx clkgpio)
# ----------------------------------------------------------
add_executable(pitune pitune.cpp)
target_link_libraries(pitune
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pitune RUNTIME DESTINATION bin)
