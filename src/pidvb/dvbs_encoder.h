/**
 * @file dvbs_encoder.h
 * @brief DVB-S channel encoder.
 *
 * Follows EN 300 421: energy dispersal, the shortened Reed-Solomon code RS(204, 188), the convolutional
 * interleaver and the punctured convolutional code.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "dvb_encoder.h"

namespace pidvb {
    /**
     * @brief Code rate of DVB-S: the puncturing pattern of the convolutional code.
     *
     * The patterns are written as table 2 of the standard prints them: a 1 transmits the coded bit, a 0 omits it.
     */
    struct DvbsCodeRate {
        std::string_view name;                               ///< --fec value.
        std::string_view patternX;                           ///< Pattern of the coded bits X.
        std::string_view patternY;                           ///< Pattern of the coded bits Y, as long as that of X.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Code rates of DVB-S.
     */
    inline constexpr std::array<DvbsCodeRate, 5> DVBS_CODE_RATES{{
        {.name = "1/2", .patternX = "1", .patternY = "1"},
        {.name = "2/3", .patternX = "10", .patternY = "11"},
        {.name = "3/4", .patternX = "101", .patternY = "110"},
        {.name = "5/6", .patternX = "10101", .patternY = "11010"},
        {.name = "7/8", .patternX = "1000101", .patternY = "1111010"},
    }};

    /**
     * @brief Number of bytes of a packet behind the Reed-Solomon code.
     */
    inline constexpr std::size_t CODED_PACKET_SIZE{204};

    /**
     * @brief Number of branches of the convolutional interleaver: a byte leaves it up to 11 packets later.
     */
    inline constexpr std::size_t INTERLEAVER_BRANCHES{12};

    /**
     * @brief DVB-S channel encoder.
     *
     * @code
     * DvbsEncoder encoder{DVBS_CODE_RATES.front()};
     * encoder.encode(packet, symbols);
     * @endcode
     */
    class DvbsEncoder final : public DvbEncoder {
    public:
        /**
         * @brief Construct an encoder for a code rate.
         * @param codeRate Entry of DVBS_CODE_RATES.
         */
        explicit DvbsEncoder(const DvbsCodeRate& codeRate) noexcept : codeRate_{codeRate} {
        }

        [[nodiscard]] double bitsPerSymbol() const noexcept override;

        void encode(const TsPacket& packet, std::vector<uint8_t>& symbols) override;

    private:
        /**
         * @brief Send a coded bit: every second one completes a symbol.
         */
        void appendCodedBit(uint32_t bit, std::vector<uint8_t>& symbols);

        DvbsCodeRate codeRate_;
        std::size_t packetNumber_{0};  ///< Number of packets encoded so far.
        std::array<std::array<uint8_t, CODED_PACKET_SIZE>, INTERLEAVER_BRANCHES> codedPackets_{};  ///< Latest ones.
        uint32_t convolutionalState_{0};      ///< Last input bits of the convolutional code, the newest highest.
        std::size_t patternPosition_{0};      ///< Position in the puncturing pattern.
        std::optional<uint32_t> pendingBit_;  ///< Coded bit that waits for the second one of its symbol.
    };
}  // namespace pidvb
