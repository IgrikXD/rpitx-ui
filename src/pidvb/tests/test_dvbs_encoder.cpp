/**
 * @file test_dvbs_encoder.cpp
 * @brief Unit tests for the DVB-S channel encoder.
 *
 * The symbols are taken apart again as EN 300 421 V1.1.2 describes the receiving side.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "dvb_encoder.h"
#include "dvb_receiver.h"
#include "dvbs_encoder.h"

namespace {
    using pidvb::DVBS_CODE_RATES;
    using pidvb::DvbsCodeRate;
    using pidvb::DvbsEncoder;
    using pidvb::TsPacket;

    /**
     * @brief Number of packets of the tests: the receiver gets back all but the 11 whose last bytes are still in
     *        the interleaver.
     */
    constexpr std::size_t PACKET_COUNT{40};
    constexpr std::size_t RECEIVED_PACKET_COUNT{PACKET_COUNT - 11};

    /**
     * @brief Code rate of the code rate table with the given --fec value; throws when the table does not hold it.
     */
    const DvbsCodeRate& rateNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(DVBS_CODE_RATES, name, &DvbsCodeRate::name)};
        if (entry == DVBS_CODE_RATES.end()) {
            throw std::invalid_argument{"DVBS_CODE_RATES has no entry " + std::string{name}};
        }
        return *entry;
    }

    /**
     * @brief Transport stream packets with pseudo-random content behind the sync byte, no two alike.
     */
    std::vector<TsPacket> testPackets(std::size_t count) {
        std::vector<TsPacket> packets(count);
        uint32_t state{1};
        for (TsPacket& packet: packets) {
            for (uint8_t& byte: packet) {
                state = (state * 1'103'515'245U) + 12'345U;
                byte  = static_cast<uint8_t>(state >> 16U);
            }
            packet.front() = 0x47;
        }
        return packets;
    }

    /**
     * @brief Symbols an encoder of the code rate sends for packets.
     */
    std::vector<uint8_t> symbolsOf(std::string_view rate, const std::vector<TsPacket>& packets) {
        DvbsEncoder encoder{rateNamed(rate)};
        std::vector<uint8_t> symbols;
        for (const TsPacket& packet: packets) {
            encoder.encode(packet, symbols);
        }
        return symbols;
    }

    /**
     * @brief Coded packets a receiver of the code rate 1/2 gets from symbols: the convolutional code taken off
     *        and the bytes put back in their order.
     */
    std::vector<uint8_t> codedPacketsOf(const std::vector<uint8_t>& symbols) {
        using dvb_receiver::bitsOf;
        using dvb_receiver::bytesOf;
        using dvb_receiver::convolutionalInputOf;
        return dvb_receiver::deinterleaved(bytesOf(convolutionalInputOf(bitsOf(symbols))));
    }
}  // namespace

/**
 * @brief Every packet is sent as a codeword of the Reed-Solomon code RS(204, 188).
 */
TEST(DvbsEncoderTest, SendsEveryPacketAsACodewordOfTheReedSolomonCode) {
    const std::vector<uint8_t> symbols{symbolsOf("1/2", testPackets(PACKET_COUNT))};

    const std::vector<uint8_t> codedPackets{codedPacketsOf(symbols)};

    ASSERT_EQ(codedPackets.size(), RECEIVED_PACKET_COUNT * dvb_receiver::CODED_PACKET_BYTES);
    std::size_t codewords{0};
    for (std::size_t packet{0}; packet < RECEIVED_PACKET_COUNT; ++packet) {
        codewords += dvb_receiver::isReedSolomonCodeword(std::span{codedPackets}.subspan(
                         packet * dvb_receiver::CODED_PACKET_BYTES, dvb_receiver::CODED_PACKET_BYTES))
                         ? 1U
                         : 0U;
    }
    EXPECT_EQ(codewords, RECEIVED_PACKET_COUNT);
}

