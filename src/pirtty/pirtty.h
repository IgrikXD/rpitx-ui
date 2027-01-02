/**
 * @file pirtty.h
 * @brief CLI/runtime declarations for the radioteletype (RTTY) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 14.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cli_parse_result.h"

namespace pirtty {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz.
     */
    inline constexpr uint32_t SAMPLE_RATE{48'000};

    /**
     * @brief Largest number of message samples queued per librpitx::SetFrequencySamples call (~21 ms at 48 kHz).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{1024};

    /**
     * @brief Frequency of the space tone above the carrier in Hz: the start bit and the 0 bits.
     */
    inline constexpr int SPACE_TONE_HZ{1'000};

    /**
     * @brief Frequency shift of the RTTY modes in Hz: the mark tone lies this far above the space tone.
     */
    inline constexpr int FREQUENCY_SHIFT_HZ{170};

    /**
     * @brief Frequency of the mark tone above the carrier in Hz: the 1 bits, the stop bits and the idle line.
     */
    inline constexpr int MARK_TONE_HZ{SPACE_TONE_HZ + FREQUENCY_SHIFT_HZ};

    /**
     * @brief Frequency deviation of the mark in Hz: the unmodulated carrier of the engine, which runs at the mark tone.
     */
    inline constexpr float MARK_DEVIATION_HZ{0.0F};

    /**
     * @brief Frequency deviation of the space in Hz.
     */
    inline constexpr float SPACE_DEVIATION_HZ{-FREQUENCY_SHIFT_HZ};

    /**
     * @brief Length of the stop bit in bits.
     */
    inline constexpr double STOP_BITS{1.5};

    /**
     * @brief Number of samples of the stop bit at bitSamples samples a bit: STOP_BITS bits, a fraction of a sample
     *        cut off.
     */
    [[nodiscard]] inline std::size_t stopSamples(std::size_t bitSamples) noexcept {
        return static_cast<std::size_t>(STOP_BITS * static_cast<double>(bitSamples));
    }

    /**
     * @brief RTTY mode, named after its baud rate.
     */
    enum class RttyMode : uint8_t {
        Rtty45,
        Rtty50,
        Rtty75,
    };

    /**
     * @brief RTTY mode: the signalling rate of the frequency shift keying.
     */
    struct RttyModeSpec {
        std::string_view name;                               ///< --mode value.
        RttyMode value{};                                    ///< Mode the name stands for.
        double baudRate{};                                   ///< Bits per second.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief RTTY modes of the amateur bands, as fldigi sends RTTY-45, RTTY-50 and RTTY-75N.
     */
    inline constexpr std::array<RttyModeSpec, 3> RTTY_MODES{{
        {.name = "45", .value = RttyMode::Rtty45, .baudRate = 45.45, .help = "45.45 baud"},
        {.name = "50", .value = RttyMode::Rtty50, .baudRate = 50.0},
        {.name = "75", .value = RttyMode::Rtty75, .baudRate = 75.0},
    }};

    /**
     * @brief Number of samples of one bit of mode, rounded to a whole sample (22 ms at 45.45 baud).
     */
    [[nodiscard]] inline std::size_t samplesPerBit(const RttyModeSpec& mode) noexcept {
        return static_cast<std::size_t>(std::lround(SAMPLE_RATE / mode.baudRate));
    }

    /**
     * @brief RTTY parameters extracted from argv.
     */
    struct RttyParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        RttyMode mode{RttyMode::Rtty45};  ///< Default to RTTY 45, the mode of the upstream binary.
        std::string message;
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], RttyParameters& params);

    /**
     * @brief Append the frequency samples of a Baudot code to samples.
     *
     * The start bit is a space, the data bits follow from bit 0 on (mark for a 1,
     * space for a 0) and the stop bit is a mark.
     *
     * @param code       Five-bit Baudot code.
     * @param bitSamples Number of samples of one bit.
     * @param samples    Destination.
     */
    void appendCharacter(uint8_t code, std::size_t bitSamples, std::vector<float>& samples);

    /**
     * @brief Run the RTTY transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pirtty
