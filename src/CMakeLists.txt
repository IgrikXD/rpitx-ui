# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 15.05.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Source code compile options
# ----------------------------------------------------------
# Optimization handled by CMAKE_BUILD_TYPE
add_compile_options(
    -Wall
    -Wextra
    -Wimplicit-fallthrough
    -Wtype-limits
)

# ----------------------------------------------------------
# Project-specific shared utility libraries
# ----------------------------------------------------------
add_subdirectory(utils)

# ----------------------------------------------------------
# rpitx-ui transmitter modules
# ----------------------------------------------------------
# Executables that older versions built in place of the module directories
file(GLOB OLD_EXECUTABLES LIST_DIRECTORIES FALSE "${CMAKE_CURRENT_BINARY_DIR}/pi*")
if(OLD_EXECUTABLES)
    file(REMOVE ${OLD_EXECUTABLES})
endif()

add_subdirectory(piam)            # AM audio
add_subdirectory(pichirp)         # Moving carrier (chirp)
add_subdirectory(pidvb)           # DVB digital television
add_subdirectory(pifmrds)         # WFM audio with RDS
add_subdirectory(pifoxhunt)       # Fox hunting (ARDF) transmitter
add_subdirectory(pifsq)           # FSQ text message
add_subdirectory(pift8)           # FT8 message
add_subdirectory(pimorse)         # Morse code (CW) message
add_subdirectory(pinfm)           # NFM audio
add_subdirectory(piook)           # On-off keying (OOK) sequence
add_subdirectory(piopera)         # Opera callsign beacon
add_subdirectory(pipocsag)        # POCSAG pager call
add_subdirectory(pirfgen)         # Wideband RF generator signal
add_subdirectory(pirtty)          # RTTY text message
add_subdirectory(pisendiq)        # IQ samples
add_subdirectory(pispectrumpaint) # Picture painted on the spectrum
add_subdirectory(pissb)           # SSB audio
add_subdirectory(pisstv)          # SSTV picture
add_subdirectory(pitune)          # Unmodulated carrier

# ----------------------------------------------------------
# Install resource files to /usr/share/rpitx-ui
# ----------------------------------------------------------
install(DIRECTORY resources/
    DESTINATION share/rpitx-ui
)