/**
 * @brief A receiver gets the packets back: the energy dispersal with its inverted sync byte in every eighth
 *        packet, the interleaver and the convolutional code are those of the standard.
 */
TEST(DvbsEncoderTest, SendsThePacketsAReceiverGetsBack) {
    const std::vector<TsPacket> packets{testPackets(PACKET_COUNT)};
    std::vector<uint8_t> expectedBytes;
    for (const TsPacket& packet: std::span{packets}.first(RECEIVED_PACKET_COUNT)) {
        expectedBytes.insert(expectedBytes.end(), packet.begin(), packet.end());
    }

    const std::vector<uint8_t> symbols{symbolsOf("1/2", packets)};

    EXPECT_EQ(dvb_receiver::derandomized(codedPacketsOf(symbols)), expectedBytes);
}

namespace {
    struct PuncturingTestCase {
        std::string_view name;
        std::string_view rate;
        std::string_view patternX;
        std::string_view patternY;
    };

    /**
     * @brief Render a PuncturingTestCase as its name and both patterns for gtest listings and failure messages.
     */
    void PrintTo(const PuncturingTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {X=" << testCase.patternX << ", Y=" << testCase.patternY << "}";
    }

    /**
     * @brief The punctured code rates with their patterns of table 2 of EN 300 421: a 1 transmits the coded bit
     *        X or Y of an input bit, a 0 omits it.
     */
    std::vector<PuncturingTestCase> makePuncturingTestCases() {
        return {
            PuncturingTestCase{.name = "Rate2of3", .rate = "2/3", .patternX = "10", .patternY = "11"},
            PuncturingTestCase{.name = "Rate3of4", .rate = "3/4", .patternX = "101", .patternY = "110"},
            PuncturingTestCase{.name = "Rate5of6", .rate = "5/6", .patternX = "10101", .patternY = "11010"},
            PuncturingTestCase{.name = "Rate7of8", .rate = "7/8", .patternX = "1000101", .patternY = "1111010"},
        };
    }
}  // namespace

class DvbsEncoderPuncturingTest : public ::testing::TestWithParam<PuncturingTestCase> {};

/**
 * @brief A punctured code rate sends the coded bits of the rate 1/2 that its pattern transmits, X ahead of Y
 *        for every input bit, two of them per symbol as I and Q.
 *
 * The symbols of the rate 1/2 are the coded bits X and Y of one input bit each.
 */
TEST_P(DvbsEncoderPuncturingTest, SendsTheCodedBitsItsPatternTransmits) {
    const auto& testCase{GetParam()};
    const std::vector<TsPacket> packets{testPackets(PACKET_COUNT)};
    const std::vector<uint8_t> codedBits{dvb_receiver::bitsOf(symbolsOf("1/2", packets))};
    std::vector<uint8_t> expectedBits;
    for (std::size_t input{0}; input < codedBits.size() / 2; ++input) {
        const std::size_t position{input % testCase.patternX.size()};
        if (testCase.patternX[position] == '1') {
            expectedBits.push_back(codedBits[2 * input]);
        }
        if (testCase.patternY[position] == '1') {
            expectedBits.push_back(codedBits[(2 * input) + 1]);
        }
    }
    expectedBits.resize(expectedBits.size() - (expectedBits.size() % 2));

    const std::vector<uint8_t> symbols{symbolsOf(testCase.rate, packets)};

    ASSERT_FALSE(symbols.empty());
    EXPECT_EQ(dvb_receiver::bitsOf(symbols), expectedBits);
}

