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
# Executables that older versions built in place of the module directories
file(GLOB OLD_EXECUTABLES LIST_DIRECTORIES FALSE "${CMAKE_CURRENT_BINARY_DIR}/pi*")
if(OLD_EXECUTABLES)
    file(REMOVE ${OLD_EXECUTABLES})
endif()

add_subdirectory(piam)
add_subdirectory(pichirp)
add_subdirectory(pidvb)
add_subdirectory(pifmrds)
add_subdirectory(pifoxhunt)
add_subdirectory(pifsq)
add_subdirectory(pift8)
add_subdirectory(pimorse)
add_subdirectory(pinfm)
add_subdirectory(piook)
add_subdirectory(piopera)
add_subdirectory(pipocsag)
add_subdirectory(pirfgen)
add_subdirectory(pirtty)
add_subdirectory(pisendiq)
add_subdirectory(pispectrumpaint)
add_subdirectory(pissb)
add_subdirectory(pisstv)
add_subdirectory(pitune)

# ----------------------------------------------------------
# Install resource files to /usr/share/rpitx-ui
# ----------------------------------------------------------
install(DIRECTORY resources/
    DESTINATION share/rpitx-ui
)
