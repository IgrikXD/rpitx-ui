# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Wideband RF generator signal via librpitx ngfmdmasync
# ----------------------------------------------------------
set(MODULE_NAME pirfgen)

# Everything but main(), linked by the binary and by its unit tests
add_library(${MODULE_NAME}_lib STATIC
    generators/multitone_generator.cpp
    generators/noise_generator.cpp
    generators/sawtooth.cpp
    generators/sweep_generator.cpp
    pirfgen.cpp
    rfgen_processor.cpp
)
target_include_directories(${MODULE_NAME}_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${MODULE_NAME}_lib
    PUBLIC
        rpitx_cli_utils
    PRIVATE
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_runtime_utils
        librpitx::librpitx
)

add_executable(${MODULE_NAME}
    main.cpp
)
target_link_libraries(${MODULE_NAME} PRIVATE ${MODULE_NAME}_lib)

install(TARGETS ${MODULE_NAME} RUNTIME DESTINATION bin)

# UI script of the module (installed as '<module>-ui')
install(PROGRAMS ${MODULE_NAME}-ui.sh
    DESTINATION bin
    RENAME ${MODULE_NAME}-ui
)

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
