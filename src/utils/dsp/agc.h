/**
 * @file agc.h
 * @brief Fast automatic gain control (AGC) for IQ and real-valued audio signals.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.03.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

#include "iq_sample.h"

namespace rpitx::dsp {
    /**
     * @brief Configuration parameters for the AGC.
     *
     * All fields must be explicitly provided - no domain-specific defaults.
     *
     * @code
     * Agc agc{{.target = 0.8F, .attack = 0.1F, .decay = 0.001F,
     *          .initialEnvelope = 1e-4F, .maxGain = 10.0F, .gate = 0.003F}};
     * @endcode
     */
    struct AgcConfig {
        float target{};           ///< Target output amplitude.
        float attack{};           ///< Envelope attack coefficient (fast response to level increase).
        float decay{};            ///< Envelope decay coefficient (slow response to level decrease).
        float initialEnvelope{};  ///< Initial envelope estimate.
        float maxGain{};          ///< Upper bound of the gain (>= 1).
        float gate{};             ///< Magnitude below which the envelope holds instead of decaying (>= 0).
    };

    /**
     * @brief Whether an Agc accepts config: a gain limit of at least 1 and a gate of at least 0, neither of them a NaN.
     */
    [[nodiscard]] constexpr bool isValid(const AgcConfig& config) noexcept {
        return config.maxGain >= 1.0F && config.gate >= 0.0F;
    }

    /**
     * @brief Fast envelope-tracking AGC for IQ sample pairs or scalar audio samples.
     *
     * Tracks the signal envelope with asymmetric attack/decay smoothing
     * and applies gain to maintain a constant output amplitude. While the
     * input magnitude stays below the gate the envelope holds, so a pause does
     * not raise the gain and amplify whatever noise the pause contains; the
     * gain never exceeds maxGain. The internal envelope state is shared
     * between the IQ and scalar overloads, so a single instance is intended
     * to be used for one signal domain at a time.
     *
     * @code
     * Agc agc{{.target = 0.8F, .attack = 0.1F, .decay = 0.001F,
     *          .initialEnvelope = 1e-4F, .maxGain = 10.0F, .gate = 0.003F}};
     * auto normalized{agc.process(iq)};
     * @endcode
     */
    class Agc {
    public:
        /**
         * @brief Envelope magnitude below which updateGain() clamps to unity instead of dividing
         *        by the near-zero envelope, keeping the gain finite when no signal is present.
         */
        static constexpr float ENVELOPE_FLOOR{1e-6F};

        /**
         * @brief Construct an AGC with the given configuration.
         * @param config AGC parameters.
         * @throws std::invalid_argument when isValid(config) is false.
         */
        explicit Agc(AgcConfig config)
            : target_{config.target},
              attack_{config.attack},
              decay_{config.decay},
              maxGain_{config.maxGain},
              gate_{config.gate},
              env_{config.initialEnvelope} {
            if (isValid(config) == false) {
                throw std::invalid_argument{
                    "Agc: maxGain must be at least 1 and the gate must not be negative, got maxGain " +
                    std::to_string(config.maxGain) + ", gate " + std::to_string(config.gate)};
            }
        }

        /**
         * @brief Apply AGC to an IQ sample pair.
         * @param sample Input IQ sample.
         * @return Gain-adjusted IQ sample.
         */
        [[nodiscard]] IqSample process(IqSample sample) noexcept {
            const float gain{updateGain(std::hypot(sample.i, sample.q))};
            return {
                .i = sample.i * gain,
                .q = sample.q * gain,
            };
        }

        /**
         * @brief Apply AGC to a real-valued audio sample.
         * @param sample Input scalar sample.
         * @return Gain-adjusted scalar sample.
         */
        [[nodiscard]] float process(float sample) noexcept {
            return sample * updateGain(std::abs(sample));
        }

        /**
         * @brief Advance the envelope estimate from an externally-computed
         *        magnitude and return the gain to apply.
         *
         * Use this when a single shared gain must be applied to several
         * correlated channels (e.g. stereo L / R driven from max(|L|, |R|)
         * so the inter-channel level relationship is preserved). Each call
         * advances the envelope state exactly as the process() overloads do,
         * so do not mix updateGain() and process() calls on the same instance
         * within one sample step.
         *
         * @param mag Current sample magnitude (|i+jq| for IQ, |x| for scalar,
         *            max(|L|, |R|) for shared-gain stereo). Must be >= 0.
         * @return Gain factor target / env, at most maxGain, and 1.0 when env
         *         is near zero.
         */
        [[nodiscard]] float updateGain(float mag) noexcept {
            // Asymmetric attack/decay envelope tracker; below the gate the envelope does not decay.
            if (mag > env_) {
                env_ += attack_ * (mag - env_);
            } else if (mag >= gate_) {
                env_ += decay_ * (mag - env_);
            }

            if (env_ > ENVELOPE_FLOOR) {
                return std::min(target_ / env_, maxGain_);
            }
            return 1.0F;
        }

    private:
        float target_;   ///< Target output amplitude.
        float attack_;   ///< Envelope attack coefficient.
        float decay_;    ///< Envelope decay coefficient.
        float maxGain_;  ///< Upper bound of the gain.
        float gate_;     ///< Magnitude below which the envelope holds.
        float env_;      ///< Current envelope estimate.
    };
}  // namespace rpitx::dsp
