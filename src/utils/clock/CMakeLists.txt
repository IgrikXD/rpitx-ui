# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 10.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Shared clock utility library
# ----------------------------------------------------------
# Provides the carrier PLL setup shared by the transmitters: the settings
# librpitx would program although the board cannot run them are refused
# before the transmitter engine is constructed, a modulated band that
# crosses an integer step of the PLL multiplier is refused before the first
# sample, the transmitters that program the PLL themselves get its divider
# chosen for the whole modulated band, the frequency samples of an FM or
# IQ engine are delivered finer than the frequency step of the PLL
# (PllStepFeedback, header-only), and every transmission runs the PLL
# with the same loop gains and sets the ones it found again at its end
# (ScopedCarrierPllLoopGains).
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_clock_utils)

add_library(${LIBRARY_NAME} STATIC
    carrier_pll.cpp
    pll_loop_gains.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${LIBRARY_NAME} PUBLIC librpitx::librpitx)

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
