/**
 * @file pispectrumpaint.h
 * @brief CLI/runtime declarations for the spectrum painting transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 09.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "cli_parse_result.h"

namespace pispectrumpaint {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{4096};

    /**
     * @brief Number of samples of a row handed to librpitx::SetIQSamples at once: half the FIFO.
     *
     * A first block as long as the FIFO without the lead of startTransmission() would wrap onto lead slots the
     * engine has not played yet.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{DMA_FIFO_SIZE / 2};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Default DMA sample rate in Hz - one picture pixel per sample (32 ms per 320-pixel row).
     */
    inline constexpr int DEFAULT_SAMPLE_RATE{10'000};

    /**
     * @brief Minimum accepted DMA sample rate in Hz.
     */
    inline constexpr int MIN_SAMPLE_RATE{1'000};

    /**
     * @brief Maximum accepted DMA sample rate in Hz.
     */
    inline constexpr int MAX_SAMPLE_RATE{250'000};

    /**
     * @brief Maximum painted RF bandwidth in Hz accepted on the command line.
     *
     * A sanity limit only: the carrier is modulated through the 20-bit
     * fractional divider of the PLL, so the band also has to fit between two
     * integer steps of the PLL multiplier (XOSC / divider, which shrinks with
     * the carrier frequency) - checked at run time once the divider is known.
     */
    inline constexpr int MAX_BANDWIDTH{2'000'000};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief Spectrum painting parameters extracted from argv.
     */
    struct SpectrumPaintParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        float bandwidth{0.0F};
        int sampleRate{DEFAULT_SAMPLE_RATE};
        std::string imagePath;
        bool useStdin{false};
        bool loop{false};
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SpectrumPaintParameters& params);

    /**
     * @brief Run the spectrum painting transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pispectrumpaint
