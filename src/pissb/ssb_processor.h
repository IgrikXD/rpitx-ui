/**
 * @file ssb_processor.h
 * @brief Single-sideband (SSB) modulation processor.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.03.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstdint>

#include "agc.h"
#include "biquad.h"
#include "hilbert.h"
#include "iq_sample.h"

/**
 * @brief SSB sideband selection mode.
 */
enum class SsbMode : uint8_t {
    USB,  ///< Upper sideband.
    LSB   ///< Lower sideband.
};

/**
 * @brief Streaming SSB modulator with bandpass filtering and AGC.
 *
 * Processes normalized float audio into analytic IQ output
 * suitable for RF transmission via librpitx IQ DMA.
 *
 * DSP chain: HPF 300 Hz -> LPF 3000 Hz -> Hilbert transform -> AGC.
 *
 * @code
 * SsbProcessor ssb{SsbMode::USB};
 * auto iq{ssb.process(sample)};
 * @endcode
 */
class SsbProcessor {
public:
    /**
     * @brief Construct an SSB processor for the given sideband mode.
     * @param mode Sideband selection (USB or LSB).
     */
    explicit SsbProcessor(SsbMode mode);

    // Non-copyable, non-movable: the processor owns IIR state (Biquad delay
    // lines, Hilbert transformer taps, and Agc envelope estimate) that is
    // meaningful only in place - duplicating it mid-stream would fork the
    // DSP history, and moving it after construction is not a pattern any
    // current caller needs.
    SsbProcessor(const SsbProcessor&)            = delete;
    SsbProcessor& operator=(const SsbProcessor&) = delete;
    SsbProcessor(SsbProcessor&&)                 = delete;
    SsbProcessor& operator=(SsbProcessor&&)      = delete;

    /**
     * @brief Process a single normalized audio sample.
     * @param sample Input sample in [-1.0, 1.0] range.
     * @return IQ sample pair with AGC applied.
     */
    [[nodiscard]] rpitx::dsp::IqSample process(float sample);

private:
    /**
     * @brief Output sample rate in Hz.
     */
    static constexpr float SAMPLE_RATE{48'000.0F};

    /**
     * @brief High-pass cutoff frequency in Hz.
     */
    static constexpr float HPF_CUTOFF{300.0F};

    /**
     * @brief Low-pass cutoff frequency in Hz.
     */
    static constexpr float LPF_CUTOFF{3000.0F};
    /**
     * @brief AGC configuration tuned for SSB voice transmission.
     *
     * Below the gate of -50 dBFS the envelope does not decay, so the noise
     * of a pause is not raised to the target level; the gain is limited to
     * +20 dB.
     */
    static constexpr rpitx::dsp::AgcConfig SSB_AGC_CONFIG{
        .target          = 0.8F,
        .attack          = 0.1F,
        .decay           = 0.001F,
        .initialEnvelope = 1e-4F,
        .maxGain         = 10.0F,
        .gate            = 0.003F,
    };
    static_assert(rpitx::dsp::isValid(SSB_AGC_CONFIG), "SSB_AGC_CONFIG must be a configuration that Agc accepts");
    /// High-pass filter (removes DC and sub-voice frequencies).
    rpitx::dsp::Biquad hpf_{rpitx::dsp::Biquad::highPass(HPF_CUTOFF, SAMPLE_RATE)};
    /// Low-pass filter (limits voice bandwidth).
    rpitx::dsp::Biquad lpf_{rpitx::dsp::Biquad::lowPass(LPF_CUTOFF, SAMPLE_RATE)};
    rpitx::dsp::Hilbert hilbert_;          ///< Hilbert transformer for analytic signal generation.
    rpitx::dsp::Agc agc_{SSB_AGC_CONFIG};  ///< Automatic gain control.
    SsbMode mode_;                         ///< Sideband selection mode.
};
