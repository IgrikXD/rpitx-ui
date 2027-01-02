/**
 * @file pifmrds.h
 * @brief CLI/runtime declarations for the wide-band FM with RDS transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>

#include "cli_parse_result.h"

namespace pifmrds {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{16384};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Frequency deviation of the idle samples around the transmission: the unmodulated carrier.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief MPX / DMA sample rate in Hz.
     */
    inline constexpr int MPX_SAMPLE_RATE{228'000};

    /**
     * @brief Target MPX output frames per processing block (~18 ms at 228 kHz).
     */
    inline constexpr std::size_t TARGET_OUTPUT_FRAMES{4096};

    /**
     * @brief Mean time from the computation of an MPX sample to its transmission.
     *
     * librpitx writes a block when a quarter of the DMA buffer is left to play, so a block is computed while that
     * quarter and the block before it wait, and a sample lies half a block into its own block on average.
     */
    inline constexpr std::chrono::duration<int64_t, std::ratio<1, MPX_SAMPLE_RATE>> MPX_OUTPUT_DELAY{
        (DMA_FIFO_SIZE / 4) + TARGET_OUTPUT_FRAMES + (TARGET_OUTPUT_FRAMES / 2)};

    /**
     * @brief Peak FM deviation in Hz.
     */
    inline constexpr float PEAK_DEVIATION{75'000.0F};

    /**
     * @brief Minimum accepted input sample rate in Hz.
     */
    inline constexpr int MIN_INPUT_RATE{8'000};

    /**
     * @brief Maximum accepted input sample rate in Hz.
     */
    inline constexpr int MAX_INPUT_RATE{192'000};

    /**
     * @brief Default RDS Programme Identification code.
     */
    inline constexpr uint16_t DEFAULT_RDS_PI{0x1234};

    /**
     * @brief Default RDS Programme Service (PS) name.
     */
    inline constexpr std::string_view DEFAULT_RDS_PS{"rpitx-ui"};

    /**
     * @brief Default RDS RadioText (RT).
     */
    inline constexpr std::string_view DEFAULT_RDS_RT{"rpitx-ui Broadcast WFM with RDS"};

    /**
     * @brief Pre-emphasis time-constant preset.
     */
    enum class PreEmphasisMode : uint8_t {
        Eu50,
        Us75,
    };

    /**
     * @brief Pre-emphasis preset: the time constant.
     */
    struct PreEmphasisModeSpec {
        std::string_view name;    ///< --pre-emphasis value, the time constant in microseconds.
        PreEmphasisMode value{};  ///< Preset the name stands for.
        float tau{};              ///< Time constant in seconds.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Pre-emphasis presets of FM broadcasting: 50 us in most of the world, 75 us in most of the Americas and in
     *        some countries of Africa and Asia.
     */
    inline constexpr std::array<PreEmphasisModeSpec, 2> PRE_EMPHASIS_MODES{{
        {.name = "50", .value = PreEmphasisMode::Eu50, .tau = 50e-6F},
        {.name = "75", .value = PreEmphasisMode::Us75, .tau = 75e-6F},
    }};

    /**
     * @brief FM-RDS parameters extracted from argv.
     */
    struct FmRdsParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string audioPath;
        bool useStdin{false};
        bool loop{false};
        uint16_t pi{DEFAULT_RDS_PI};
        std::string ps{DEFAULT_RDS_PS};
        std::string rt{DEFAULT_RDS_RT};
        PreEmphasisMode preEmph{PreEmphasisMode::Eu50};
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], FmRdsParameters& params);

    /**
     * @brief Run the FM-RDS transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pifmrds
