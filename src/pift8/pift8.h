/**
 * @file pift8.h
 * @brief CLI/runtime declarations for the FT8 transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <array>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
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
     * @brief iqdmasync MODE_FREQ_A amplitude of the carrier during a transmission: the strongest pad drive (16 mA).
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
     * @brief Time ahead of a transmission at which its DMA engine is set up, with the carrier off.
     */
    inline constexpr std::chrono::milliseconds SETUP_TIME{200};

    /**
     * @brief Interval between two checks of the stop flag and the system clock while a transmission waits for
     *        its period.
     */
    inline constexpr std::chrono::milliseconds STOP_CHECK_INTERVAL{100};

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
     * @brief Periods a transmission goes in: every interval-th period of a minute, from the phase-th one on.
     */
    struct TimeSlot {
        std::string_view name;  ///< --slot value.
        int interval;           ///< Number of periods from one transmission to the next.
        int phase;              ///< First period of a minute with a transmission.
    };

    /**
     * @brief Time slots: the even periods (from 0 and 30 s of every minute), the odd ones (from 15 and 45 s) and
     *        every period.
     */
    inline constexpr std::array<TimeSlot, 3> TIME_SLOTS{{
        {"even", 2, 0},
        {"odd", 2, 1},
        {"any", 1, 0},
    }};

    /**
     * @brief Display names of the message types, in the order of MessageType.
     */
    inline constexpr std::array<std::string_view, 4> TYPE_NAMES{"standard", "nonstandard", "telemetry", "free text"};

    /**
     * @brief Display name for a MessageType.
     */
    [[nodiscard]] constexpr std::string_view typeName(MessageType type) noexcept {
        return TYPE_NAMES[static_cast<std::size_t>(type)];
    }

    /**
     * @brief FT8 parameters extracted from argv.
     */
    struct Ft8Parameters {
        uint64_t transmissionFrequency{0};
        std::string message;                        ///< Message as normalizeMessage() returns it.
        PackedMessage packed;                       ///< Payload of the message.
        uint32_t offset{DEFAULT_OFFSET_HZ};         ///< Default to the transmit frequency of WSJT-X.
        const TimeSlot* slot{&TIME_SLOTS.front()};  ///< Default to the even periods, as the upstream binary.
        bool loop{false};                           ///< Default to a single transmission.
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], Ft8Parameters& params);

    /**
     * @brief Run the FT8 transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pift8
