/**
 * @file hilbert.h
 * @brief Hilbert transform FIR filter for analytic signal generation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.03.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <vector>

#include "iq_sample.h"

namespace rpitx::dsp {
    /**
     * @brief Hilbert FIR transformer with Blackman window.
     *
     * Produces an analytic signal (I + jQ) from a real input.
     * The I channel is delayed to match the group delay of the
     * FIR Hilbert filter on the Q channel.
     *
     * The number of filter taps is specified at construction time,
     * allowing callers to trade precision/sidelobe suppression
     * against memory usage and group delay.
     *
     * @code
     * Hilbert hilbert{255};
     * auto iq{hilbert.process(sample)};
     * @endcode
     */
    class Hilbert {
    public:
        /**
         * @brief Default number of FIR filter taps.
         */
        static constexpr int DEFAULT_TAPS{255};

        /**
         * @brief Construct the Hilbert transformer and compute FIR coefficients.
         *
         * Coefficients use a Blackman window for sidelobe suppression.
         * Only odd-indexed taps (relative to center) are non-zero.
         *
         * @param taps Number of FIR filter taps (must be odd and >= 3).
         */
        explicit Hilbert(int taps = DEFAULT_TAPS);

        /**
         * @brief Get the group delay in samples ((taps - 1) / 2).
         * @return Group delay.
         */
        [[nodiscard]] int delay() const noexcept {
            return delay_;
        }

        /**
         * @brief Get the number of filter taps.
         * @return Tap count.
         */
        [[nodiscard]] int taps() const noexcept {
            return taps_;
        }

        /**
         * @brief Process a single input sample and produce an analytic signal pair.
         * @param in Real-valued input sample.
         * @return IqSample with delayed I and Hilbert-transformed Q.
         */
        [[nodiscard]] IqSample process(float in) noexcept;

    private:
        int taps_;                      ///< Number of FIR filter taps.
        int delay_;                     ///< Group delay in samples.
        std::vector<float> coeffs_;     ///< Hilbert FIR coefficients.
        std::vector<float> delayLine_;  ///< Circular buffer of the input: the I delay line and the Q FIR window.
        int pos_{};                     ///< Current write position in the circular buffer.
    };
}  // namespace rpitx::dsp
