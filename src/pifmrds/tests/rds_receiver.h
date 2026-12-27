/**
 * @file rds_receiver.h
 * @brief Receiving side of EN 50067:1998 for the unit tests: checkwords, groups and a demodulator.
 *
 * Written from the standard alone: the checkword by the polynomial division of 2.3, the offset words of table A.1,
 * the synchronous demodulation, the biphase symbol and the differential decoding of 1.4 - 1.7 and the block
 * synchronisation of 2.4.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace rds_receiver {
    /**
     * @brief Information words of a group.
     */
    inline constexpr std::size_t BLOCKS_PER_GROUP{4};

    /**
     * @brief Bits of a block: 16 of the information word and 10 of the checkword.
     */
    inline constexpr std::size_t BLOCK_BITS{26};

    /**
     * @brief Bits of a group.
     */
    inline constexpr std::size_t GROUP_BITS{BLOCKS_PER_GROUP * BLOCK_BITS};

    /**
     * @brief Samples of a bit at 228 kHz: the subcarrier of 57 kHz divided by 48 clocks 1187.5 bit/s.
     */
    inline constexpr std::size_t SAMPLES_PER_BIT{192};

    /**
     * @brief Offset words A, B, C and D of blocks 1 to 4 of a version A group (table A.1).
     */
    inline constexpr std::array<uint16_t, BLOCKS_PER_GROUP> OFFSET_WORDS{
        0b0011111100, 0b0110011000, 0b0101101000, 0b0110110100};

    /**
     * @brief Checkword of an information word in the block with the given offset word (2.3): the remainder of
     *        the word multiplied by x^10 after division by g(x) = x^10 + x^8 + x^7 + x^5 + x^4 + x^3 + 1, plus
     *        the offset word.
     */
    [[nodiscard]] constexpr uint16_t checkwordOf(uint16_t informationWord, uint16_t offsetWord) {
        constexpr uint32_t generator{0b10110111001};
        uint32_t remainder{static_cast<uint32_t>(informationWord) << 10U};
        for (int bit{25}; bit >= 10; --bit) {
            if ((remainder & (uint32_t{1} << static_cast<unsigned>(bit))) != 0U) {
                remainder ^= generator << static_cast<unsigned>(bit - 10);
            }
        }
        return static_cast<uint16_t>(remainder ^ offsetWord);
    }

    /**
     * @brief Group as received: the information word and the checkword of each of its four blocks.
     */
    struct Group {
        std::array<uint16_t, BLOCKS_PER_GROUP> words{};
        std::array<uint16_t, BLOCKS_PER_GROUP> checkwords{};

        /**
         * @brief Whether every block carries the checkword of its word and its place in the group.
         */
        [[nodiscard]] constexpr bool valid() const {
            for (std::size_t block{0}; block < BLOCKS_PER_GROUP; ++block) {
                if (checkwords[block] != checkwordOf(words[block], OFFSET_WORDS[block])) {
                    return false;
                }
            }
            return true;
        }

        /**
         * @brief Group type code, the four most significant bits of block 2 (figure 9).
         */
        [[nodiscard]] constexpr int typeCode() const {
            return words[1] >> 12U;
        }
    };

    /**
     * @brief Group of 104 bits, each block most significant bit first with its checkword behind the word.
     */
    [[nodiscard]] inline Group groupOf(std::span<const int> bits) {
        Group group;
        for (std::size_t block{0}; block < BLOCKS_PER_GROUP; ++block) {
            for (std::size_t bit{0}; bit < BLOCK_BITS; ++bit) {
                uint16_t& field{bit < 16 ? group.words[block] : group.checkwords[block]};
                field = static_cast<uint16_t>((field << 1U) | static_cast<unsigned>(bits[(block * BLOCK_BITS) + bit]));
            }
        }
        return group;
    }

    /**
     * @brief Source bits of a 57 kHz subcarrier sampled at 228 kHz, or of a multiplex signal that holds it.
     *
     * The signal is multiplied by the subcarrier, the two halves of every biphase symbol are integrated and
     * compared, and the symbols are decoded differentially. The clock phase is the one of 48 that opens the eye
     * widest. The subcarrier has to cross zero at the samples with an even index.
     */
    [[nodiscard]] inline std::vector<int> demodulate(std::span<const float> signal) {
        constexpr std::size_t halfBit{SAMPLES_PER_BIT / 2};
        const auto symbols{[signal](std::size_t clockPhase, std::vector<int>& bits) {
            double eyeOpening{0.0};
            for (std::size_t start{clockPhase}; start + SAMPLES_PER_BIT <= signal.size(); start += SAMPLES_PER_BIT) {
                double firstHalf{0.0};
                double secondHalf{0.0};
                // The subcarrier sin(pi n / 2) is +1 and -1 at the samples 1 and 3 of every four
                for (std::size_t n{start | 1U}; n < start + SAMPLES_PER_BIT; n += 2) {
                    const double product{(n % 4 == 1) ? signal[n] : -signal[n]};
                    if (n < start + halfBit) {
                        firstHalf += product;
                    } else {
                        secondHalf += product;
                    }
                }
                eyeOpening += std::abs(firstHalf - secondHalf);
                bits.push_back(firstHalf > secondHalf ? 1 : 0);
            }
            return eyeOpening;
        }};

        std::vector<int> encodedBits;
        double widestEye{-1.0};
        for (std::size_t clockPhase{0}; clockPhase < SAMPLES_PER_BIT; clockPhase += 4) {
            std::vector<int> candidate;
            if (const double eyeOpening{symbols(clockPhase, candidate)}; eyeOpening > widestEye) {
                widestEye   = eyeOpening;
                encodedBits = candidate;
            }
        }

        // Table 2 of 1.6: a source bit is the sum modulo two of two successive received bits
        std::vector<int> sourceBits;
        for (std::size_t bit{1}; bit < encodedBits.size(); ++bit) {
            sourceBits.push_back(encodedBits[bit] ^ encodedBits[bit - 1]);
        }
        return sourceBits;
    }

    /**
     * @brief Groups of a stream of source bits, from the first place on where four blocks in a row carry the
     *        checkwords of blocks 1 to 4 (2.4); empty when there is none.
     */
    [[nodiscard]] inline std::vector<Group> groupsOf(const std::vector<int>& bits) {
        std::optional<std::size_t> firstGroup;
        for (std::size_t start{0}; start + GROUP_BITS <= bits.size() && firstGroup.has_value() == false; ++start) {
            if (groupOf(std::span{bits}.subspan(start, GROUP_BITS)).valid()) {
                firstGroup = start;
            }
        }

        std::vector<Group> groups;
        for (std::size_t start{firstGroup.value_or(bits.size())}; start + GROUP_BITS <= bits.size();
             start += GROUP_BITS) {
            groups.push_back(groupOf(std::span{bits}.subspan(start, GROUP_BITS)));
        }
        return groups;
    }
}  // namespace rds_receiver
