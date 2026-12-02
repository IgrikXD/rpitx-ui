/**
 * @file pisendiq.h
 * @brief CLI/runtime declarations for the IQ transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "libsndfile_audio_source.h"

namespace pisendiq {
    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Highest DMA sample rate in Hz; an input with a higher rate is resampled to it.
     *
     * At this rate every sample goes out on time on BCM2711, also under memory and SD card load; at 250 kHz, under the
     * same load, single samples went out up to 0.2 ms late.
     */
    inline constexpr int MAX_DMA_RATE{160'000};

    /**
     * @brief Minimum accepted input sample rate in Hz.
     */
    inline constexpr int MIN_INPUT_RATE{8'000};

    /**
     * @brief Maximum accepted input sample rate in Hz; its conversion takes about a third of a BCM2711 core.
     */
    inline constexpr int MAX_INPUT_RATE{3'200'000};

    /**
     * @brief Divisor of the DMA sample rate that gives the DMA sample buffer depth: 125 ms of samples.
     */
    inline constexpr int DMA_FIFO_RATE_DIVISOR{8};

    /**
     * @brief Number of processing blocks the DMA sample buffer holds (~16 ms per block).
     */
    inline constexpr int DMA_FIFO_BLOCKS{8};

    /**
     * @brief Number of channels of the input: I and Q.
     */
    inline constexpr int IQ_CHANNELS{2};

    /**
     * @brief Largest gain accepted on the command line in dB, to either side of 0.
     */
    inline constexpr double MAX_GAIN_DB{100.0};

    /**
     * @brief Sample that keeps the carrier off around the transmission.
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
     * @brief Format of the IQ input.
     */
    struct IqFormat {
        std::string_view name;                                         ///< --format value.
        std::optional<rpitx::audio::RawSampleFormat> rawSampleFormat;  ///< Raw sample encoding; none for a sound file.
        float zeroOffset;                                              ///< Added to every decoded I and Q value.
    };

    /**
     * @brief Zero of unsigned 8-bit IQ samples against that of 8-bit audio: it lies between 127 and 128, half
     *        a step below the 128 the samples are decoded around.
     */
    inline constexpr float UNSIGNED_ZERO_OFFSET{0.5F / 128.0F};

    /**
     * @brief IQ formats: a sound file whose header states its format, or raw interleaved I / Q samples.
     */
    inline constexpr std::array<IqFormat, 5> IQ_FORMATS{{
        {"wav", std::nullopt, 0.0F},
        {"u8", rpitx::audio::RawSampleFormat::Unsigned8, UNSIGNED_ZERO_OFFSET},
        {"s16", rpitx::audio::RawSampleFormat::Signed16, 0.0F},
        {"f32", rpitx::audio::RawSampleFormat::Float32, 0.0F},
        {"f64", rpitx::audio::RawSampleFormat::Float64, 0.0F},
    }};

    /**
     * @brief IQ transmitter parameters extracted from argv.
     */
    struct SendIqParameters {
        uint64_t transmissionFrequency{0};
        std::string iqPath;
        bool useStdin{false};
        bool loop{false};
        const IqFormat* format{&IQ_FORMATS.front()};  ///< Default to a sound file.
        int sampleRate{0};                            ///< Hz; only with a format of raw samples.
        double gain{0.0};                             ///< dB.
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SendIqParameters& params);

    /**
     * @brief Run the IQ transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pisendiq
