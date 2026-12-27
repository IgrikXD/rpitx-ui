/**
 * @file carrier_pll.cpp
 * @brief Carrier PLL setup implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "carrier_pll.h"

#include <cmath>
#include <iostream>
#include <string_view>

namespace rpitx::clock {
    namespace {
        /**
         * @brief Program the carrier PLL for a band and refuse the band the chosen divider does not keep clear of
         *        the integer steps, with the advice of the caller in front of the advice on the carrier.
         */
        void programForBand(clkgpio& clock, uint64_t frequency, double halfBandwidth, std::string_view advice) {
            const uint64_t pllFrequencyFactor{clock.pi_is_2711 ? 2U : 1U};
            const int guardBand{static_cast<int>(std::ceil(halfBandwidth * static_cast<double>(pllFrequencyFactor)))};
            choosePllDivider(clock, frequency, guardBand);
            // Stops the clock generator: a running one ignores a new divider. SetCenterFrequency starts it again.
            clock.SetPllNumber(clk_pllc, 0);
            clock.SetCenterFrequency(frequency, guardBand);
            // The band crosses an integer step where no divider was found that keeps it between two of them.
            if (crossesIntegerStep(clock, -halfBandwidth, halfBandwidth)) {
                std::string message{"the " + std::to_string(std::llround(2.0 * halfBandwidth)) +
                                    " Hz band crosses an integer step of the PLL multiplier at a " +
                                    std::to_string(frequency) +
                                    " Hz carrier, part of it would wrap by a whole step; use "};
                message += advice;
                // A band as wide as the distance between two steps holds one wherever the carrier lies.
                const bool wide{2.0 * halfBandwidth >= carrierStepHz(clock) * PLL_FRACTION_UNITS};
                message += wide ? "a higher carrier frequency" : "another carrier frequency";
                throw std::runtime_error{message};
            }

            if ((clock.gpioreg[CM_LOCK] & CM_LOCK_FLOCKC) == 0) {
                std::cerr << "[WARNING] The carrier PLL reports no lock; the carrier may be off frequency."
                          << std::endl;
            }
        }
    }  // namespace

    void checkCarrierPll(uint64_t frequency) {
        // A separate clock: ComputeBestLO writes no register, SetPllNumber sets the source its destructor writes back.
        clkgpio clock;
        clock.SetPllNumber(clk_pllc, 0);
        choosePllDivider(clock, frequency, 0);
    }

    void fitCarrierPll(clkgpio& clock, uint64_t frequency, double halfBandwidth) {
        if (crossesIntegerStep(clock, -halfBandwidth, halfBandwidth)) {
            programForBand(clock, frequency, halfBandwidth, "");
        }
    }

    void programCarrierPll(clkgpio& clock, uint64_t frequency, double halfBandwidth) {
        programForBand(clock, frequency, halfBandwidth, "a smaller bandwidth or ");
    }
}  // namespace rpitx::clock
