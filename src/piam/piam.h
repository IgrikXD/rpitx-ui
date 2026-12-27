/**
 * @file piam.h
 * @brief CLI/runtime declarations for the AM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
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

namespace piam {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Internal AM processing rate in Hz (also the DMA rate).
     *
     * 48 kHz is the rate the AM processor's HPF / LPF / AGC are designed
     * around. Source rate matching is handled by the audio rate converter stage.
     */
    inline constexpr int TARGET_SAMPLE_RATE{48'000};

    /**
     * @brief Target output frames per processing block (~21 ms at 48 kHz).
     */
    inline constexpr std::size_t TARGET_OUTPUT_FRAMES{1024};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief Number of amplitude levels of the carrier: the drive strengths of the GPIO pads.
     *
     * The envelope in [0, 1] is sent as the amplitude in [0, AMPLITUDE_LEVELS] of an iqdmasync MODE_FREQ_A sample,
     * which librpitx rounds to carrier off or one of the eight drive strengths.
     */
    inline constexpr float AMPLITUDE_LEVELS{8.0F};

    /**
     * @brief Minimum accepted input sample rate in Hz.
     */
    inline constexpr int MIN_INPUT_RATE{8'000};

    /**
     * @brief Maximum accepted input sample rate in Hz.
     */
    inline constexpr int MAX_INPUT_RATE{192'000};

    /**
     * @brief AM parameters extracted from argv.
     */
    struct AmParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string audioPath;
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
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], AmParameters& params);

    /**
     * @brief Run the AM transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace piam
