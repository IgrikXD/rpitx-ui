/**
 * @file pift8.h
 * @brief CLI/runtime declarations for the FT8 transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "cli_value_table.h"
#include "ft8_message.h"

namespace pift8 {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{2048};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Largest number of samples queued per librpitx::SetIQSamples call (~21 ms at the sample rate).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{256};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief Sample of iqdmasync MODE_FREQ_A that keys the carrier off.
     */
    inline constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};

    /**
     * @brief iqdmasync MODE_FREQ_A amplitude of the carrier during a transmission: the strongest pad drive.
     */
    inline constexpr float CARRIER_ON_LEVEL{8.0F};

    /**
     * @brief Length of the periods a transmission starts in, counted from the start of every minute of the
     *        system clock.
     */
    inline constexpr std::chrono::seconds PERIOD{15};

    /**
     * @brief Time from the start of a period to the start of its transmission.
     */
    inline constexpr std::chrono::milliseconds START_DELAY{500};

    /**
     * @brief Shortest time from the choice of a start to the start: longer than the DMA ring lasts, so the samples
     *        queued ahead of the engine end before the start.
     */
    inline constexpr std::chrono::milliseconds SETUP_TIME{200};

    /**
     * @brief Default audio frequency of the lowest tone in Hz: the default transmit frequency of WSJT-X.
     */
    inline constexpr uint32_t DEFAULT_OFFSET_HZ{1'500};

    /**
     * @brief Lowest and highest audio frequency of the lowest tone in Hz: the band FT8 decoders search by
     *        default and a receiver in USB mode passes.
     */
    inline constexpr uint32_t MIN_OFFSET_HZ{200};
    inline constexpr uint32_t MAX_OFFSET_HZ{3'000};

    /**
     * @brief Time slot of a transmission.
     */
    enum class TimeSlot : uint8_t {
        Even,
        Odd,
        Any,
    };

    /**
     * @brief Periods a transmission goes in: every interval-th period of a minute, from the phase-th one on.
     */
    struct TimeSlotSpec {
        std::string_view name;                               ///< --slot value.
        TimeSlot value{};                                    ///< Slot the name stands for.
        int interval{};                                      ///< Number of periods from one transmission to the next.
        int phase{};                                         ///< First period of a minute with a transmission.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Time slots: the even periods of a minute, the odd ones and every period.
     */
    inline constexpr std::array<TimeSlotSpec, 3> TIME_SLOTS{{
        {.name = "even", .value = TimeSlot::Even, .interval = 2, .phase = 0, .help = "0 and 30 s"},
        {.name = "odd", .value = TimeSlot::Odd, .interval = 2, .phase = 1, .help = "15 and 45 s"},
        {.name = "any", .value = TimeSlot::Any, .interval = 1, .phase = 0, .help = "0, 15, 30 and 45 s"},
    }};

    /**
     * @brief Names of the message types, as the start-up line shows them.
     */
    inline constexpr std::array<rpitx::cli::NamedValue<MessageType>, 4> MESSAGE_TYPES{{
        {.name = "standard", .value = MessageType::Standard},
        {.name = "nonstandard", .value = MessageType::Nonstandard},
        {.name = "telemetry", .value = MessageType::Telemetry},
        {.name = "free text", .value = MessageType::FreeText},
    }};

    /**
     * @brief FT8 parameters extracted from argv.
     */
    struct Ft8Parameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        std::string message;                 ///< Message as normalizeMessage() returns it.
        PackedMessage packed;                ///< Payload of the message.
        uint32_t offset{DEFAULT_OFFSET_HZ};  ///< Default to the transmit frequency of WSJT-X.
        TimeSlot slot{TimeSlot::Even};       ///< Default to the even periods, as the upstream binary.
        bool loop{false};                    ///< Default to a single transmission.
    };

    /**
     * @brief Start of the first transmission of slot at earliest or later: START_DELAY into one of its periods.
     */
    [[nodiscard]] std::chrono::system_clock::time_point nextStart(const TimeSlotSpec& slot,
                                                                  std::chrono::system_clock::time_point earliest);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], Ft8Parameters& params);

    /**
     * @brief Run the FT8 transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pift8
