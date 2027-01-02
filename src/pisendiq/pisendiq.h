/**
 * @file pisendiq.h
 * @brief CLI/runtime declarations for the IQ transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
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
     */
    inline constexpr int MAX_DMA_RATE{160'000};

    /**
     * @brief Minimum accepted input sample rate in Hz.
     */
    inline constexpr int MIN_INPUT_RATE{8'000};

    /**
     * @brief Maximum accepted input sample rate in Hz.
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
     * @brief Format of the IQ input.
     */
    enum class IqFormat : uint8_t {
        Wav,
        Unsigned8,
        Signed16,
        Float32,
        Float64,
    };

    /**
     * @brief Format of the IQ input: the encoding of raw samples and the offset of their zero.
     */
    struct IqFormatSpec {
        std::string_view name;                                         ///< --format value.
        IqFormat value{};                                              ///< Format the name stands for.
        std::optional<rpitx::audio::RawSampleFormat> rawSampleFormat;  ///< Raw sample encoding; none for a sound file.
        float zeroOffset{};                                            ///< Added to every decoded I and Q value.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Zero of unsigned 8-bit IQ samples against that of 8-bit audio: it lies between 127 and 128, half
     *        a step below the 128 the samples are decoded around.
     */
    inline constexpr float UNSIGNED_ZERO_OFFSET{0.5F / 128.0F};

    /**
     * @brief IQ formats: a sound file whose header states its format, or raw interleaved I / Q samples.
     */
    inline constexpr std::array<IqFormatSpec, 5> IQ_FORMATS{{
        {.name            = "wav",
         .value           = IqFormat::Wav,
         .rawSampleFormat = std::nullopt,
         .zeroOffset      = 0.0F,
         .help            = "a stereo sound file in a libsndfile-supported format, I in the left and Q in the right "
                            "channel"},
        {.name            = "u8",
         .value           = IqFormat::Unsigned8,
         .rawSampleFormat = rpitx::audio::RawSampleFormat::Unsigned8,
         .zeroOffset      = UNSIGNED_ZERO_OFFSET,
         .help            = "raw"},
        {.name            = "s16",
         .value           = IqFormat::Signed16,
         .rawSampleFormat = rpitx::audio::RawSampleFormat::Signed16,
         .zeroOffset      = 0.0F,
         .help            = "raw"},
        {.name            = "f32",
         .value           = IqFormat::Float32,
         .rawSampleFormat = rpitx::audio::RawSampleFormat::Float32,
         .zeroOffset      = 0.0F,
         .help            = "raw"},
        {.name            = "f64",
         .value           = IqFormat::Float64,
         .rawSampleFormat = rpitx::audio::RawSampleFormat::Float64,
         .zeroOffset      = 0.0F,
         .help            = "raw"},
    }};

    /**
     * @brief IQ transmitter parameters extracted from argv.
     */
    struct SendIqParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string iqPath;
        bool useStdin{false};
        bool loop{false};
        IqFormat format{IqFormat::Wav};  ///< Default to a sound file.
        int sampleRate{0};               ///< Hz; only with a format of raw samples.
        double gain{0.0};                ///< dB.
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SendIqParameters& params);

    /**
     * @brief Run the IQ transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pisendiq
