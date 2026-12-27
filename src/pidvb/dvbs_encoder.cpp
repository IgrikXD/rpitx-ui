/**
 * @file dvbs_encoder.cpp
 * @brief DVB-S channel encoder implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "dvbs_encoder.h"

#include <algorithm>
#include <bit>
#include <functional>
#include <ranges>
#include <span>

namespace pidvb {
    namespace {
        /**
         * @brief Number of packets the energy dispersal repeats after.
         */
        constexpr std::size_t DISPERSAL_PACKETS{8};

        /**
         * @brief Bytes that DISPERSAL_PACKETS packets are combined with by exclusive or: the pseudo-random sequence
         *        between the sync bytes; the sync byte of the first packet is inverted, the others stay as they are.
         */
        [[nodiscard]] constexpr std::array<uint8_t, DISPERSAL_PACKETS * TS_PACKET_SIZE> energyDispersal() noexcept {
            const auto sequence{randomizerSequence<(DISPERSAL_PACKETS * TS_PACKET_SIZE) - 1>()};
            std::array<uint8_t, DISPERSAL_PACKETS * TS_PACKET_SIZE> dispersal{0xFF};
            for (std::size_t index{1}; index < dispersal.size(); ++index) {
                dispersal[index] = index % TS_PACKET_SIZE == 0 ? uint8_t{0} : sequence[index - 1];
            }
            return dispersal;
        }

        constexpr auto ENERGY_DISPERSAL{energyDispersal()};

        /**
         * @brief Number of check bytes of the Reed-Solomon code.
         */
        constexpr std::size_t CHECK_BYTES{CODED_PACKET_SIZE - TS_PACKET_SIZE};

        /**
         * @brief Product of two elements of the Galois field GF(2^8) with the polynomial x^8 + x^4 + x^3 + x^2 + 1.
         */
        [[nodiscard]] constexpr uint8_t multiply(uint8_t a, uint8_t b) noexcept {
            uint32_t product{0};
            for (uint32_t factor{a}; b != 0; b = static_cast<uint8_t>(b >> 1)) {
                product ^= (b & 1U) != 0 ? factor : 0U;
                factor = (factor << 1) ^ ((factor & 0x80U) != 0 ? 0x11DU : 0U);
            }
            return static_cast<uint8_t>(product);
        }

        /**
         * @brief Generator polynomial of the Reed-Solomon code, the product of (x + 2^0) ... (x + 2^15), without its
         *        highest term; the coefficient of x^15 comes first.
         */
        [[nodiscard]] constexpr std::array<uint8_t, CHECK_BYTES> generatorPolynomial() noexcept {
            std::array<uint8_t, CHECK_BYTES + 1> polynomial{1};
            uint8_t root{1};
            for (std::size_t degree{1}; degree <= CHECK_BYTES; ++degree) {
                for (std::size_t index{degree}; index > 0; --index) {
                    polynomial[index] ^= multiply(polynomial[index - 1], root);
                }
                root = multiply(root, 2);
            }
            std::array<uint8_t, CHECK_BYTES> generator{};
            std::ranges::copy(polynomial | std::views::drop(1), generator.begin());
            return generator;
        }

        constexpr auto GENERATOR{generatorPolynomial()};

        static_assert(GENERATOR.front() == 59 && GENERATOR.back() == 59, "GENERATOR must be that of RS(255, 239)");

        /**
         * @brief Products of every field element with the coefficients of GENERATOR: the check bytes of that element.
         */
        [[nodiscard]] constexpr std::array<std::array<uint8_t, CHECK_BYTES>, 256> generatorMultiples() noexcept {
            std::array<std::array<uint8_t, CHECK_BYTES>, 256> multiples{};
            for (std::size_t element{0}; element < multiples.size(); ++element) {
                std::ranges::transform(GENERATOR, multiples[element].begin(), [element](uint8_t coefficient) {
                    return multiply(coefficient, static_cast<uint8_t>(element));
                });
            }
            return multiples;
        }

        constexpr auto GENERATOR_MULTIPLES{generatorMultiples()};

        /**
         * @brief Generator of the coded bits X of the convolutional code with the constraint length 7.
         */
        constexpr uint32_t GENERATOR_X{0171};

        /**
         * @brief Generator of the coded bits Y of the convolutional code.
         */
        constexpr uint32_t GENERATOR_Y{0133};

        /**
         * @brief Exclusive or of the bits of the code state that generator selects.
         */
        [[nodiscard]] constexpr uint32_t codedBit(uint32_t state, uint32_t generator) noexcept {
            return static_cast<uint32_t>(std::popcount(state & generator)) & 1U;
        }
    }  // namespace

    double DvbsEncoder::bitsPerSymbol() const noexcept {
        const auto codedBits{std::ranges::count(codeRate_.patternX, '1') + std::ranges::count(codeRate_.patternY, '1')};
        return 2.0 * static_cast<double>(codeRate_.patternX.size()) / static_cast<double>(codedBits) * TS_PACKET_SIZE /
               CODED_PACKET_SIZE;
    }

    void DvbsEncoder::appendCodedBit(uint32_t bit, std::vector<uint8_t>& symbols) {
        if (pendingBit_ == std::nullopt) {
            pendingBit_ = bit;
        } else {
            symbols.push_back(qpskQuadrant(pendingBit_.value(), bit));
            pendingBit_.reset();
        }
    }

    void DvbsEncoder::encode(const TsPacket& packet, std::vector<uint8_t>& symbols) {
        // Energy dispersal, then the check bytes of the Reed-Solomon code.
        const auto dispersal{
            std::span{ENERGY_DISPERSAL}.subspan(packetNumber_ % DISPERSAL_PACKETS * TS_PACKET_SIZE, TS_PACKET_SIZE)};
        auto& codedPacket{codedPackets_[packetNumber_ % INTERLEAVER_BRANCHES]};
        std::ranges::transform(packet, dispersal, codedPacket.begin(), std::bit_xor<uint8_t>{});
        const auto check{checkBytes(std::span{codedPacket}.first(TS_PACKET_SIZE), GENERATOR_MULTIPLES)};
        std::ranges::copy(check, codedPacket.begin() + TS_PACKET_SIZE);

        for (std::size_t index{0}; index < CODED_PACKET_SIZE; ++index) {
            // Branch b of the interleaver delays its bytes by 17 b cells of 12 bytes each, which is b whole packets.
            const std::size_t branch{index % INTERLEAVER_BRANCHES};
            const uint8_t byte{
                codedPackets_[(packetNumber_ + INTERLEAVER_BRANCHES - branch) % INTERLEAVER_BRANCHES][index]};
            for (int bit{7}; bit >= 0; --bit) {
                convolutionalState_ = (convolutionalState_ >> 1) | (((byte >> bit) & 1U) << 6);
                if (codeRate_.patternX[patternPosition_] == '1') {
                    appendCodedBit(codedBit(convolutionalState_, GENERATOR_X), symbols);
                }
                if (codeRate_.patternY[patternPosition_] == '1') {
                    appendCodedBit(codedBit(convolutionalState_, GENERATOR_Y), symbols);
                }
                patternPosition_ = (patternPosition_ + 1) % codeRate_.patternX.size();
            }
        }
        ++packetNumber_;
    }
}  // namespace pidvb
