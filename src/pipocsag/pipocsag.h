/**
 * @file pipocsag.h
 * @brief CLI/runtime declarations for the POCSAG pager transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "pocsag_encoder.h"

namespace pipocsag {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz: the lowest one that holds a whole number of samples per bit in every mode.
     */
    inline constexpr uint32_t SAMPLE_RATE{38'400};

    /**
     * @brief POCSAG mode: the bit rate.
     */
    struct PocsagMode {
        std::string_view name;  ///< --mode value.
        uint32_t bitRate{};     ///< Bits per second.
    };

    /**
     * @brief POCSAG modes 512, 1200 and 2400.
     */
    inline constexpr std::array<PocsagMode, 3> POCSAG_MODES{{
        {.name = "512", .bitRate = 512},
        {.name = "1200", .bitRate = 1'200},
        {.name = "2400", .bitRate = 2'400},
    }};
    static_assert(std::ranges::all_of(POCSAG_MODES,
                                      [](const PocsagMode& mode) { return SAMPLE_RATE % mode.bitRate == 0; }),
                  "every bit rate must divide the sample rate");

    /**
     * @brief Type of a POCSAG message.
     */
    struct PocsagType {
        std::string_view name;      ///< --type value.
        MessageType messageType{};  ///< Format of the message.
    };

    /**
     * @brief Types of a POCSAG message, one per format.
     */
    inline constexpr std::array<PocsagType, 3> POCSAG_TYPES{{
        {.name = "alphanumeric", .messageType = MessageType::Alphanumeric},
        {.name = "numeric", .messageType = MessageType::Numeric},
        {.name = "tone-only", .messageType = MessageType::ToneOnly},
    }};

    /**
     * @brief Function of a POCSAG call.
     */
    struct PocsagFunction {
        std::string_view name;  ///< --function value.
        Function function{};    ///< Function bits of the address codeword.
    };

    /**
     * @brief Functions A - D of a POCSAG call.
     */
    inline constexpr std::array<PocsagFunction, 4> POCSAG_FUNCTIONS{{
        {.name = "a", .function = Function::A},
        {.name = "b", .function = Function::B},
        {.name = "c", .function = Function::C},
        {.name = "d", .function = Function::D},
    }};

    /**
     * @brief Frequency deviation of the two tones from the carrier in Hz: a 0 is sent above the carrier and a 1
     *        below it, the other way round with --invert.
     */
    inline constexpr float DEVIATION_HZ{4'500.0F};

    /**
     * @brief Frequency deviation of the tone of a 1 in Hz: below the carrier, above it with invert.
     */
    [[nodiscard]] constexpr float deviationOfOne(bool invert) noexcept {
        return invert ? DEVIATION_HZ : -DEVIATION_HZ;
    }

    /**
     * @brief POCSAG parameters extracted from argv.
     */
    struct PocsagParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        const PocsagMode* mode{&POCSAG_MODES.front()};  ///< Default to POCSAG 512, the original bit rate of the code.
        uint32_t address{0};
        const PocsagType* type{&POCSAG_TYPES.front()};  ///< Default to an alphanumeric message, as the upstream binary.
        const PocsagFunction* function{&POCSAG_FUNCTIONS.back()};  ///< Default to D, that of an alphanumeric message.
        std::string message;
        bool invert{false};  ///< Swap the two tones: a 1 above the carrier, a 0 below it.
    };

    /**
     * @brief Function a call gets without --function: D for an alphanumeric message, A otherwise.
     *
     * The Recommendation gives numeric-only messages function A and alphanumeric ones function D.
     */
    [[nodiscard]] constexpr const PocsagFunction& defaultFunction(MessageType type) noexcept {
        const Function function{type == MessageType::Alphanumeric ? Function::D : Function::A};
        return *std::ranges::find(POCSAG_FUNCTIONS, function, &PocsagFunction::function);
    }

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PocsagParameters& params);

    /**
     * @brief Fill samples with the frequency samples of a word of the transmission, sent from bit 31 on.
     *
     * Every bit takes an equal share of the samples: a 1 is the tone at oneDeviation, a 0 the opposite one.
     */
    void modulateWord(uint32_t word, float oneDeviation, std::span<float> samples);

    /**
     * @brief Run the POCSAG transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pipocsag
