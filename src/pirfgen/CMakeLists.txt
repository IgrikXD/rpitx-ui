# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# RFgen transmitter (noise, sweep or multitone signal -> librpitx ngfmdmasync)
# ----------------------------------------------------------
add_executable(pirfgen
    generators/multitone_generator.cpp
    generators/noise_generator.cpp
    generators/sawtooth.cpp
    generators/sweep_generator.cpp
    pirfgen.cpp
    rfgen_processor.cpp
)
target_link_libraries(pirfgen
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

install(TARGETS pirfgen RUNTIME DESTINATION bin)
