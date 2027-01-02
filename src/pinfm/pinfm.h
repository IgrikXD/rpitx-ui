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
     * @brief Internal NFM processing rate in Hz (also the DMA rate).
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
     * @brief NFM deviation preset mode.
     */
    enum class NfmMode : uint8_t {
        Narrow,
        Wide,
    };

    /**
     * @brief NFM deviation preset: the peak deviation of the carrier.
     */
    struct NfmModeSpec {
        std::string_view name;                               ///< --mode value.
        NfmMode value{};                                     ///< Preset the name stands for.
        float peakDeviation{};                               ///< Peak deviation in Hz.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief NFM deviation presets: narrow for channels of 12.5 kHz and wide for channels of 25 kHz.
     */
    inline constexpr std::array<NfmModeSpec, 2> NFM_MODES{{
        {.name = "narrow", .value = NfmMode::Narrow, .peakDeviation = 2'500.0F, .help = "+-2.5 kHz"},
        {.name = "wide", .value = NfmMode::Wide, .peakDeviation = 5'000.0F, .help = "+-5 kHz"},
    }};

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
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], NfmParameters& params);

    /**
     * @brief Run the NFM transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pinfm
