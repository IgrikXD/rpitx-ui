/**
 * @file pissb.h
 * @brief CLI/runtime declarations for the SSB transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "ssb_processor.h"

namespace pissb {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Internal SSB audio / IQ sample rate in Hz.
     */
    inline constexpr int TARGET_SAMPLE_RATE{48'000};

    /**
     * @brief Highest frequency deviation iqdmasync derives from two IQ samples, in Hz: half the sample rate.
     */
    inline constexpr double IQ_HALF_BANDWIDTH_HZ{TARGET_SAMPLE_RATE / 2.0};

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
     * @brief IQ sample that keeps the carrier off around the transmission.
     */
    inline constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief SSB parameters extracted from argv.
     */
    struct PissbParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string audioPath;
        bool useStdin{false};
        bool loop{false};
        SsbMode mode{SsbMode::USB};
    };

    /**
     * @brief --sideband values, in the order of SsbMode.
     */
    inline constexpr std::array<std::string_view, 2> MODE_NAMES{"usb", "lsb"};

    /**
     * @brief Display name for an SsbMode (matches the --sideband CLI value).
     */
    [[nodiscard]] constexpr std::string_view modeName(SsbMode mode) noexcept {
        return MODE_NAMES[static_cast<std::size_t>(mode)];
    }

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PissbParameters& params);

    /**
     * @brief Run the SSB transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pissb
