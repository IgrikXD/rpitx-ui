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
# rpitx-ui transmitter modules
# ----------------------------------------------------------
# Executables that older versions built in place of the module directories
file(GLOB OLD_EXECUTABLES LIST_DIRECTORIES FALSE "${CMAKE_CURRENT_BINARY_DIR}/pi*")
if(OLD_EXECUTABLES)
    file(REMOVE ${OLD_EXECUTABLES})
endif()

add_subdirectory(piam)            # AM transmitter
add_subdirectory(pichirp)         # Chirp transmitter
add_subdirectory(pidvb)           # DVB transmitter
add_subdirectory(pifmrds)         # WFM + RDS transmitter
add_subdirectory(pifoxhunt)       # Foxhunt transmitter
add_subdirectory(pifsq)           # FSQ transmitter
add_subdirectory(pift8)           # FT8 transmitter
add_subdirectory(pimorse)         # Morse transmitter
add_subdirectory(pinfm)           # NFM transmitter
add_subdirectory(piook)           # OOK transmitter
add_subdirectory(piopera)         # Opera transmitter
add_subdirectory(pipocsag)        # POCSAG transmitter
add_subdirectory(pirfgen)         # RFgen transmitter
add_subdirectory(pirtty)          # RTTY transmitter
add_subdirectory(pisendiq)        # IQ transmitter
add_subdirectory(pispectrumpaint) # Spectrum transmitter
add_subdirectory(pissb)           # SSB transmitter
add_subdirectory(pisstv)          # SSTV transmitter
add_subdirectory(pitune)          # Tune transmitter

# ----------------------------------------------------------
# Install resource files to /usr/share/rpitx-ui
# ----------------------------------------------------------
install(DIRECTORY resources/
    DESTINATION share/rpitx-ui
)
