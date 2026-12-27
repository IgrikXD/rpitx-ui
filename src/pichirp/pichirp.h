/**
 * @file pichirp.h
 * @brief CLI/runtime declarations for the sinusoidal FM chirp transmitter.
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

#include "cli_parse_result.h"

namespace pichirp {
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
     * @brief DMA sample rate in Hz.
     */
    inline constexpr uint32_t SAMPLE_RATE{200'000};

    /**
     * @brief Minimum number of samples per sweep cycle.
     */
    inline constexpr int MIN_PERIOD_SAMPLES{100};

    /**
     * @brief Maximum number of samples per sweep cycle.
     */
    inline constexpr int MAX_PERIOD_SAMPLES{1'000'000'000};

    /**
     * @brief Chirp parameters extracted from argv.
     */
    struct ChirpParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        float bandwidth{0.0F};
        float sweepTime{0.0F};
        int periodSamples{0};  ///< Derived: sweepTime * SAMPLE_RATE to the nearest sample, validated in parseArgs.
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], ChirpParameters& params);

    /**
     * @brief Run the sinusoidal FM chirp transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pichirp
