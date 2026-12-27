/**
 * @file chirp_generator.h
 * @brief Sinusoidal frequency sweep of the chirp transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cmath>
#include <numbers>
#include <span>

namespace pichirp {
    /**
     * @brief Sinusoidal sweep of the carrier frequency: the frequency deviation of every sample, one cycle of
     *        the sweep every periodSamples samples.
     */
    class ChirpGenerator {
    public:
        /**
         * @param bandwidth     RF bandwidth in Hz: the sweep reaches bandwidth / 2 either side of the carrier.
         * @param periodSamples Samples of one cycle of the sweep, at least 1.
         */
        ChirpGenerator(float bandwidth, int periodSamples) noexcept
            : deviation_{bandwidth * 0.5F},
              phaseStep_{2.0 * std::numbers::pi_v<double> / static_cast<double>(periodSamples)},
              periodSamples_{periodSamples} {
        }

        /**
         * @brief Fill samples with the next frequency deviations of the sweep in Hz.
         */
        void fill(std::span<float> samples) noexcept {
            for (auto& sample: samples) {
                sample = static_cast<float>(deviation_ * std::sin(phaseStep_ * count_));
                if (++count_ >= periodSamples_) {
                    count_ = 0;
                }
            }
        }

    private:
        /**
         * @brief Peak frequency deviation in Hz (half the requested bandwidth, symmetric around carrier).
         */
        float deviation_;

        /**
         * @brief Phase advance per sample in radians.
         *
         * Phase math stays in double so that count -> angle retains full precision even for
         * long sweeps (float loses integer precision above 2^24 ~= 16.8 M).
         */
        double phaseStep_;

        int periodSamples_;
        int count_{0};
    };
}  // namespace pichirp
