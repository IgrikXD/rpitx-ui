/**
 * @file pinfm.h
 * @brief CLI/runtime declarations for the narrow-band FM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"

namespace pinfm {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Frequency deviation of the idle samples around the transmission: the unmodulated carrier.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Internal NBFM processing rate in Hz (also the DMA rate).
     */
    inline constexpr int TARGET_SAMPLE_RATE{48'000};

    /**
     * @brief Target output frames per processing block (~21 ms at 48 kHz).
     */
    inline constexpr std::size_t TARGET_OUTPUT_FRAMES{1024};

    /**
     * @brief Minimum accepted input sample rate in Hz.
     */
    inline constexpr int MIN_INPUT_RATE{8'000};

    /**
     * @brief Maximum accepted input sample rate in Hz.
     */
    inline constexpr int MAX_INPUT_RATE{192'000};

    /**
     * @brief NBFM deviation preset mode.
     */
    enum class NfmMode : uint8_t {
        Narrow,
        Wide,
    };

    /**
     * @brief NFM parameters extracted from argv.
     */
    struct NfmParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string audioPath;
        bool useStdin{false};
        bool loop{false};
        NfmMode mode{NfmMode::Wide};  ///< Default to wide (+-5 kHz, amateur VHF/UHF).
    };

    /**
     * @brief Peak deviation (Hz) corresponding to an NfmMode preset.
     */
    [[nodiscard]] float peakDeviationFor(NfmMode mode);

    /**
     * @brief --mode values, in the order of NfmMode.
     */
    inline constexpr std::array<std::string_view, 2> MODE_NAMES{"narrow", "wide"};

    /**
     * @brief Display name for an NfmMode (matches the --mode CLI value).
     */
    [[nodiscard]] constexpr std::string_view modeName(NfmMode mode) noexcept {
        return MODE_NAMES[static_cast<std::size_t>(mode)];
    }

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], NfmParameters& params);

    /**
     * @brief Run the NBFM transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pinfm
