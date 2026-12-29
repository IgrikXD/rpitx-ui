/**
 * @file pll_step_feedback.h
 * @brief Frequency deviations finer than the frequency step of the carrier PLL.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 13.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

#include "carrier_pll.h"

namespace rpitx::clock {
    /**
     * @brief Carries the part of a frequency sample the carrier PLL cannot express into the next sample.
     *
     * The FM and IQ engines of librpitx round every frequency sample down to the
     * grid of the PLL fraction (carrierStepHz()): with divider 1 a carrier step of
     * 25.7 Hz on BCM2711 and of 36.6 Hz on the earlier SoCs, smaller with a larger
     * divider. The remainder of each sample is added to the next one (first-order
     * error feedback), so the deviation averaged over a run of samples follows the
     * requested one to a fraction of the step. Without a lowest deviation the
     * deviations must not be negative: the engine is never asked for less than
     * the unmodulated carrier.
     *
     * @tparam Clock clkgpio, or any type with its pi_is_2711, XOSC_FREQUENCY, PllFixDivider, Getppm() and
     *               GetMasterFrac().
     *
     * @code
     * PllStepFeedback<clkgpio> stepFeedback{dma, 2'300.0F};
     * stepFeedback.apply(samples);
     * dma.SetFrequencySamples(samples.data(), samples.size());
     * @endcode
     */
    template <typename Clock>
    class PllStepFeedback {
    public:
        /**
         * @brief Distance beyond the deviations of the samples that is kept clear for the requests, in Hz.
         *
         * A request exceeds a deviation by up to about one step; a second step is the reserve.
         *
         * @param clock Carrier clock, set up for its carrier.
         */
        [[nodiscard]] static double requestMarginHz(const Clock& clock) noexcept {
            return 2.0 * carrierStepHz(clock);
        }

        /**
         * @brief Construct the feedback for the carrier clock of an FM or IQ engine.
         *
         * The range kept clear for the requests reaches requestMarginHz() above maxDeviation and as far
         * below a negative minDeviation. Without a negative minDeviation no request falls below the
         * carrier. The carrier is refused when that range crosses an integer step of the PLL multiplier
         * (crossesIntegerStep()).
         *
         * @param clock        Carrier clock, set up for its carrier.
         * @param maxDeviation Highest frequency deviation of the samples in Hz.
         * @param minDeviation Lowest frequency deviation of the samples in Hz: 0, or a negative one for
         *                     samples to both sides of the carrier.
         *
         * @throws std::runtime_error when a request would cross an integer step of the PLL multiplier.
         */
        PllStepFeedback(Clock& clock, float maxDeviation, float minDeviation = 0.0F)
            : clock_{clock}, stepHz_{carrierStepHz(clock)}, idleFraction_{clock.GetMasterFrac(0.0)} {
            const double requestMargin{requestMarginHz(clock)};
            const double maxRequest{static_cast<double>(maxDeviation) + requestMargin};
            if (minDeviation < 0.0F) {
                minRequest_ = static_cast<double>(minDeviation) - requestMargin;
            }
            if (crossesIntegerStep(clock, minRequest_, maxRequest)) {
                const std::string range{minDeviation < 0.0F ? std::to_string(std::llround(minDeviation)) + " to " +
                                                                  std::to_string(std::llround(maxDeviation))
                                                            : "up to " + std::to_string(std::llround(maxDeviation))};
                throw std::runtime_error{"a frequency deviation of " + range +
                                         " Hz crosses an integer step of the PLL multiplier at this carrier and would "
                                         "wrap by a whole step; use another carrier frequency"};
            }
        }

        /**
         * @brief Replace every frequency sample by the deviation to request from the engine for it.
         * @param samples Frequency deviations in Hz, each within [minDeviation, maxDeviation].
         */
        void apply(std::span<float> samples) {
            for (float& sample: samples) {
                const double wanted{static_cast<double>(sample) + remainder_};
                sample = static_cast<float>(std::max(wanted, minRequest_));
                const double fractionUnits{static_cast<double>(clock_.GetMasterFrac(sample)) -
                                           static_cast<double>(idleFraction_)};
                remainder_ = wanted - (fractionUnits * stepHz_);
            }
        }

    private:
        Clock& clock_;
        double stepHz_;               ///< Carrier frequency change of one unit of the PLL fraction.
        std::uint32_t idleFraction_;  ///< PLL fraction of the unmodulated carrier.
        double minRequest_{0.0};      ///< Lowest deviation requested from the engine, in Hz.
        double remainder_{0.0};       ///< Deviation requested so far that the engine has not delivered, in Hz.
    };
}  // namespace rpitx::clock