INSTANTIATE_TEST_SUITE_P(CodeRates, DvbsEncoderPuncturingTest, ::testing::ValuesIn(makePuncturingTestCases()),
                         [](const ::testing::TestParamInfo<PuncturingTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CodeRateTestCase {
        std::string_view name;
        std::string_view rate;
        std::size_t packets{};
        std::size_t expectedSymbols{};
        double expectedBitsPerSymbol{};
    };

    /**
     * @brief Render a CodeRateTestCase as its name and the expected numbers for gtest listings and failure
     *        messages.
     */
    void PrintTo(const CodeRateTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {packets=" << testCase.packets << ", expectedSymbols=" << testCase.expectedSymbols
            << ", expectedBitsPerSymbol=" << testCase.expectedBitsPerSymbol << "}";
    }

    /**
     * @brief The five code rates with the symbols of the fewest packets that fill whole symbols.
     *
     * A packet is 204 bytes behind the Reed-Solomon code, 1632 bits; a code rate of k / n turns them into
     * 1632 n / k coded bits, two per symbol: 1632, 1224 and 1088 symbols at 1/2, 2/3 and 3/4, 4896 symbols for
     * five packets at 5/6 and 6528 for seven at 7/8. Of the bits of a symbol the code rate and 188 of 204 bytes
     * are the transport stream.
     */
    std::vector<CodeRateTestCase> makeCodeRateTestCases() {
        return {
            CodeRateTestCase{.name                  = "Rate1of2",
                             .rate                  = "1/2",
                             .packets               = 1,
                             .expectedSymbols       = 1'632,
                             .expectedBitsPerSymbol = 2.0 * (1.0 / 2.0) * (188.0 / 204.0)},
            CodeRateTestCase{.name                  = "Rate2of3",
                             .rate                  = "2/3",
                             .packets               = 1,
                             .expectedSymbols       = 1'224,
                             .expectedBitsPerSymbol = 2.0 * (2.0 / 3.0) * (188.0 / 204.0)},
            CodeRateTestCase{.name                  = "Rate3of4",
                             .rate                  = "3/4",
                             .packets               = 1,
                             .expectedSymbols       = 1'088,
                             .expectedBitsPerSymbol = 2.0 * (3.0 / 4.0) * (188.0 / 204.0)},
            CodeRateTestCase{.name                  = "Rate5of6",
                             .rate                  = "5/6",
                             .packets               = 5,
                             .expectedSymbols       = 4'896,
                             .expectedBitsPerSymbol = 2.0 * (5.0 / 6.0) * (188.0 / 204.0)},
            CodeRateTestCase{.name                  = "Rate7of8",
                             .rate                  = "7/8",
                             .packets               = 7,
                             .expectedSymbols       = 6'528,
                             .expectedBitsPerSymbol = 2.0 * (7.0 / 8.0) * (188.0 / 204.0)},
        };
    }
}  // namespace

class DvbsEncoderCodeRateTest : public ::testing::TestWithParam<CodeRateTestCase> {};

/**
 * @brief A code rate turns packets into the number of symbols its redundancy asks for.
 */
TEST_P(DvbsEncoderCodeRateTest, SendsTheSymbolsOfTheRedundancyOfTheCodeRate) {
    const auto& testCase{GetParam()};

    const std::vector<uint8_t> symbols{symbolsOf(testCase.rate, testPackets(testCase.packets))};

    EXPECT_EQ(symbols.size(), testCase.expectedSymbols);
}

/**
 * @brief A symbol carries the bits of the transport stream that the two codes leave of its two bits.
 */
TEST_P(DvbsEncoderCodeRateTest, StatesTheBitsOfTheTransportStreamASymbolCarries) {
    const auto& testCase{GetParam()};
    const DvbsEncoder encoder{rateNamed(testCase.rate)};

    EXPECT_NEAR(encoder.bitsPerSymbol(), testCase.expectedBitsPerSymbol, 1e-12);
}

INSTANTIATE_TEST_SUITE_P(CodeRates, DvbsEncoderCodeRateTest, ::testing::ValuesIn(makeCodeRateTestCases()),
                         [](const ::testing::TestParamInfo<CodeRateTestCase>& info) {
                             return std::string{info.param.name};
                         });
