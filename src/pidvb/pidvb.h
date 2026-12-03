/**
 * @file pidvb.h
 * @brief CLI/runtime declarations for the digital television (DVB-S / DVB-S2) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "cli_parse_result.h"
#include "dvb_encoder.h"

namespace pidvb {
    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief Divisor of the symbol rate that gives the DMA sample buffer depth: 250 ms of samples.
     *
     * One frequency sample is transmitted per symbol, so the DMA sample rate is the symbol rate.
     */
    inline constexpr uint32_t DMA_FIFO_RATE_DIVISOR{4};

    /**
     * @brief Number of blocks the DMA sample buffer holds (~31 ms per block).
     */
    inline constexpr uint32_t DMA_FIFO_BLOCKS{8};

    /**
     * @brief Frequency deviation of the idle samples around the transmission: the unmodulated carrier.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Range of the accepted symbol rates in symbols per second.
     */
    inline constexpr int MIN_SYMBOL_RATE{10'000};
    inline constexpr int MAX_SYMBOL_RATE{250'000};

    /**
     * @brief Default symbol rate in symbols per second.
     */
    inline constexpr int DEFAULT_SYMBOL_RATE{125'000};

    /**
     * @brief Number of symbols that null packets fill ahead of a DVB-S input: receivers lock onto them.
     */
    inline constexpr double DVBS_LEAD_SYMBOLS{250'000.0};

    /**
     * @brief Duration of the null packets ahead of a DVB-S2 input in seconds: a receiver searches for the start of a
     *        frame, which takes it a few seconds at any symbol rate.
     */
    inline constexpr double DVBS2_LEAD_SECONDS{5.0};

    /**
     * @brief Number of symbols that null packets fill behind the input.
     *
     * They push its last packets out of the interleaver of DVB-S, and out of a receiver of DVB-S2 that gives out a
     * frame only when several more have confirmed its position.
     */
    inline constexpr double TAIL_SYMBOLS{100'000.0};

    /**
     * @brief DVB standard the stream is sent after.
     */
    enum class DvbMode : uint8_t {
        DvbS,   ///< DVB-S, EN 300 421.
        DvbS2,  ///< DVB-S2, EN 302 307-1, QPSK with short frames.
    };

    /**
     * @brief --mode values, in the order of DvbMode.
     */
    inline constexpr std::array<std::string_view, 2> MODE_NAMES{"dvb-s", "dvb-s2"};

    /**
     * @brief Display name for a DvbMode (matches the --mode CLI value).
     */
    [[nodiscard]] constexpr std::string_view modeName(DvbMode mode) noexcept {
        return MODE_NAMES[static_cast<std::size_t>(mode)];
    }

    /**
     * @brief Packet without content, which fills the stream where the input has none: PID 8191 and stuffing bytes.
     */
    inline constexpr TsPacket NULL_PACKET{[]() {
        TsPacket packet{};
        packet.fill(0xFF);
        packet[0] = TS_SYNC_BYTE;
        packet[1] = 0x1F;
        packet[3] = 0x10;
        return packet;
    }()};

    /**
     * @brief DVB parameters extracted from argv.
     */
    struct DvbParameters {
        uint64_t transmissionFrequency{0};
        std::string tsPath;
        bool useStdin{false};
        bool loop{false};
        DvbMode mode{DvbMode::DvbS};  ///< Default to DVB-S, the mode of the upstream binary.
        std::string fec{"1/2"};
        int symbolRate{DEFAULT_SYMBOL_RATE};
    };

    /**
     * @brief Construct the channel encoder of a mode for a code rate.
     * @param fec --fec value.
     * @return Encoder, or nullptr when the mode does not have the code rate.
     */
    [[nodiscard]] std::unique_ptr<DvbEncoder> makeEncoder(DvbMode mode, std::string_view fec);

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], DvbParameters& params);

    /**
     * @brief Run the DVB transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pidvb
