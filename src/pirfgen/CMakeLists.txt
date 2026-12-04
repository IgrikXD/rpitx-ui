# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# RFgen transmitter (noise, sweep or multitone signal -> librpitx ngfmdmasync)
# ----------------------------------------------------------
set(MODULE_NAME pirfgen)

add_executable(${MODULE_NAME}
    generators/multitone_generator.cpp
    generators/noise_generator.cpp
    generators/sawtooth.cpp
    generators/sweep_generator.cpp
    pirfgen.cpp
    rfgen_processor.cpp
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
