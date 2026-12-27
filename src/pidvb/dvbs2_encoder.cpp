/**
 * @file dvbs2_encoder.cpp
 * @brief DVB-S2 channel encoder implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "dvbs2_encoder.h"

#include <algorithm>
#include <functional>
#include <ranges>
#include <span>
#include <string_view>

namespace pidvb {
    namespace {
        /**
         * @brief Number of bytes of the header of a baseband frame.
         */
        constexpr std::size_t BBHEADER_SIZE{10};

        /**
         * @brief First byte of the header: a single transport stream, constant coding and modulation, roll-off 0.35.
         */
        constexpr uint8_t MATYPE_1{0b1111'0000};

        /**
         * @brief Number of bytes of the longest baseband frame.
         */
        constexpr std::size_t MAX_BBFRAME_SIZE{
            std::ranges::max(DVBS2_CODE_RATES, {}, &Dvbs2CodeRate::bbframeSize).bbframeSize};

        /**
         * @brief Sequence every baseband frame is randomized with.
         */
        constexpr auto BB_SCRAMBLING{randomizerSequence<MAX_BBFRAME_SIZE>()};

        /**
         * @brief Checksum of a packet and of the header of a baseband frame: the CRC-8 with the polynomial
         *        x^8 + x^7 + x^6 + x^4 + x^2 + 1 from the initial value 0.
         */
        template <std::ranges::input_range Bytes>
        [[nodiscard]] constexpr uint8_t checksum(const Bytes& bytes) noexcept {
            uint8_t crc{0};
            for (const auto byte: bytes) {
                crc ^= static_cast<uint8_t>(byte);
                for (int bit{0}; bit < 8; ++bit) {
                    crc = static_cast<uint8_t>((crc << 1) ^ ((crc & 0x80U) != 0 ? 0xD5U : 0U));
                }
            }
            return crc;
        }

        static_assert(checksum(std::string_view{"123456789"}) == 0xBC, "checksum must be the CRC-8 of DVB-S2");

        /**
         * @brief Minimal polynomials of the BCH code of short frames, bit n being the coefficient of x^n (table 6b).
         */
        constexpr std::array<uint32_t, 12> BCH_POLYNOMIALS{
            0b100'0000'0010'1011,
            0b100'1001'0100'0001,
            0b100'0110'0100'0111,
            0b101'0101'1001'0001,
            0b110'1011'0101'0101,
            0b110'0011'1000'1001,
            0b110'1100'1110'0101,
            0b100'1111'0010'0001,
            0b100'0110'0000'1111,
            0b101'1010'0100'1001,
            0b101'1000'0001'0001,
            0b110'0101'1110'1111,
        };

        /**
         * @brief Remainders of the bytes 0 - 255, in front of BCH_CHECK_BYTES zero bytes, in the division by the
         *        generator polynomial of the BCH code: the product of BCH_POLYNOMIALS.
         */
        [[nodiscard]] constexpr std::array<std::array<uint8_t, BCH_CHECK_BYTES>, 256> bchRemainders() noexcept {
            constexpr std::size_t DEGREE{BCH_CHECK_BYTES * 8};
            // Coefficients of the generator polynomial, that of x^0 first.
            std::array<bool, DEGREE + 1> generator{true};
            for (const uint32_t factor: BCH_POLYNOMIALS) {
                std::array<bool, DEGREE + 1> product{};
                for (std::size_t power{0}; power <= DEGREE; ++power) {
                    for (std::size_t shift{0}; shift <= std::min<std::size_t>(power, 14); ++shift) {
                        product[power] = product[power] != (((factor >> shift) & 1U) != 0 && generator[power - shift]);
                    }
                }
                generator = product;
            }
            // Generator polynomial without its highest term, as bytes with the highest power first.
            std::array<uint8_t, BCH_CHECK_BYTES> divisor{};
            for (std::size_t power{0}; power < DEGREE; ++power) {
                divisor[BCH_CHECK_BYTES - 1 - (power / 8)] |=
                    static_cast<uint8_t>((generator[power] ? 1U : 0U) << (power % 8));
            }

            // The remainder of a byte follows from that of its upper seven bits, shifted, and from its lowest bit.
            std::array<std::array<uint8_t, BCH_CHECK_BYTES>, 256> remainders{};
            for (std::size_t byte{1}; byte < remainders.size(); ++byte) {
                const auto& upper{remainders[byte / 2]};
                const bool subtract{((upper.front() & 0x80U) != 0) != (byte % 2 != 0)};
                for (std::size_t index{0}; index < upper.size(); ++index) {
                    const uint32_t next{index + 1 < upper.size() ? upper[index + 1] : 0U};
                    remainders[byte][index] = static_cast<uint8_t>((upper[index] << 1) | (next >> 7));
                    remainders[byte][index] ^= subtract ? divisor[index] : uint8_t{0};
                }
            }
            return remainders;
        }

        constexpr auto BCH_REMAINDERS{bchRemainders()};

        /**
         * @brief Symbols of the header of a physical layer frame for short frames without pilots: the start of frame
         *        and the MODCOD, two-phase modulated in turn on the diagonals of 45 and 135 degrees.
         */
        [[nodiscard]] std::array<uint8_t, PLHEADER_SYMBOLS> makeHeader(uint8_t modcod) noexcept {
            constexpr uint32_t START_OF_FRAME{0x18D2E82};
            constexpr int START_OF_FRAME_BITS{26};
            constexpr uint64_t MODCOD_SCRAMBLING{0x719D'83C9'5342'2DFA};
            // Rows of the generator matrix of the MODCOD, the one of its highest bit first, and that of short frames.
            constexpr std::array<uint32_t, 5> MODCOD_ROWS{
                0x5555'5555, 0x3333'3333, 0x0F0F'0F0F, 0x00FF'00FF, 0x0000'FFFF};
            constexpr uint32_t SHORT_FRAME_ROW{0xFFFF'FFFF};

            uint32_t code{SHORT_FRAME_ROW};
            for (std::size_t row{0}; row < MODCOD_ROWS.size(); ++row) {
                code ^= ((modcod >> (MODCOD_ROWS.size() - 1 - row)) & 1U) != 0 ? MODCOD_ROWS[row] : 0U;
            }

            std::array<uint8_t, PLHEADER_SYMBOLS> header{};
            for (std::size_t index{0}; index < header.size(); ++index) {
                uint32_t bit{};
                if (index < START_OF_FRAME_BITS) {
                    bit = START_OF_FRAME >> (START_OF_FRAME_BITS - 1 - index);
                } else {
                    // Without pilots every bit of the code is sent twice.
                    const std::size_t position{index - START_OF_FRAME_BITS};
                    bit = (code >> (31 - (position / 2))) ^ static_cast<uint32_t>(MODCOD_SCRAMBLING >> (63 - position));
                }
                header[index] = static_cast<uint8_t>((index % 2) + (std::size_t{2} * (bit & 1U)));
            }
            return header;
        }

        /**
         * @brief Quadrants by which the symbols behind the header are turned: the Gold sequence number 0.
         */
        [[nodiscard]] std::array<uint8_t, FRAME_SYMBOLS> makeScrambling() {
            constexpr std::size_t SECOND_BIT_OFFSET{131'072};

            // Shift registers of the two sequences: bit n holds the element n ahead of the current one.
            uint32_t x{1};
            uint32_t y{0x3FFFF};
            std::vector<uint8_t> sequence(SECOND_BIT_OFFSET + FRAME_SYMBOLS);
            for (uint8_t& element: sequence) {
                element = static_cast<uint8_t>((x ^ y) & 1U);
                x       = (x >> 1) | (((x ^ (x >> 7)) & 1U) << 17);
                y       = (y >> 1) | (((y ^ (y >> 5) ^ (y >> 7) ^ (y >> 10)) & 1U) << 17);
            }

            std::array<uint8_t, FRAME_SYMBOLS> scrambling{};
            for (std::size_t index{0}; index < scrambling.size(); ++index) {
                scrambling[index] = static_cast<uint8_t>((2 * sequence[index + SECOND_BIT_OFFSET]) + sequence[index]);
            }
            return scrambling;
        }
    }  // namespace

    Dvbs2Encoder::Dvbs2Encoder(const Dvbs2CodeRate& codeRate)
        : codeRate_{codeRate},
          header_{makeHeader(codeRate.modcod)},
          scrambling_{makeScrambling()},
          frame_(BBHEADER_SIZE) {
        frame_.reserve(codeRate.bbframeSize + BCH_CHECK_BYTES);
    }

    double Dvbs2Encoder::bitsPerSymbol() const noexcept {
        return static_cast<double>((codeRate_.bbframeSize - BBHEADER_SIZE) * 8) / (PLHEADER_SYMBOLS + FRAME_SYMBOLS);
    }

    void Dvbs2Encoder::encode(const TsPacket& packet, std::vector<uint8_t>& symbols) {
        // The checksum of the packet in front takes the place of the sync byte.
        TsPacket userPacket{packet};
        userPacket.front() = packetChecksum_;
        packetChecksum_    = checksum(packet | std::views::drop(1));
        for (std::size_t index{0}; index < userPacket.size(); ++index) {
            frame_.push_back(userPacket[index]);
            if (frame_.size() == codeRate_.bbframeSize) {
                appendFrame(symbols);
                frame_.resize(BBHEADER_SIZE);
                // The rest of this packet comes first in the next frame.
                firstPacketOffset_ = userPacket.size() - 1 - index;
            }
        }
    }

    void Dvbs2Encoder::appendFrame(std::vector<uint8_t>& symbols) {
        // Baseband frame: the header in front of the packets, then the whole frame randomized.
        constexpr std::size_t PACKET_BITS{TS_PACKET_SIZE * 8};
        const std::size_t dataFieldBits{(codeRate_.bbframeSize - BBHEADER_SIZE) * 8};
        const std::size_t firstPacketBit{firstPacketOffset_ * 8};
        const std::array<uint8_t, BBHEADER_SIZE - 1> bbheader{
            MATYPE_1,
            0,
            static_cast<uint8_t>(PACKET_BITS >> 8),
            static_cast<uint8_t>(PACKET_BITS),
            static_cast<uint8_t>(dataFieldBits >> 8),
            static_cast<uint8_t>(dataFieldBits),
            TS_SYNC_BYTE,
            static_cast<uint8_t>(firstPacketBit >> 8),
            static_cast<uint8_t>(firstPacketBit),
        };
        std::ranges::copy(bbheader, frame_.begin());
        frame_[bbheader.size()] = checksum(bbheader);
        std::ranges::transform(frame_, BB_SCRAMBLING, frame_.begin(), std::bit_xor<uint8_t>{});
        const auto check{checkBytes(frame_, BCH_REMAINDERS)};
        frame_.insert(frame_.end(), check.begin(), check.end());

        // Bits of the frame: the information bits and, added up from them, the parity bits of the LDPC code.
        std::array<uint8_t, FECFRAME_BITS> bits{};
        const std::size_t informationBits{codeRate_.informationBits()};
        const auto parity{std::span{bits}.subspan(informationBits)};
        const std::size_t addressStep{parity.size() / LDPC_GROUP_BITS};
        auto addresses{codeRate_.addresses};
        for (std::size_t group{0}; group < informationBits / LDPC_GROUP_BITS; ++group) {
            const std::size_t rowSize{group < codeRate_.longRows ? codeRate_.longRowSize : SHORT_ROW_SIZE};
            for (std::size_t index{0}; index < LDPC_GROUP_BITS; ++index) {
                const std::size_t position{(group * LDPC_GROUP_BITS) + index};
                bits[position] = (frame_[position / 8] >> (7 - (position % 8))) & 1U;
                for (const uint16_t address: addresses.first(rowSize)) {
                    parity[(address + (index * addressStep)) % parity.size()] ^= bits[position];
                }
            }
            addresses = addresses.subspan(rowSize);
        }
        for (std::size_t index{1}; index < parity.size(); ++index) {
            parity[index] ^= parity[index - 1];
        }

        symbols.insert(symbols.end(), header_.begin(), header_.end());
        for (std::size_t index{0}; index < FRAME_SYMBOLS; ++index) {
            symbols.push_back((qpskQuadrant(bits[2 * index], bits[(2 * index) + 1]) + scrambling_[index]) % 4);
        }
    }
}  // namespace pidvb
