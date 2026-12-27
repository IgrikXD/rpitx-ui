/**
 * @file dvb_receiver.h
 * @brief Receiving side of DVB-S and DVB-S2 for the unit tests, without error correction.
 *
 * Written from the standards alone: EN 300 421 V1.1.2 (DVB-S) for the energy dispersal, the Reed-Solomon code,
 * the interleaver and the convolutional code, EN 302 307-1 V1.4.1 (DVB-S2) for the header and the scrambling of
 * a physical layer frame, the LDPC and BCH codes and the baseband frame. The clauses are named at the functions.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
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
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

namespace dvb_receiver {
    /**
     * @brief Bit pair I, Q of the symbols in the quadrants 0 - 3, at 45, 135, 225 and 315 degrees: figure 5 of
     *        EN 300 421 and figure 9 of EN 302 307-1.
     */
    inline constexpr std::array<std::array<uint8_t, 2>, 4> BITS_OF_QUADRANT{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};

    /**
     * @brief Bits of symbols: I and Q of one symbol after the other.
     */
    [[nodiscard]] inline std::vector<uint8_t> bitsOf(std::span<const uint8_t> symbols) {
        std::vector<uint8_t> bits;
        bits.reserve(2 * symbols.size());
        for (const uint8_t symbol: symbols) {
            bits.insert(bits.end(), BITS_OF_QUADRANT[symbol].begin(), BITS_OF_QUADRANT[symbol].end());
        }
        return bits;
    }

    /**
     * @brief Bytes of bits, the most significant bit of a byte first; bits that fill no byte are left out.
     */
    [[nodiscard]] inline std::vector<uint8_t> bytesOf(std::span<const uint8_t> bits) {
        std::vector<uint8_t> bytes(bits.size() / 8);
        for (std::size_t bit{0}; bit < bytes.size() * 8; ++bit) {
            bytes[bit / 8] = static_cast<uint8_t>((bytes[bit / 8] << 1U) | bits[bit]);
        }
        return bytes;
    }

    /**
     * @brief First bytes of the pseudo-random binary sequence 1 + X^14 + X^15, loaded with 100101010000000: the
     *        sum of the stages 14 and 15 is the output and enters stage 1 (figure 2 of EN 300 421, figure 5 of
     *        EN 302 307-1).
     */
    [[nodiscard]] inline std::vector<uint8_t> prbsBytes(std::size_t count) {
        std::array<uint8_t, 15> stages{1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0};
        std::vector<uint8_t> bits(count * 8);
        for (uint8_t& bit: bits) {
            bit = stages[13] ^ stages[14];
            std::ranges::rotate(stages, stages.end() - 1);
            stages[0] = bit;
        }
        return bytesOf(bits);
    }

    /**
     * @brief Input bits of the convolutional code of DVB-S from its coded bits X1 Y1 X2 Y2 ..., received
     *        without errors (EN 300 421 4.4.3).
     *
     * With G1 = 1 + D + D^2 + D^3 + D^6 (171 octal) for X and G2 = 1 + D^2 + D^3 + D^5 + D^6 (133 octal) for Y,
     * (1 + D + D^2 + D^3 + D^4) G1 + (D^2 + D^4) G2 = 1: the input is the sum of X and its four predecessors
     * and of the Y two and four bits back. The encoder starts with zeros in its register.
     */
    [[nodiscard]] inline std::vector<uint8_t> convolutionalInputOf(std::span<const uint8_t> codedBits) {
        const auto coded{[codedBits](std::size_t bit, std::size_t delay, std::size_t output) -> uint8_t {
            return bit >= delay ? codedBits[(2 * (bit - delay)) + output] : uint8_t{0};
        }};
        std::vector<uint8_t> input(codedBits.size() / 2);
        for (std::size_t bit{0}; bit < input.size(); ++bit) {
            input[bit] = coded(bit, 0, 0) ^ coded(bit, 1, 0) ^ coded(bit, 2, 0) ^ coded(bit, 3, 0) ^ coded(bit, 4, 0) ^
                         coded(bit, 2, 1) ^ coded(bit, 4, 1);
        }
        return input;
    }

    /**
     * @brief Bytes of a packet behind the Reed-Solomon code of DVB-S.
     */
    inline constexpr std::size_t CODED_PACKET_BYTES{204};

    /**
     * @brief Coded packets of an interleaved byte stream that starts with a sync byte (EN 300 421 4.4.2).
     *
     * Branch j of the interleaver, which takes every twelfth byte, delays it by 17 j cells of 12 bytes: j
     * packets. The packets whose last bytes have not left the interleaver yet are left out.
     */
    [[nodiscard]] inline std::vector<uint8_t> deinterleaved(std::span<const uint8_t> stream) {
        constexpr std::size_t branches{12};
        const std::size_t packets{stream.size() / CODED_PACKET_BYTES};
        std::vector<uint8_t> bytes;
        for (std::size_t byte{0}; packets >= branches && byte < (packets - (branches - 1)) * CODED_PACKET_BYTES;
             ++byte) {
            bytes.push_back(stream[byte + ((byte % branches) * CODED_PACKET_BYTES)]);
        }
        return bytes;
    }

    /**
     * @brief Product of two elements of GF(2^8) with the field polynomial x^8 + x^4 + x^3 + x^2 + 1.
     */
    [[nodiscard]] constexpr uint8_t fieldProduct(uint8_t left, uint8_t right) {
        unsigned product{0};
        unsigned multiple{left};
        for (unsigned bit{0}; bit < 8; ++bit) {
            if (((right >> bit) & 1U) != 0) {
                product ^= multiple;
            }
            multiple <<= 1U;
            if ((multiple & 0x100U) != 0) {
                multiple ^= 0x11DU;
            }
        }
        return static_cast<uint8_t>(product);
    }

    /**
     * @brief Whether a coded packet is a codeword of RS(204, 188): its polynomial, the first byte the highest
     *        coefficient, has the 16 roots 02^0 .. 02^15 of the code generator polynomial (EN 300 421 4.4.2).
     */
    [[nodiscard]] inline bool isReedSolomonCodeword(std::span<const uint8_t> codedPacket) {
        uint8_t root{1};
        for (int power{0}; power < 16; ++power) {
            uint8_t value{0};
            for (const uint8_t byte: codedPacket) {
                value = fieldProduct(value, root) ^ byte;
            }
            if (value != 0) {
                return false;
            }
            root = fieldProduct(root, 2);
        }
        return true;
    }

    /**
     * @brief Transport stream packets of coded packets, the first of which starts a group of eight
     *        (EN 300 421 4.4.1).
     *
     * The pseudo-random sequence starts behind the inverted sync byte of the first packet of a group and runs
     * on, unused, over the sync bytes of the other seven. A sync byte that is not B8 hex at the start of a
     * group and 47 hex elsewhere comes out as another value than 47 hex.
     */
    [[nodiscard]] inline std::vector<uint8_t> derandomized(std::span<const uint8_t> codedPackets) {
        constexpr std::size_t packetBytes{188};
        constexpr std::size_t groupPackets{8};
        const std::vector<uint8_t> sequence{prbsBytes((groupPackets * packetBytes) - 1)};
        std::vector<uint8_t> packets;
        for (std::size_t packet{0}; packet < codedPackets.size() / CODED_PACKET_BYTES; ++packet) {
            const std::size_t groupByte{(packet % groupPackets) * packetBytes};
            for (std::size_t byte{0}; byte < packetBytes; ++byte) {
                uint8_t mask{0};
                if (byte != 0) {
                    mask = sequence[groupByte + byte - 1];
                } else if (groupByte == 0) {
                    mask = 0xFF;
                }
                packets.push_back(codedPackets[(packet * CODED_PACKET_BYTES) + byte] ^ mask);
            }
        }
        return packets;
    }

    /**
     * @brief Symbols of the header of a physical layer frame of DVB-S2.
     */
    inline constexpr std::size_t PLHEADER_SYMBOLS{90};

    /**
     * @brief Symbols of the frame behind the header of a physical layer frame.
     */
    inline constexpr std::size_t FRAME_SYMBOLS{8'100};

    /**
     * @brief Bits of a short frame behind its error correction.
     */
    inline constexpr std::size_t FRAME_BITS{16'200};

    /**
     * @brief Header of a physical layer frame of QPSK symbols in a short frame without pilots, as quadrants
     *        (EN 302 307-1 5.5.2).
     *
     * The start of frame 18D2E82 hex is followed by the 64 bits of the PLS code: the five bits of MODCOD and the
     * bit for a short frame multiply the rows of the generator matrix of figure 13b, every bit of the result is
     * sent twice (no pilots) and the scrambling sequence of 5.5.2.4 is added. The first, third ... bit is sent
     * at 45 degrees for a 0 and at 225 degrees for a 1, the second, fourth ... at 135 and 315 degrees.
     */
    [[nodiscard]] inline std::array<uint8_t, PLHEADER_SYMBOLS> plHeaderOf(unsigned modcod) {
        constexpr uint32_t startOfFrame{0x18D2E82};
        constexpr std::array<uint32_t, 6> generator{
            0x55555555, 0x33333333, 0x0F0F0F0F, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF};
        constexpr std::string_view scrambling{"0111000110011101100000111100100101010011010000100010110111111010"};
        const unsigned signalling{(modcod << 1U) | 1U};
        uint32_t code{0};
        for (std::size_t row{0}; row < generator.size(); ++row) {
            if (((signalling >> (5U - row)) & 1U) != 0) {
                code ^= generator[row];
            }
        }
        std::vector<uint8_t> bits;
        for (int bit{25}; bit >= 0; --bit) {
            bits.push_back(static_cast<uint8_t>((startOfFrame >> static_cast<unsigned>(bit)) & 1U));
        }
        for (std::size_t bit{0}; bit < scrambling.size(); ++bit) {
            const auto codeBit{static_cast<uint8_t>((code >> (31U - (bit / 2))) & 1U)};
            bits.push_back(codeBit ^ static_cast<uint8_t>(scrambling[bit] == '1' ? 1 : 0));
        }
        std::array<uint8_t, PLHEADER_SYMBOLS> header{};
        for (std::size_t symbol{0}; symbol < header.size(); ++symbol) {
            const unsigned secondOfPair{symbol % 2 == 0 ? 0U : 1U};
            header[symbol] = static_cast<uint8_t>((2U * bits[symbol]) + secondOfPair);
        }
        return header;
    }

    /**
     * @brief Quarter turns by which the symbols behind a header are turned: the scrambling sequence number 0
     *        (EN 302 307-1 5.5.4).
     *
     * x(i + 18) = x(i + 7) + x(i) from x(0) = 1 and 17 zeros, y(i + 18) = y(i + 10) + y(i + 7) + y(i + 5) + y(i)
     * from 18 ones, z = x + y and R(i) = 2 z(i + 131072) + z(i).
     */
    [[nodiscard]] inline std::vector<uint8_t> scramblingOf(std::size_t symbols) {
        constexpr std::size_t offset{131'072};
        std::vector<uint8_t> x(offset + symbols + 18, 0);
        std::vector<uint8_t> y(x.size(), 1);
        x[0] = 1;
        for (std::size_t element{0}; element + 18 < x.size(); ++element) {
            x[element + 18] = x[element + 7] ^ x[element];
            y[element + 18] = y[element + 10] ^ y[element + 7] ^ y[element + 5] ^ y[element];
        }
        std::vector<uint8_t> turns(symbols);
        for (std::size_t symbol{0}; symbol < symbols; ++symbol) {
            turns[symbol] =
                static_cast<uint8_t>((2 * (x[symbol + offset] ^ y[symbol + offset])) + (x[symbol] ^ y[symbol]));
        }
        return turns;
    }

    /**
     * @brief The 16200 bits of a frame from its 8100 symbols behind the header: every symbol turned back and
     *        read as two bits (EN 302 307-1 5.5.4, 5.4.1).
     */
    [[nodiscard]] inline std::vector<uint8_t> frameBitsOf(std::span<const uint8_t> frameSymbols) {
        // The turns of a frame are the same for every frame: the long sequences behind them are built once
        static const std::vector<uint8_t> turns{scramblingOf(FRAME_SYMBOLS)};
        std::vector<uint8_t> symbols(frameSymbols.size());
        std::ranges::transform(frameSymbols, turns, symbols.begin(), [](uint8_t symbol, uint8_t turn) {
            return static_cast<uint8_t>((symbol + 4U - turn) % 4U);
        });
        return bitsOf(symbols);
    }

    /**
     * @brief Parity bits of the LDPC code of a short frame for its information bits (EN 302 307-1 5.3.2).
     *
     * Bit m of a group of 360 information bits is added to the parity bits at the addresses of the row of its
     * group, each moved on by m q; then every parity bit takes up the one before it.
     *
     * @param information Information bits.
     * @param addresses   Rows of parity bit addresses of annex C, one behind the other.
     * @param longRows    Number of rows at the start of the table that are longer than three addresses.
     * @param longRowSize Number of addresses of those rows.
     * @param q           Constant of the code rate (table 7b).
     */
    [[nodiscard]] inline std::vector<uint8_t> ldpcParityOf(std::span<const uint8_t> information,
                                                           std::span<const uint16_t> addresses, std::size_t longRows,
                                                           std::size_t longRowSize, std::size_t q) {
        constexpr std::size_t groupBits{360};
        std::vector<uint8_t> parity(FRAME_BITS - information.size());
        for (std::size_t group{0}; group < information.size() / groupBits; ++group) {
            const std::size_t rowSize{group < longRows ? longRowSize : 3};
            for (std::size_t bit{0}; bit < groupBits; ++bit) {
                for (const uint16_t address: addresses.first(rowSize)) {
                    parity[(address + (bit * q)) % parity.size()] ^= information[(group * groupBits) + bit];
                }
            }
            addresses = addresses.subspan(rowSize);
        }
        for (std::size_t bit{1}; bit < parity.size(); ++bit) {
            parity[bit] ^= parity[bit - 1];
        }
        return parity;
    }

    /**
     * @brief Whether bits are a codeword of the BCH code of short frames: divisible by the product of the twelve
     *        polynomials of table 6b of EN 302 307-1 (5.3.1). The first bit is the highest coefficient.
     */
    [[nodiscard]] inline bool isBchCodeword(std::span<const uint8_t> bits) {
        const std::initializer_list<std::initializer_list<std::size_t>> factors{
            {0, 1, 3, 5, 14},
            {0, 6, 8, 11, 14},
            {0, 1, 2, 6, 9, 10, 14},
            {0, 4, 7, 8, 10, 12, 14},
            {0, 2, 4, 6, 8, 9, 11, 13, 14},
            {0, 3, 7, 8, 9, 13, 14},
            {0, 2, 5, 6, 7, 10, 11, 13, 14},
            {0, 5, 8, 9, 10, 11, 14},
            {0, 1, 2, 3, 9, 10, 14},
            {0, 3, 6, 9, 11, 12, 14},
            {0, 4, 11, 12, 14},
            {0, 1, 2, 3, 5, 6, 7, 8, 10, 13, 14},
        };
        // Coefficients of the generator polynomial, the one of x^0 first
        std::vector<uint8_t> generator{1};
        for (const auto& factor: factors) {
            std::vector<uint8_t> product(generator.size() + 14, 0);
            for (const std::size_t exponent: factor) {
                for (std::size_t term{0}; term < generator.size(); ++term) {
                    product[term + exponent] ^= generator[term];
                }
            }
            generator = product;
        }
        std::ranges::reverse(generator);

        std::vector<uint8_t> remainder{bits.begin(), bits.end()};
        for (std::size_t bit{0}; bit + generator.size() <= remainder.size(); ++bit) {
            if (remainder[bit] != 0) {
                for (std::size_t term{0}; term < generator.size(); ++term) {
                    remainder[bit + term] ^= generator[term];
                }
            }
        }
        return std::ranges::all_of(remainder, [](uint8_t bit) { return bit == 0; });
    }

    /**
     * @brief CRC-8 of bytes: the remainder of their bits, multiplied by X^8, after division by
     *        X^8 + X^7 + X^6 + X^4 + X^2 + 1 (EN 302 307-1 5.1.4).
     */
    [[nodiscard]] inline uint8_t crc8Of(std::span<const uint8_t> bytes) {
        unsigned crc{0};
        for (const uint8_t byte: bytes) {
            for (int bit{7}; bit >= 0; --bit) {
                const unsigned feedback{((crc >> 7U) ^ (static_cast<unsigned>(byte) >> static_cast<unsigned>(bit))) &
                                        1U};
                crc = (crc << 1U) & 0xFFU;
                if (feedback != 0) {
                    crc ^= 0xD5U;
                }
            }
        }
        return static_cast<uint8_t>(crc);
    }

    /**
     * @brief Baseband frame of the first bits of a frame: its bytes with the pseudo-random sequence, which
     *        starts anew with every frame, taken off (EN 302 307-1 5.2.2).
     */
    [[nodiscard]] inline std::vector<uint8_t> basebandFrameOf(std::span<const uint8_t> frameBits, std::size_t bytes) {
        std::vector<uint8_t> frame{bytesOf(frameBits.first(bytes * 8))};
        std::ranges::transform(frame, prbsBytes(bytes), frame.begin(), std::bit_xor<uint8_t>{});
        return frame;
    }
}  // namespace dvb_receiver
