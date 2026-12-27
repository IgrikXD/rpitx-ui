/**
 * @file polar_converter.h
 * @brief Conversion of IQ samples into the frequency / amplitude samples of the librpitx IQ engine.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace pisendiq {
    /**
     * @brief Number of amplitude levels of a keyed carrier: the drive strengths of the GPIO pads.
     */
    inline constexpr float AMPLITUDE_LEVELS{8.0F};

    /**
     * @brief Lowest magnitude that keys the carrier: half of the lowest amplitude level (1/16 of full scale).
     */
    inline constexpr float CARRIER_ON_MAGNITUDE{0.5F / AMPLITUDE_LEVELS};

    /**
     * @brief Sample of librpitx::iqdmasync in its frequency / amplitude mode.
     */
    struct PolarSample {
        float deviation{};  ///< Frequency deviation from the carrier in Hz.
        float level{};      ///< Amplitude level: 0 switches the carrier off, 1 to AMPLITUDE_LEVELS select its strength.
    };

    /**
     * @brief Converts IQ samples into polar samples.
     *
     * The carrier of the Raspberry Pi is a clock output: its phase follows the frequency of the samples
     * and its amplitude the drive strength of the GPIO pads. An IQ sample therefore becomes the frequency
     * deviation that turns the carrier from the phase of the previous sample to its own within one sample
     * period, and the amplitude level nearest to its magnitude: the strongest one for full scale, a
     * magnitude of 1, and for every magnitude above it. A sample too weak for the lowest level switches
     * the carrier off and leaves the phase where it was.
     *
     * @code
     * PolarConverter converter{48'000, 1.0F};
     * const PolarSample polar{converter.convert({0.5F, -0.5F})};
     * @endcode
     */
    class PolarConverter {
    public:
        /**
         * @brief Construct a converter for the given sample rate and gain.
         * @param sampleRate Sample rate of the IQ samples in Hz.
         * @param gain       Factor every sample is multiplied by.
         */
        PolarConverter(int sampleRate, float gain) noexcept
            : hertzPerRadian_{static_cast<float>(sampleRate / (2.0 * std::numbers::pi))}, gain_{gain} {
        }

        /**
         * @brief Convert the next IQ sample.
         * @param sample IQ sample: I in the real, Q in the imaginary part.
         */
        [[nodiscard]] PolarSample convert(std::complex<float> sample) noexcept {
            sample *= gain_;
            const float magnitude{std::abs(sample)};
            // A magnitude beyond the range of float keeps the carrier off like one too weak for it.
            if (std::isfinite(magnitude) == false) {
                return {.deviation = 0.0F, .level = 0.0F};
            }
            peak_ = std::max(peak_, magnitude);
            if (magnitude < CARRIER_ON_MAGNITUDE) {
                return {.deviation = 0.0F, .level = 0.0F};
            }
            // Phase step from the last sample that keyed the carrier, within (-pi, pi].
            const std::complex<float> direction{sample / magnitude};
            const float phaseStep{std::arg(direction * std::conj(reference_))};
            reference_ = direction;
            return {.deviation = phaseStep * hertzPerRadian_,
                    .level     = std::round(std::min(magnitude, 1.0F) * AMPLITUDE_LEVELS)};
        }

        /**
         * @brief Largest magnitude of the samples converted so far, the gain applied.
         */
        [[nodiscard]] float peak() const noexcept {
            return peak_;
        }

    private:
        float hertzPerRadian_;  ///< Frequency deviation of a phase step of one radian per sample.
        float gain_;
        std::complex<float> reference_{1.0F, 0.0F};  ///< Direction of the last sample that keyed the carrier.
        float peak_{0.0F};
    };
}  // namespace pisendiq
