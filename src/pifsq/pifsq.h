/**
 * @file pifsq.h
 * @brief CLI/runtime declarations for the FSQ (Fast Simple QSO) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "cli_value_table.h"
#include "fsq_encoder.h"

namespace pifsq {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{2048};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz: the sample rate of the FSQ modems of the FSQCall program and fldigi, in
     *        whose samples the lengths of the symbols are counted.
     */
    inline constexpr uint32_t SAMPLE_RATE{12'000};

    /**
     * @brief Number of samples queued per librpitx::SetFrequencySamples call (~21 ms at the sample rate).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{256};

    /**
     * @brief Frequency deviation of the idle samples around the transmission: the unmodulated carrier, which
     *        lies outside the band a receiver looks for the tones in.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Frequency of the lowest tone above the carrier in Hz: where the FSQCall program sends it in its
     *        1500 Hz setting, its default.
     */
    inline constexpr float BASE_TONE_HZ{1'350.0F};

    /**
     * @brief Spacing of the tones in Hz: three bins of the 4096-sample transform of the FSQ modems.
     */
    inline constexpr float TONE_SPACING_HZ{8.7890625F};

    /**
     * @brief Frequency of the highest tone above the carrier in Hz.
     */
    inline constexpr float HIGHEST_TONE_HZ{BASE_TONE_HZ + (static_cast<float>(TONE_COUNT - 1) * TONE_SPACING_HZ)};

    /**
     * @brief FSQ mode, named after its nominal baud rate.
     */
    enum class FsqMode : uint8_t {
        Fsq2,
        Fsq3,
        Fsq4_5,
        Fsq6,
    };

    /**
     * @brief FSQ mode: the length of a symbol.
     */
    struct FsqModeSpec {
        std::string_view name;                               ///< --mode value, the nominal baud rate.
        FsqMode value{};                                     ///< Mode the name stands for.
        std::size_t symbolSamples{};                         ///< Length of a symbol in samples.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief FSQ modes with the symbol lengths the FSQCall program and fldigi send.
     */
    inline constexpr std::array<FsqModeSpec, 4> FSQ_MODES{{
        {.name = "2", .value = FsqMode::Fsq2, .symbolSamples = 6'144, .help = "512 ms symbols"},
        {.name = "3", .value = FsqMode::Fsq3, .symbolSamples = 4'096, .help = "341 ms symbols"},
        {.name = "4.5", .value = FsqMode::Fsq4_5, .symbolSamples = 3'072, .help = "256 ms symbols"},
        {.name = "6", .value = FsqMode::Fsq6, .symbolSamples = 2'048, .help = "171 ms symbols"},
    }};

    static_assert(std::ranges::all_of(FSQ_MODES,
                                      [](const FsqModeSpec& mode) {
                                          return mode.symbolSamples % DMA_BLOCK_SAMPLES == 0;
                                      }),
                  "every symbol must be a whole number of DMA blocks");

    /**
     * @brief --type values.
     */
    inline constexpr std::array<rpitx::cli::NamedValue<MessageType>, 2> MESSAGE_TYPES{{
        {.name  = "directed",
         .value = MessageType::Directed,
         .help  = "a sentence of the FSQCall protocol for the station of --to"},
        {.name  = "undirected",
         .value = MessageType::Undirected,
         .help  = "an FSQ sentence, printed by the stations that have FSQCall switched off"},
    }};

    /**
     * @brief Callsign that directs a message to all stations.
     */
    inline constexpr std::string_view ALL_STATIONS{"allcall"};

    /**
     * @brief FSQ parameters extracted from argv.
     */
    struct FsqParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        FsqMode mode{FsqMode::Fsq2};              ///< Default to FSQ 2, the speed of the upstream binary.
        MessageType type{MessageType::Directed};  ///< Default to a directed message, as the upstream binary.
        std::string callsign;
        std::string destination{ALL_STATIONS};  ///< Default to all stations.
        std::string message;
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], FsqParameters& params);

    /**
     * @brief Run the FSQ transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pifsq
