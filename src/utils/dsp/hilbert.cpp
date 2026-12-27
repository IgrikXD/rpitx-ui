/**
 * @file hilbert.cpp
 * @brief Hilbert transform FIR filter implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.03.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "hilbert.h"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace rpitx::dsp {
    namespace {

        /**
         * @brief Validate the FIR tap count for the Hilbert transformer.
         * @param taps Requested number of taps.
         * @return taps unchanged on success.
         * @throws std::invalid_argument When taps is even or smaller than 3.
         */
        int validateTaps(int taps) {
            if (taps < 3 || taps % 2 == 0) {
                throw std::invalid_argument("Hilbert tap count must be odd and >= 3");
            }
            return taps;
        }

    }  // namespace

    Hilbert::Hilbert(int taps)
        : taps_{validateTaps(taps)}, delay_{(taps_ - 1) / 2}, coeffs_(taps_, 0.0F), delayLine_(taps_, 0.0F) {
        // Hilbert FIR coefficients with Blackman window. Even-indexed taps
        // (relative to the centre) are zero by definition of the ideal Hilbert
        // response, leaving only odd-indexed taps to carry the 2/(pi*k) kernel.
        const float denom{static_cast<float>(taps_ - 1)};

        for (int n{0}; n < taps_; ++n) {
            const int k{n - delay_};

            if ((k & 1) == 0) {
                continue;
            }

            const float w{0.42F - (0.5F * std::cos(2.0F * std::numbers::pi_v<float> * static_cast<float>(n) / denom)) +
                          (0.08F * std::cos(4.0F * std::numbers::pi_v<float> * static_cast<float>(n) / denom))};
            coeffs_[n] = (2.0F / (std::numbers::pi_v<float> * static_cast<float>(k))) * w;
        }
    }

    IqSample Hilbert::process(float in) noexcept {
        delayLine_[pos_] = in;

        // FIR convolution for the Q channel (Hilbert-transformed), over every
        // second tap from the first one at an odd distance from the centre:
        // the taps between them are zero.
        const int firstTap{(delay_ + 1) % 2};
        float qAcc{0.0F};
        int idx{pos_ - firstTap};
        if (idx < 0) {
            idx += taps_;
        }
        for (int i{firstTap}; i < taps_; i += 2) {
            qAcc += coeffs_[i] * delayLine_[idx];
            idx -= 2;
            if (idx < 0) {
                idx += taps_;
            }
        }

        // I channel: delayed by delay_ samples to match the Hilbert group delay.
        idx = pos_ - delay_;
        if (idx < 0) {
            idx += taps_;
        }

        const IqSample result{
            .i = delayLine_[idx],
            .q = qAcc,
        };

        pos_ = (pos_ + 1) % taps_;

        return result;
    }
}  // namespace rpitx::dsp
