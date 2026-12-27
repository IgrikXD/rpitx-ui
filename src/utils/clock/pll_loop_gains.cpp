/**
 * @file pll_loop_gains.cpp
 * @brief Loop gains of the carrier PLL for the time of one transmission, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 17.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "pll_loop_gains.h"

namespace rpitx::clock {
    namespace {
        /**
         * @brief Take the carrier PLL over for clock as the constructor of an engine does, and return clock.
         *
         * The DMA channel is taken over first, which stops the engine a killed transmitter has left running on it;
         * the advanced PLL mode then moves the core and SD card clocks away from the PLL and sets the PLL source and
         * MASH that the destructor of clock writes when it stops the clock generator.
         */
        clkgpio& takeOverCarrierPll(clkgpio& clock, int dmaChannel) {
            const ::dma channel{dmaChannel, 0, 0};
            clock.SetAdvancedPllMode(true);
            return clock;
        }
    }  // namespace

    ScopedCarrierPllLoopGains::ScopedCarrierPllLoopGains(int dmaChannel)
        : gains_{takeOverCarrierPll(clock_, dmaChannel), CARRIER_PLL_LOOP_GAINS} {
    }
}  // namespace rpitx::clock
