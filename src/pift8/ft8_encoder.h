/**
 * @file ft8_encoder.h
 * @brief Encoding of the payload of an FT8 transmission into its channel symbols.
 *
 * Follows the error detection, error correction, channel symbols and waveform of FT8 as
 * defined by Franke, Somerville and Taylor ("The FT4 and FT8 Communication Protocols", QEX
 * July/August 2020): a 14-bit CRC, the (174, 91) LDPC code, 8-tone symbols in Gray code
 * between three Costas arrays, and Gaussian frequency shift keying (GFSK) of the tones.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ft8_message.h"

namespace pift8 {
    /**
     * @brief Number of channel symbols of a transmission: 58 data symbols and three Costas arrays of 7.
     */
    inline constexpr std::size_t SYMBOL_COUNT{79};

    /**
     * @brief Number of tones a channel symbol is sent on.
     */
    inline constexpr int TONE_COUNT{8};

    /**
     * @brief Channel symbols of a transmission: the tone of every symbol, 0 - 7.
     */
    using Tones = std::array<uint8_t, SYMBOL_COUNT>;

    /**
     * @brief Sample rate of the waveform in Hz: that of WSJT-X, in whose samples FT8 defines its waveform.
     */
    inline constexpr uint32_t SAMPLE_RATE{12'000};

    /**
     * @brief Length of a symbol in samples (0.16 s).
     */
    inline constexpr std::size_t SYMBOL_SAMPLES{1'920};

    /**
     * @brief Spacing of the tones in Hz: the symbol rate, 6.25 Hz.
     */
    inline constexpr float TONE_SPACING_HZ{static_cast<float>(SAMPLE_RATE) / SYMBOL_SAMPLES};

    /**
     * @brief Highest frequency of the waveform above the lowest tone in Hz.
     */
    inline constexpr float MAX_WAVEFORM_HZ{static_cast<float>(TONE_COUNT - 1) * TONE_SPACING_HZ};

    /**
     * @brief Encode a payload into the channel symbols of one transmission.
     *
     * The 14-bit CRC of the payload follows it, the 83 parity bits of the LDPC code follow
     * both, and every three of the 174 bits become a tone through a Gray code; Costas arrays
     * open the transmission, sit in its middle and end it.
     */
    [[nodiscard]] Tones encodeTones(const Payload& payload) noexcept;

    /**
     * @brief Frequency of every sample of a transmission above its lowest tone, in Hz.
     *
     * Every symbol is a pulse of its tone, a rectangle of one symbol smoothed by a Gaussian
     * filter of bandwidth-time product 2 that reaches into the symbols beside it, and the
     * pulses add up; the first and the last tone are held before and after the symbols, as
     * WSJT-X generates them.
     *
     * @return SYMBOL_COUNT x SYMBOL_SAMPLES frequencies, each held for one sample at SAMPLE_RATE.
     */
    [[nodiscard]] std::vector<float> frequencyWaveform(const Tones& tones);
}  // namespace pift8
