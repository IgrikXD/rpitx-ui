/**
 * @file dvb_encoder.h
 * @brief What the DVB-S and DVB-S2 channel encoders share: the transport stream packet, the QPSK symbols, the
 *        sequence the stream is randomized with and the check bytes of a cyclic code.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace pidvb {
    /**
     * @brief Number of bytes of an MPEG transport stream packet.
     */
    inline constexpr std::size_t TS_PACKET_SIZE{188};

    /**
     * @brief First byte of every transport stream packet.
     */
    inline constexpr uint8_t TS_SYNC_BYTE{0x47};

    /**
     * @brief Packet of an MPEG transport stream.
     */
    using TsPacket = std::array<uint8_t, TS_PACKET_SIZE>;

    /**
     * @brief Channel coding of a DVB standard: transport stream packets in, QPSK symbols out.
     *
     * A symbol is the number of its quadrant: 0 - 3 for a phase of 45, 135, 225 and 315 degrees.
     */
    class DvbEncoder {
    public:
        DvbEncoder() = default;

        DvbEncoder(const DvbEncoder&)            = delete;
        DvbEncoder& operator=(const DvbEncoder&) = delete;
        DvbEncoder(DvbEncoder&&)                 = delete;
        DvbEncoder& operator=(DvbEncoder&&)      = delete;

        virtual ~DvbEncoder() = default;

        /**
         * @brief Number of bits of the transport stream that a symbol carries.
         */
        [[nodiscard]] virtual double bitsPerSymbol() const noexcept = 0;

        /**
         * @brief Encode the next packet of the stream.
         * @param packet  Packet that starts with TS_SYNC_BYTE.
         * @param symbols Destination the symbols the packet completes are appended to.
         */
        virtual void encode(const TsPacket& packet, std::vector<uint8_t>& symbols) = 0;
    };

    /**
     * @brief Quadrant of a QPSK symbol: both standards map the bit pair I, Q after the same Gray code.
     */
    [[nodiscard]] constexpr uint8_t qpskQuadrant(uint32_t i, uint32_t q) noexcept {
        return static_cast<uint8_t>((i ^ q) | (q << 1));
    }

    static_assert(qpskQuadrant(0, 0) == 0 && qpskQuadrant(1, 0) == 1 && qpskQuadrant(1, 1) == 2 &&
                      qpskQuadrant(0, 1) == 3,
                  "the bit pairs 00, 10, 11 and 01 must lie one quadrant apart");

    /**
     * @brief First bytes of the pseudo-random binary sequence 1 + x^14 + x^15, started from 100101010000000, that
     *        both standards randomize the stream with; the first bit is the highest one of the first byte.
     */
    template <std::size_t Size>
    [[nodiscard]] constexpr std::array<uint8_t, Size> randomizerSequence() noexcept {
        std::array<uint8_t, Size> sequence{};
        uint32_t stages{0b100101010000000};  // The last stage of the shift register is the lowest bit.
        for (uint8_t& byte: sequence) {
            for (int bit{0}; bit < 8; ++bit) {
                const uint32_t output{(stages ^ (stages >> 1)) & 1U};
                stages = (stages >> 1) | (output << 14);
                byte   = static_cast<uint8_t>((byte << 1) | output);
            }
        }
        return sequence;
    }

    static_assert(randomizerSequence<4>() == std::array<uint8_t, 4>{0x03, 0xF6, 0x08, 0x34},
                  "randomizerSequence must be the sequence of the standards");

    /**
     * @brief Check bytes of a cyclic code for a block: the remainder of its division by the generator polynomial.
     * @param block      Bytes in front of the check bytes.
     * @param remainders Check bytes of a block of a single byte, for each of its values.
     */
    template <std::size_t Size>
    [[nodiscard]] std::array<uint8_t, Size> checkBytes(
        std::span<const uint8_t> block, const std::array<std::array<uint8_t, Size>, 256>& remainders) noexcept {
        std::array<uint8_t, Size> check{};
        for (const uint8_t byte: block) {
            const auto& remainder{remainders[byte ^ check.front()]};
            std::shift_left(check.begin(), check.end(), 1);
            check.back() = 0;
            std::ranges::transform(check, remainder, check.begin(), std::bit_xor<uint8_t>{});
        }
        return check;
    }
}  // namespace pidvb
