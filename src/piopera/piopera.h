/**
 * @file piopera.h
 * @brief CLI/runtime declarations for the Opera beacon transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 18.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"

namespace piopera {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{1024};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz.
     */
    inline constexpr uint32_t SAMPLE_RATE{1'000};

    /**
     * @brief Number of samples queued per librpitx::SetIQSamples call (16 ms at the sample rate).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{16};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief Sample of iqdmasync MODE_FREQ_A that keys the carrier on: no frequency offset, the strongest pad drive.
     */
    inline constexpr std::complex<float> CARRIER_ON_SAMPLE{0.0F, 8.0F};

    /**
     * @brief Sample of iqdmasync MODE_FREQ_A that keys the carrier off.
     */
    inline constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};

    /**
     * @brief Opera mode, named after its transmission time in minutes.
     */
    enum class OperaMode : uint8_t {
        Op05,
        Op1,
        Op2,
        Op4,
        Op8,
        Op16,
        Op32,
    };

    /**
     * @brief Opera mode: the duration of a symbol.
     */
    struct OperaModeSpec {
        std::string_view name;  ///< --mode value, named after the transmission time in minutes.
        OperaMode value{};      ///< Mode the name stands for.
        uint32_t symbolMs{};    ///< Duration of a symbol in ms, 256 ms times the number of the mode.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Opera modes of the amateur bands, from Op05 for 2 m - 23 cm to Op16 and Op32 for 2200 m.
     */
    inline constexpr std::array<OperaModeSpec, 7> OPERA_MODES{{
        {.name = "op05", .value = OperaMode::Op05, .symbolMs = 128, .help = "half a minute"},
        {.name = "op1", .value = OperaMode::Op1, .symbolMs = 256},
        {.name = "op2", .value = OperaMode::Op2, .symbolMs = 512},
        {.name = "op4", .value = OperaMode::Op4, .symbolMs = 1'024},
        {.name = "op8", .value = OperaMode::Op8, .symbolMs = 2'048},
        {.name = "op16", .value = OperaMode::Op16, .symbolMs = 4'096},
        {.name = "op32", .value = OperaMode::Op32, .symbolMs = 8'192},
    }};

    /**
     * @brief Number of samples of one symbol of mode.
     */
    [[nodiscard]] constexpr std::size_t samplesPerSymbol(const OperaModeSpec& mode) noexcept {
        return static_cast<std::size_t>(mode.symbolMs) * SAMPLE_RATE / 1'000;
    }

    static_assert(std::ranges::all_of(OPERA_MODES,
                                      [](const OperaModeSpec& mode) {
                                          return mode.symbolMs * SAMPLE_RATE % 1'000 == 0 &&
                                                 samplesPerSymbol(mode) % DMA_BLOCK_SAMPLES == 0;
                                      }),
                  "every symbol must be a whole number of DMA blocks");

    /**
     * @brief Opera parameters extracted from argv.
     */
    struct OperaParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        OperaMode mode{OperaMode::Op05};  ///< Default to Op05, the mode of the upstream UI.
        std::string callsign;
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], OperaParameters& params);

    /**
     * @brief Run the Opera beacon transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace piopera
