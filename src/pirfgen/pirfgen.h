/**
 * @file pirfgen.h
 * @brief CLI/runtime declarations for the wideband RF generator transmitter.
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
#include <string_view>

#include "cli_parse_result.h"
#include "rfgen_processor.h"

namespace pirfgen {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr int DMA_FIFO_SIZE{4096};

    /**
     * @brief Number of samples produced per librpitx::SetFrequencySamples call.
     *
     * Half the FIFO: small enough for a prompt response to a stop signal,
     * large enough to amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{DMA_FIFO_SIZE / 2};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Frequency deviation of the idle samples at the start of the transmission: the unmodulated carrier.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Default DMA sample rate in Hz.
     */
    inline constexpr int DEFAULT_SAMPLE_RATE{500'000};

    /**
     * @brief Minimum accepted DMA sample rate in Hz.
     */
    inline constexpr int MIN_SAMPLE_RATE{10'000};

    /**
     * @brief Maximum accepted DMA sample rate in Hz.
     */
    inline constexpr int MAX_SAMPLE_RATE{500'000};

    /**
     * @brief Minimum accepted RF bandwidth in Hz.
     */
    inline constexpr float MIN_BANDWIDTH{1.0F};

    /**
     * @brief Minimum accepted multitone tone count: a single tone would be a plain carrier.
     */
    inline constexpr int MIN_TONE_COUNT{2};

    /**
     * @brief Maximum accepted multitone tone count.
     */
    inline constexpr int MAX_TONE_COUNT{1024};

    /**
     * @brief Mode of the RF generator.
     */
    struct GeneratorMode {
        std::string_view name;  ///< --mode value.
        RfGenMode rfGenMode{};  ///< Waveform of the generator.
    };

    /**
     * @brief Modes of the RF generator, one per waveform.
     */
    inline constexpr std::array<GeneratorMode, 3> GENERATOR_MODES{{
        {.name = "noise", .rfGenMode = RfGenMode::Noise},
        {.name = "sweep", .rfGenMode = RfGenMode::Sweep},
        {.name = "multitone", .rfGenMode = RfGenMode::Multitone},
    }};

    /**
     * @brief RF generator parameters extracted from argv.
     */
    struct RfGenParameters {
        const GeneratorMode* mode{&GENERATOR_MODES.front()};  ///< Default to noise.
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        float bandwidth{0.0F};
        int sampleRate{DEFAULT_SAMPLE_RATE};
        std::optional<int> toneCount;  ///< Engaged iff --tone-count was given on the CLI.
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], RfGenParameters& params);

    /**
     * @brief Run the wideband RF generator transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pirfgen
