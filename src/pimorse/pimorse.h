/**
 * @file pimorse.h
 * @brief CLI/runtime declarations for the Morse code CW OOK transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cli_parse_result.h"

namespace pimorse {
    /**
     * @brief DMA samples per symbol, sent at pacingRate().
     *
     * Few enough that up to MAX_WPM the gaps behind the characters stay within 0.05 dits on BCM2711, and enough
     * that MIN_WPM keeps the pacing rate within the range of the PCM clock divider.
     */
    inline constexpr std::size_t OOK_UPSAMPLE{500};

    /**
     * @brief Pacing rate of the DMA engine in Hz for symbolRate symbols a second: OOK_UPSAMPLE samples a symbol,
     *        rounded to the nearest whole Hz, as librpitx truncates the rate to whole Hz.
     */
    [[nodiscard]] inline float pacingRate(float symbolRate) noexcept {
        return std::round(symbolRate * static_cast<float>(OOK_UPSAMPLE));
    }

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Minimum accepted speed in words per minute.
     */
    inline constexpr float MIN_WPM{1.0F};

    /**
     * @brief Maximum accepted speed in words per minute.
     */
    inline constexpr float MAX_WPM{200.0F};

    /**
     * @brief Morse transmitter parameters extracted from argv.
     */
    struct PimorseParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        float wpm{0.0F};
        std::string message;
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PimorseParameters& params);

    /**
     * @brief Convert a text message in the characters of the Morse code table into the CW OOK binary stream of each.
     */
    [[nodiscard]] std::vector<std::string> encodeMessage(std::string_view message);

    /**
     * @brief Render the CW OOK binary stream of a character as keying samples, OOK_UPSAMPLE of them per symbol.
     *
     * The DMA chain of a character starts late by the samples the pacing FIFO still holds from the chain before
     * it, so the silent last symbol of a character that another one follows is shortened by as many samples.
     *
     * @param cw       CW OOK binary stream of the character, at least one symbol.
     * @param followed Whether another character follows this one.
     * @param samples  Destination, overwritten: 1 keys the carrier for a sample, 0 leaves it off.
     */
    void renderCharacter(std::string_view cw, bool followed, std::vector<unsigned char>& samples);

    /**
     * @brief Transmit the CW OOK binary streams of the characters at the given frequency and symbol rate,
     *        one character after the other, until all are sent or a stop is requested.
     */
    void sendCwOok(uint64_t transmissionFrequency, float symbolRate, const std::vector<std::string>& characters);

    /**
     * @brief Run the Morse code CW OOK transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pimorse
