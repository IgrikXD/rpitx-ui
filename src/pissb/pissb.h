/**
 * @file pissb.h
 * @brief CLI/runtime declarations for the SSB transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <string>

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
     * @brief Integral gain of the loop filter of the carrier PLL.
     *
     * The carrier comes from PLLC, and iqdmasync writes the fraction of its multiplier at every sample; the loop
     * filter sets how the PLL settles on each new frequency. Its integral path accumulates the phase error between the
     * divided VCO output and the crystal reference, so that no lasting error remains. Lands in the 3-bit field at bits
     * 19 - 21 of the register A2W_PLLC_ANA1.
     */
    inline constexpr int PLL_INTEGRAL_GAIN{3};

    /**
     * @brief Proportional gain of the loop filter of the carrier PLL.
     *
     * The proportional path corrects the VCO in proportion to the momentary phase error and, with the integral gain,
     * sets how fast the PLL settles. Lands in the 4-bit field at bits 15 - 18 of A2W_PLLC_ANA1.
     */
    inline constexpr int PLL_PROPORTIONAL_GAIN{4};

    /**
     * @brief Value passed as the third loop gain, next to the integral and the proportional gains of the carrier PLL.
     *
     * Lands in bits 7 - 9 of A2W_PLLC_ANA1, a field whose function is not documented (the Linux clock driver sets the
     * third loop gain in A2W_PLLC_ANA3); 0 clears the field.
     */
    inline constexpr int PLL_THIRD_LOOP_GAIN{0};

    /**
     * @brief SSB parameters extracted from argv.
     */
    struct PissbParameters {
        uint64_t transmissionFrequency{0};
        std::string audioPath{""};
        bool useStdin{false};
        bool loop{false};
        SsbMode mode{SsbMode::USB};
    };

    /**
     * @brief Display name for an SsbMode (matches the --sideband CLI value).
     */
    [[nodiscard]] const char* modeName(SsbMode mode);

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PissbParameters& params);

    /**
     * @brief Run the SSB transmitter command.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pissb
