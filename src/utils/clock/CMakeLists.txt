# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 10.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared clock utility library
# ----------------------------------------------------------
# Provides the carrier PLL setup shared by the transmitters: a carrier
# without a PLL setting is refused before the transmitter engine is
# constructed, a modulated band that crosses an integer step of the PLL
# multiplier is refused before the first sample, the transmitters that
# program the PLL themselves get its divider chosen for the whole
# modulated band and those that modulate a band around the carrier of an
# engine get it chosen again where the divider of the engine puts an
# integer step into that band, the frequency samples of an FM or
# IQ engine are delivered finer than the frequency step of the PLL
# (PllStepFeedback, header-only), every transmission runs the PLL
# with the same loop gains and sets the ones it found again at its end
# (ScopedCarrierPllLoopGains), and the carrier and the sample rate are
# corrected for the crystal error of the board, given for one
# transmission or stored for the board (applyCrystalError).
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_clock_utils)

add_library(${LIBRARY_NAME} STATIC
    carrier_pll.cpp
    crystal_correction.cpp
    pll_loop_gains.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${LIBRARY_NAME}
    PUBLIC
        librpitx::librpitx
    PRIVATE
        rpitx_cli_utils
)

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
