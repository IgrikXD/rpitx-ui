/**
 * @file ft8_encoder.cpp
 * @brief FT8 channel symbol encoder implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "ft8_encoder.h"

#include <cmath>
#include <numbers>
#include <string_view>

namespace pift8 {
    namespace {
        /**
         * @brief Number of bits of the CRC.
         */
        constexpr std::size_t CRC_BITS{14};

        /**
         * @brief Generator polynomial of the CRC, 0x6757 without its highest term.
         */
        constexpr uint32_t CRC_POLYNOMIAL{0x2757};

        /**
         * @brief Number of zero bits the payload is extended by for its CRC, to 82 bits.
         */
        constexpr std::size_t CRC_PADDING_BITS{5};

        /**
         * @brief Number of bits of the payload with its CRC, the message the LDPC code protects.
         */
        constexpr std::size_t MESSAGE_BITS{PAYLOAD_BITS + CRC_BITS};

        /**
         * @brief Number of parity bits of the LDPC code.
         */
        constexpr std::size_t PARITY_BITS{83};

        /**
         * @brief Number of bits of a codeword of the LDPC code.
         */
        constexpr std::size_t CODEWORD_BITS{MESSAGE_BITS + PARITY_BITS};

        /**
         * @brief Number of bits a channel symbol carries.
         */
        constexpr std::size_t BITS_PER_SYMBOL{3};

        /**
         * @brief Costas array of 7 tones that opens the transmission, sits in its middle and ends it.
         */
        constexpr std::array<uint8_t, 7> COSTAS_ARRAY{3, 1, 4, 0, 6, 5, 2};

        /**
         * @brief First symbols of the three Costas arrays.
         */
        constexpr std::array<std::size_t, 3> COSTAS_POSITIONS{0, 36, 72};

        /**
         * @brief Tone of every value of three bits: a Gray code, so neighbouring tones differ in one bit.
         */
        constexpr std::array<uint8_t, TONE_COUNT> GRAY_CODE{0, 1, 3, 2, 5, 6, 4, 7};

        /**
         * @brief Bandwidth-time product of the Gaussian filter that smooths the frequency steps.
         */
        constexpr double GAUSSIAN_BT{2.0};

        /**
         * @brief Length of the frequency pulse of a symbol in samples: three symbols, centred on its own.
         */
        constexpr std::size_t PULSE_SAMPLES{3 * SYMBOL_SAMPLES};

        /**
         * @brief Generator matrix of the LDPC code: the 91 message bits that sum to every parity bit, as 23
         *        hexadecimal digits per row of which the last bit is unused.
         */
        constexpr std::array<std::string_view, PARITY_BITS> GENERATOR_MATRIX{{
            "8329ce11bf31eaf509f27fc", "761c264e25c259335493132", "dc265902fb277c6410a1bdc", "1b3f417858cd2dd33ec7f62",
            "09fda4fee04195fd034783a", "077cccc11b8873ed5c3d48a", "29b62afe3ca036f4fe1a9da", "6054faf5f35d96d3b0c8c3e",
            "e20798e4310eed27884ae90", "775c9c08e80e26ddae56318", "b0b811028c2bf997213487c", "18a0c9231fc60adf5c5ea32",
            "76471e8302a0721e01b12b8", "ffbccb80ca8341fafb47b2e", "66a72a158f9325a2bf67170", "c4243689fe85b1c51363a18",
            "0dff739414d1a1b34b1c270", "15b48830636c8b99894972e", "29a89c0d3de81d665489b0e", "4f126f37fa51cbe61bd6b94",
            "99c47239d0d97d3c84e0940", "1919b75119765621bb4f1e8", "09db12d731faee0b86df6b8", "488fc33df43fbdeea4eafb4",
            "827423ee40b675f756eb5fe", "abe197c484cb74757144a9a", "2b500e4bc0ec5a6d2bdbdd0", "c474aa53d70218761669360",
            "8eba1a13db3390bd6718cec", "753844673a27782cc42012e", "06ff83a145c37035a5c1268", "3b37417858cc2dd33ec3f62",
            "9a4a5a28ee17ca9c324842c", "bc29f465309c977e89610a4", "2663ae6ddf8b5ce2bb29488", "46f231efe457034c1814418",
            "3fb2ce85abe9b0c72e06fbe", "de87481f282c153971a0a2e", "fcd7ccf23c69fa99bba1412", "f0261447e9490ca8e474cec",
            "4410115818196f95cdd7012", "088fc31df4bfbde2a4eafb4", "b8fef1b6307729fb0a078c0", "5afea7acccb77bbc9d99a90",
            "49a7016ac653f65ecdc9076", "1944d085be4e7da8d6cc7d0", "251f62adc4032f0ee714002", "56471f8702a0721e00b12b8",
            "2b8e4923f2dd51e2d537fa0", "6b550a40a66f4755de95c26", "a18ad28d4e27fe92a4f6c84", "10c2e586388cb82a3d80758",
            "ef34a41817ee02133db2eb0", "7e9c0c54325a9c15836e000", "3693e572d1fde4cdf079e86", "bfb2cec5abe1b0c72e07fbe",
            "7ee18230c583cccc57d4b08", "a066cb2fedafc9f52664126", "bb23725abc47cc5f4cc4cd2", "ded9dba3bee40c59b5609b4",
            "d9a7016ac653e6decdc9036", "9ad46aed5f707f280ab5fc4", "e5921c77822587316d7d3c2", "4f14da8242a8b86dca73352",
            "8b8b507ad467d4441df770e", "22831c9cf1169467ad04b68", "213b838fe2ae54c38ee7180", "5d926b6dd71f085181a4e12",
            "66ab79d4b29ee6e69509e56", "958148682d748a38dd68baa", "b8ce020cf069c32a723ab14", "f4331d6d461607e95752746",
            "6da23ba424b9596133cf9c8", "a636bcbc7b30c5fbeae67fe", "5cb0d86a07df654a9089a20", "f11f106848780fc9ecdd80a",
            "1fbb5364fb8d2c9d730d5ba", "fcb86bc70a50c9d02a5d034", "a534433029eac15f322e34c", "c989d9c7c3d3b8c55d75130",
            "7bb38b2f0186d46643ae962", "2644ebadeb44b9467d1f42c", "608cc857594bfbb55d69600",
        }};

        /**
         * @brief Whether bit column of row of the generator matrix is set.
         */
        [[nodiscard]] constexpr bool generatorBit(std::size_t row, std::size_t column) noexcept {
            const char digit{GENERATOR_MATRIX[row][column / 4]};
            const auto value{static_cast<uint32_t>(digit <= '9' ? digit - '0' : digit - 'a' + 10)};
            return ((value >> (3 - column % 4)) & 1U) != 0;
        }

        /**
         * @brief Channel symbols of a payload.
         */
        [[nodiscard]] constexpr Tones encode(const Payload& payload) noexcept {
            std::array<bool, CODEWORD_BITS> codeword{};
            for (std::size_t i{0}; i < PAYLOAD_BITS; ++i) {
                codeword[i] = payload[i];
            }

            // CRC of the payload extended by zero bits, the highest bit first.
            uint32_t crc{0};
            for (std::size_t i{0}; i < PAYLOAD_BITS + CRC_PADDING_BITS; ++i) {
                const bool feedback{(((crc >> (CRC_BITS - 1)) & 1U) != 0) != (i < PAYLOAD_BITS && payload[i])};
                crc = (crc << 1) & ((1U << CRC_BITS) - 1);
                if (feedback) {
                    crc ^= CRC_POLYNOMIAL;
                }
            }
            for (std::size_t i{0}; i < CRC_BITS; ++i) {
                codeword[PAYLOAD_BITS + i] = ((crc >> (CRC_BITS - 1 - i)) & 1U) != 0;
            }

            // Parity bits: the modulo-2 sum of the message bits each row of the generator matrix selects.
            for (std::size_t row{0}; row < PARITY_BITS; ++row) {
                bool parity{false};
                for (std::size_t column{0}; column < MESSAGE_BITS; ++column) {
                    parity = parity != (generatorBit(row, column) && codeword[column]);
                }
                codeword[MESSAGE_BITS + row] = parity;
            }

            Tones tones{};
            for (const std::size_t position: COSTAS_POSITIONS) {
                for (std::size_t i{0}; i < COSTAS_ARRAY.size(); ++i) {
                    tones[position + i] = COSTAS_ARRAY[i];
                }
            }
            std::size_t symbol{COSTAS_ARRAY.size()};
            for (std::size_t bit{0}; bit < CODEWORD_BITS; bit += BITS_PER_SYMBOL) {
                // The data symbols go around the Costas array in the middle.
                if (symbol == COSTAS_POSITIONS[1]) {
                    symbol += COSTAS_ARRAY.size();
                }
                const std::size_t value{(codeword[bit] ? 4U : 0U) + (codeword[bit + 1] ? 2U : 0U) +
                                        (codeword[bit + 2] ? 1U : 0U)};
                tones[symbol++] = GRAY_CODE[value];
            }
            return tones;
        }

        /**
         * @brief Payload of a string of 0 and 1.
         */
        [[nodiscard]] constexpr Payload payloadOf(std::string_view bits) noexcept {
            Payload payload{};
            for (std::size_t i{0}; i < PAYLOAD_BITS; ++i) {
                payload[i] = bits[i] == '1';
            }
            return payload;
        }

        /**
         * @brief Tones of a string of their digits.
         */
        [[nodiscard]] constexpr Tones tonesOf(std::string_view digits) noexcept {
            Tones tones{};
            for (std::size_t i{0}; i < SYMBOL_COUNT; ++i) {
                tones[i] = static_cast<uint8_t>(digits[i] - '0');
            }
            return tones;
        }

        static_assert(
            encode(payloadOf("01100011111011011100111011100010101001001010111000000111111101010000000000000")) ==
                tonesOf("3140652207447147063336401773500017703140652646427306546072440503670130533140652"),
            "the payload of \"TNX BOB 73 GL\" must give the channel symbols of WSJT-X 2.6.1 (ft8code)");
    }  // namespace

    Tones encodeTones(const Payload& payload) noexcept {
        return encode(payload);
    }

    std::vector<float> frequencyWaveform(const Tones& tones) {
        // Rectangle of one symbol smoothed by the Gaussian filter, sampled over three symbols.
        const double gaussianScale{std::numbers::pi * std::sqrt(2.0 / std::numbers::ln2) * GAUSSIAN_BT};
        std::vector<double> pulse(PULSE_SAMPLES);
        for (std::size_t i{0}; i < PULSE_SAMPLES; ++i) {
            const double symbols{(static_cast<double>(i + 1) - 1.5 * SYMBOL_SAMPLES) / SYMBOL_SAMPLES};
            pulse[i] = 0.5 * (std::erf(gaussianScale * (symbols + 0.5)) - std::erf(gaussianScale * (symbols - 0.5)));
        }

        // Tones weighted by the pulses, from one symbol ahead of the first symbol to one behind the last.
        std::vector<double> tone((SYMBOL_COUNT + 2) * SYMBOL_SAMPLES);
        for (std::size_t symbol{0}; symbol < SYMBOL_COUNT; ++symbol) {
            for (std::size_t i{0}; i < PULSE_SAMPLES; ++i) {
                tone[symbol * SYMBOL_SAMPLES + i] += pulse[i] * tones[symbol];
            }
        }
        for (std::size_t i{0}; i < 2 * SYMBOL_SAMPLES; ++i) {
            tone[i] += pulse[SYMBOL_SAMPLES + i] * tones.front();
            tone[SYMBOL_COUNT * SYMBOL_SAMPLES + i] += pulse[i] * tones.back();
        }

        std::vector<float> frequencies(SYMBOL_COUNT * SYMBOL_SAMPLES);
        for (std::size_t i{0}; i < frequencies.size(); ++i) {
            frequencies[i] = static_cast<float>(tone[SYMBOL_SAMPLES + i] * TONE_SPACING_HZ);
        }
        return frequencies;
    }
}  // namespace pift8
