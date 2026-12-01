# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Project-specific shared utility libraries
# ----------------------------------------------------------
add_subdirectory(utils)

# ----------------------------------------------------------
# Define targets for each rpitx-ui component
# ----------------------------------------------------------
# --- piam (audio file -> librpitx amdmasync, self-contained) ---
add_executable(piam
    piam/piam.cpp
    piam/am_processor.cpp
)
target_link_libraries(piam
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_dsp_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pichirp ---
add_executable(pichirp pichirp/pichirp.cpp)
target_link_libraries(pichirp
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pifmrds (audio file -> librpitx ngfmdmasync, self-contained) ---
add_executable(pifmrds
    pifmrds/pifmrds.cpp
    pifmrds/fmrds_processor.cpp
    pifmrds/rds_encoder.cpp
    pifmrds/rds_modulator.cpp
    pifmrds/rds_pulse.cpp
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

# --- pifoxhunt (transmitter code -> librpitx iqdmasync, self-contained) ---
add_executable(pifoxhunt pifoxhunt/pifoxhunt.cpp)
target_link_libraries(pifoxhunt
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_morse_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pifsq (text message -> librpitx ngfmdmasync, self-contained) ---
add_executable(pifsq
    pifsq/fsq_encoder.cpp
    pifsq/pifsq.cpp
)
target_link_libraries(pifsq
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pimorse ---
add_executable(pimorse pimorse/pimorse.cpp)
target_link_libraries(pimorse
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_morse_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pinfm (audio file -> librpitx ngfmdmasync, self-contained) ---
add_executable(pinfm
    pinfm/pinfm.cpp
    pinfm/nfm_processor.cpp
)
target_link_libraries(pinfm
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_dsp_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- piook (keying sequence -> librpitx ookburst, self-contained) ---
add_executable(piook
    piook/ook_sequence.cpp
    piook/piook.cpp
)
target_link_libraries(piook
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- piopera (callsign -> librpitx iqdmasync, self-contained) ---
add_executable(piopera
    piopera/opera_encoder.cpp
    piopera/piopera.cpp
)
target_link_libraries(piopera
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pipocsag (pager call -> librpitx ngfmdmasync, self-contained) ---
add_executable(pipocsag
    pipocsag/pipocsag.cpp
    pipocsag/pocsag_encoder.cpp
)
target_link_libraries(pipocsag
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pirfgen ---
add_executable(pirfgen
    pirfgen/pirfgen.cpp
    pirfgen/rfgen_processor.cpp
    pirfgen/generators/multitone_generator.cpp
    pirfgen/generators/noise_generator.cpp
    pirfgen/generators/sawtooth.cpp
    pirfgen/generators/sweep_generator.cpp
)
target_link_libraries(pirfgen
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pirtty (text message -> librpitx ngfmdmasync, self-contained) ---
add_executable(pirtty
    pirtty/baudot_encoder.cpp
    pirtty/pirtty.cpp
)
target_link_libraries(pirtty
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pisendiq (IQ samples -> librpitx iqdmasync, self-contained) ---
add_executable(pisendiq pisendiq/pisendiq.cpp)
target_link_libraries(pisendiq
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pispectrumpaint (PGM picture -> librpitx iqdmasync, self-contained) ---
add_executable(pispectrumpaint pispectrumpaint/pispectrumpaint.cpp)
target_link_libraries(pispectrumpaint
    PRIVATE
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_image_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pissb (audio file -> librpitx iqdmasync, self-contained) ---
add_executable(pissb
    pissb/pissb.cpp
    pissb/ssb_processor.cpp
)
target_link_libraries(pissb
    PRIVATE
        rpitx_audio_utils
        rpitx_cli_utils
        rpitx_clock_utils
        rpitx_dma_utils
        rpitx_dsp_utils
        rpitx_realtime_utils
        librpitx::librpitx
)

# --- pisstv (PPM picture -> librpitx ngfmdmasync, self-contained) ---
add_executable(pisstv
    pisstv/pisstv.cpp
    pisstv/sstv_encoder.cpp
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

# --- pitune (unmodulated carrier -> librpitx clkgpio, self-contained) ---
add_executable(pitune pitune/pitune.cpp)
target_link_libraries(pitune PRIVATE rpitx_cli_utils rpitx_clock_utils rpitx_realtime_utils librpitx::librpitx)

# ----------------------------------------------------------
# Optional targets (not used by easytest.sh directly)
# ----------------------------------------------------------
if(BUILD_OPTIONAL_TARGETS)
    # --- dvbrf (ARM32 assembly - only works on 32-bit ARM) ---
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm" AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
        add_executable(dvbrf
            dvb/dvbrf.cpp
            dvb/dvbs2arm_1v30.s
            dvb/dvbsenco8.s
            dvb/fec100.c
        )
        target_link_libraries(dvbrf PRIVATE librpitx::librpitx)
    else()
        message(STATUS "Skipping dvbrf target (requires aarch32 platform, current platform: ${CMAKE_SYSTEM_PROCESSOR})")
    endif()

    # --- pift8 ---
    add_executable(pift8 pift8/pift8.cpp)
    target_compile_options(pift8 PRIVATE -Wno-write-strings)
    target_link_libraries(pift8 PRIVATE ft8::ft8 librpitx::librpitx)
else()
    message(STATUS "Optional targets build disabled - skipping targets not used by easytest.sh")
endif()

# ----------------------------------------------------------
# Install compiled binaries to /usr/bin
# ----------------------------------------------------------
# Install required targets
set(INSTALL_TARGETS
    piam pichirp pifmrds pifoxhunt pifsq pimorse pinfm piook piopera
    pipocsag pirfgen pirtty pisendiq pispectrumpaint pissb pisstv pitune
)

# Install optional targets if they were built successfully
foreach(OPTIONAL_TARGET dvbrf pift8)
    if(TARGET ${OPTIONAL_TARGET})
        list(APPEND INSTALL_TARGETS ${OPTIONAL_TARGET})
    endif()
endforeach()

install(TARGETS ${INSTALL_TARGETS}
    RUNTIME DESTINATION bin
)

# ----------------------------------------------------------
# Install shell scripts to /usr/bin
# ----------------------------------------------------------
# Main UI entry point (installed as 'rpitx-ui')
install(PROGRAMS ${CMAKE_SOURCE_DIR}/easytest.sh
    DESTINATION bin
    RENAME rpitx-ui
)

# UI-related scripts in the source root
install(PROGRAMS ${CMAKE_SOURCE_DIR}/rtlmenu.sh DESTINATION bin)

if(BUILD_OPTIONAL_TARGETS)
    install(PROGRAMS ${CMAKE_SOURCE_DIR}/ft8menu.sh DESTINATION bin)
else()
    message(STATUS "Skipping ft8menu.sh installation (requires pift8 from optional targets)")
endif()

# Helper scripts in the scripts/ subdirectory
set(SCRIPTS_DIR_SCRIPTS
    fm2ssb.sh snap2spectrum.sh testam.sh testchirp.sh testfmrds.sh testfoxhunt.sh
    testfsq.sh testmorse.sh testnfm.sh testook.sh testopera.sh testpocsag.sh testrfgen.sh
    testrtty.sh testspectrum.sh testssb.sh testsstv.sh testtune.sh transponder.sh
)

foreach(SCRIPT ${SCRIPTS_DIR_SCRIPTS})
    install(PROGRAMS ${CMAKE_SOURCE_DIR}/scripts/${SCRIPT} DESTINATION bin)
endforeach()

# ----------------------------------------------------------
# Install resource files to /usr/share/rpitx-ui
# ----------------------------------------------------------
install(DIRECTORY ${CMAKE_SOURCE_DIR}/src/resources/
    DESTINATION share/rpitx-ui
)
