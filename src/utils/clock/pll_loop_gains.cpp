/**
 * @file pll_loop_gains.cpp
 * @brief Loop gains of the carrier PLL for the time of one transmission, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 17.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pll_loop_gains.h"

namespace rpitx::clock {
    namespace {
        /**
         * @brief GPIO that carries the carrier (GPCLK0).
         */
        constexpr int CARRIER_GPIO{4};

        /**
         * @brief Take the carrier PLL over for clock as the constructor of an engine does, and return clock.
         *
         * The DMA channel is taken over first, which stops the engine a killed transmitter has left running on it,
         * and the carrier GPIO becomes an input, which takes the clock generator it has left running off the air;
         * the advanced PLL mode then moves the core and SD card clocks away from the PLL and sets the PLL source and
         * MASH that the destructor of clock writes when it stops the clock generator.
         */
        clkgpio& takeOverCarrierPll(clkgpio& clock, int dmaChannel) {
            const ::dma channel{dmaChannel, 0, 0};
            clock.disableclk(CARRIER_GPIO);
            clock.SetAdvancedPllMode(true);
            return clock;
        }
    }  // namespace

    ScopedCarrierPllLoopGains::ScopedCarrierPllLoopGains(int dmaChannel)
        : gains_{takeOverCarrierPll(clock_, dmaChannel), CARRIER_PLL_LOOP_GAINS} {
    }

    ScopedCarrierPllLoopGains::~ScopedCarrierPllLoopGains() {
        clock_.disableclk(CARRIER_GPIO);
    }
}  // namespace rpitx::clock
