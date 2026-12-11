/**
 * @file test_dvbs2_encoder.cpp
 * @brief Unit tests for the DVB-S2 channel encoder.
 *
 * The frames are taken apart again as EN 302 307-1 V1.4.1 describes their parts.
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
#include "dvbs2_code_rate.h"
#include "dvbs2_encoder.h"

namespace {
    using pidvb::DVBS2_CODE_RATES;
    using pidvb::Dvbs2CodeRate;
    using pidvb::Dvbs2Encoder;
    using pidvb::TsPacket;

    /**
     * @brief Number of packets of the tests, 4512 bytes: at least two frames of the highest code rate.
     */
    constexpr std::size_t PACKET_COUNT{24};

    /**
     * @brief Symbols of a physical layer frame: its header and the 16200 bits of a short frame, two per symbol.
     */
    constexpr std::size_t PLFRAME_SYMBOLS{dvb_receiver::PLHEADER_SYMBOLS + dvb_receiver::FRAME_SYMBOLS};

    /**
     * @brief Bytes of the header of a baseband frame, and of the check bits of its BCH code.
     */
    constexpr std::size_t BBHEADER_BYTES{10};
    constexpr std::size_t BCH_CHECK_BYTES{21};

    struct Dvbs2TestCase {
        std::string_view name;
        std::string_view rate;
        unsigned modcod{};
        std::size_t basebandFrameBits{};  ///< Kbch.
        std::size_t ldpcConstant{};       ///< q.
        std::size_t longRows{};
        std::size_t longRowSize{};
    };

    /**
     * @brief Render a Dvbs2TestCase as its name and the parameters of the code rate for gtest listings and
     *        failure messages.
     */
    void PrintTo(const Dvbs2TestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modcod=" << testCase.modcod << ", Kbch=" << testCase.basebandFrameBits
            << ", q=" << testCase.ldpcConstant << "}";
    }

    /**
     * @brief The ten code rates of QPSK in short frames with their MODCOD (table 12), the bits of their baseband
     *        frame Kbch (table 5b), the constant q of their LDPC code (table 7b) and the rows of their table of
     *        annex C that hold more than three addresses.
     */
    std::vector<Dvbs2TestCase> makeDvbs2TestCases() {
        return {
            Dvbs2TestCase{.name              = "Rate1of4",
                          .rate              = "1/4",
                          .modcod            = 1,
                          .basebandFrameBits = 3'072,
                          .ldpcConstant      = 36,
                          .longRows          = 4,
                          .longRowSize       = 12},
            Dvbs2TestCase{.name              = "Rate1of3",
                          .rate              = "1/3",
                          .modcod            = 2,
                          .basebandFrameBits = 5'232,
                          .ldpcConstant      = 30,
                          .longRows          = 5,
                          .longRowSize       = 12},
            Dvbs2TestCase{.name              = "Rate2of5",
                          .rate              = "2/5",
                          .modcod            = 3,
                          .basebandFrameBits = 6'312,
                          .ldpcConstant      = 27,
                          .longRows          = 6,
                          .longRowSize       = 12},
            Dvbs2TestCase{.name              = "Rate1of2",
                          .rate              = "1/2",
                          .modcod            = 4,
                          .basebandFrameBits = 7'032,
                          .ldpcConstant      = 25,
                          .longRows          = 5,
                          .longRowSize       = 8},
            Dvbs2TestCase{.name              = "Rate3of5",
                          .rate              = "3/5",
                          .modcod            = 5,
                          .basebandFrameBits = 9'552,
                          .ldpcConstant      = 18,
                          .longRows          = 9,
                          .longRowSize       = 12},
            Dvbs2TestCase{.name              = "Rate2of3",
                          .rate              = "2/3",
                          .modcod            = 6,
                          .basebandFrameBits = 10'632,
                          .ldpcConstant      = 15,
                          .longRows          = 3,
                          .longRowSize       = 13},
            Dvbs2TestCase{.name              = "Rate3of4",
                          .rate              = "3/4",
                          .modcod            = 7,
                          .basebandFrameBits = 11'712,
                          .ldpcConstant      = 12,
                          .longRows          = 1,
                          .longRowSize       = 12},
            Dvbs2TestCase{.name              = "Rate4of5",
                          .rate              = "4/5",
                          .modcod            = 8,
                          .basebandFrameBits = 12'432,
                          .ldpcConstant      = 10,
                          .longRows          = 0,
                          .longRowSize       = 0},
            Dvbs2TestCase{.name              = "Rate5of6",
                          .rate              = "5/6",
                          .modcod            = 9,
                          .basebandFrameBits = 13'152,
                          .ldpcConstant      = 8,
                          .longRows          = 1,
                          .longRowSize       = 13},
            Dvbs2TestCase{.name              = "Rate8of9",
                          .rate              = "8/9",
                          .modcod            = 10,
                          .basebandFrameBits = 14'232,
                          .ldpcConstant      = 5,
                          .longRows          = 5,
                          .longRowSize       = 4},
        };
    }

    /**
     * @brief Code rate of the code rate table with the given --fec value; throws when the table does not hold it.
     */
    const Dvbs2CodeRate& rateNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(DVBS2_CODE_RATES, name, &Dvbs2CodeRate::name)};
        if (entry == DVBS2_CODE_RATES.end()) {
            throw std::invalid_argument{"DVBS2_CODE_RATES has no entry " + std::string{name}};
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
        Dvbs2Encoder encoder{rateNamed(rate)};
        std::vector<uint8_t> symbols;
        for (const TsPacket& packet: packets) {
            encoder.encode(packet, symbols);
        }
        return symbols;
    }

    /**
     * @brief The 16200 bits of every frame of symbols, the header of each frame left out.
     */
    std::vector<std::vector<uint8_t>> framesOf(const std::vector<uint8_t>& symbols) {
        std::vector<std::vector<uint8_t>> frames;
        for (std::size_t first{0}; first + PLFRAME_SYMBOLS <= symbols.size(); first += PLFRAME_SYMBOLS) {
            frames.push_back(dvb_receiver::frameBitsOf(
                std::span{symbols}.subspan(first + dvb_receiver::PLHEADER_SYMBOLS, dvb_receiver::FRAME_SYMBOLS)));
        }
        return frames;
    }

    /**
     * @brief Baseband frames of the test packets through an encoder of the code rate of a test case.
     */
    std::vector<std::vector<uint8_t>> basebandFramesOf(const Dvbs2TestCase& testCase) {
        std::vector<std::vector<uint8_t>> basebandFrames;
        for (const std::vector<uint8_t>& frame: framesOf(symbolsOf(testCase.rate, testPackets(PACKET_COUNT)))) {
            basebandFrames.push_back(dvb_receiver::basebandFrameOf(frame, testCase.basebandFrameBits / 8));
        }
        return basebandFrames;
    }
}  // namespace

class Dvbs2EncoderTest : public ::testing::TestWithParam<Dvbs2TestCase> {};

/**
 * @brief The packets leave the encoder in whole physical layer frames of 8190 symbols, a frame for every data
 *        field they fill: a baseband frame without the ten bytes of its header.
 */
TEST_P(Dvbs2EncoderTest, SendsAFrameForEveryDataFieldThePacketsFill) {
    const auto& testCase{GetParam()};
    const std::size_t dataFieldBytes{(testCase.basebandFrameBits / 8) - BBHEADER_BYTES};

    const std::vector<uint8_t> symbols{symbolsOf(testCase.rate, testPackets(PACKET_COUNT))};

    EXPECT_EQ(symbols.size(), ((PACKET_COUNT * 188) / dataFieldBytes) * PLFRAME_SYMBOLS);
}

/**
 * @brief Every frame starts with the header that announces QPSK with the code rate in a short frame without
 *        pilots.
 */
TEST_P(Dvbs2EncoderTest, AnnouncesTheCodeRateInTheHeaderOfEveryFrame) {
    const auto& testCase{GetParam()};
    const auto expectedHeader{dvb_receiver::plHeaderOf(testCase.modcod)};

    const std::vector<uint8_t> symbols{symbolsOf(testCase.rate, testPackets(PACKET_COUNT))};

    ASSERT_FALSE(symbols.empty());
    std::size_t headers{0};
    for (std::size_t first{0}; first + PLFRAME_SYMBOLS <= symbols.size(); first += PLFRAME_SYMBOLS) {
        headers +=
            std::ranges::equal(expectedHeader, std::span{symbols}.subspan(first, expectedHeader.size())) ? 1U : 0U;
    }
    EXPECT_EQ(headers, symbols.size() / PLFRAME_SYMBOLS);
}

/**
 * @brief The bits behind the baseband frame and its BCH check bits are the parity bits of the LDPC code.
 */
TEST_P(Dvbs2EncoderTest, FillsTheFrameWithTheParityBitsOfTheLdpcCode) {
    const auto& testCase{GetParam()};
    const std::size_t informationBits{testCase.basebandFrameBits + (BCH_CHECK_BYTES * 8)};

    const std::vector<std::vector<uint8_t>> frames{framesOf(symbolsOf(testCase.rate, testPackets(PACKET_COUNT)))};

    ASSERT_FALSE(frames.empty());
    for (const std::vector<uint8_t>& frame: frames) {
        const std::span<const uint8_t> information{std::span{frame}.first(informationBits)};
        const std::span<const uint8_t> parity{std::span{frame}.subspan(informationBits)};
        // The parity bit addresses of the rate are checked against annex C in test_dvbs2_code_rate.cpp
        EXPECT_TRUE(std::ranges::equal(parity,
                                       dvb_receiver::ldpcParityOf(information,
                                                                  rateNamed(testCase.rate).addresses,
                                                                  testCase.longRows,
                                                                  testCase.longRowSize,
                                                                  testCase.ldpcConstant)));
    }
}

/**
 * @brief The baseband frame and the 168 check bits behind it are a codeword of the BCH code.
 */
TEST_P(Dvbs2EncoderTest, ProtectsTheBasebandFrameWithTheBchCode) {
    const auto& testCase{GetParam()};
    const std::size_t codewordBits{testCase.basebandFrameBits + (BCH_CHECK_BYTES * 8)};

    const std::vector<std::vector<uint8_t>> frames{framesOf(symbolsOf(testCase.rate, testPackets(PACKET_COUNT)))};

    ASSERT_FALSE(frames.empty());
    for (const std::vector<uint8_t>& frame: frames) {
        EXPECT_TRUE(dvb_receiver::isBchCodeword(std::span{frame}.first(codewordBits)));
    }
}

/**
 * @brief The header of a baseband frame describes a single transport stream with constant coding and a roll-off
 *        of 0.35, packets of 188 bytes with the sync byte 47 hex and a data field that fills the frame, and ends
 *        with the CRC-8 of its first nine bytes (table 4 and clause 5.1.6).
 */
TEST_P(Dvbs2EncoderTest, DescribesTheDataFieldInTheHeaderOfTheBasebandFrame) {
    const auto& testCase{GetParam()};
    const std::size_t dataFieldBits{testCase.basebandFrameBits - (BBHEADER_BYTES * 8)};

    const std::vector<std::vector<uint8_t>> basebandFrames{basebandFramesOf(testCase)};

    ASSERT_FALSE(basebandFrames.empty());
    for (const std::vector<uint8_t>& frame: basebandFrames) {
        EXPECT_EQ(frame[0], 0b11110000);
        EXPECT_EQ((frame[2] << 8U) | frame[3], 188 * 8);
        EXPECT_EQ(static_cast<std::size_t>((frame[4] << 8U) | frame[5]), dataFieldBits);
        EXPECT_EQ(frame[6], 0x47);
        EXPECT_EQ(frame[9], dvb_receiver::crc8Of(std::span{frame}.first(BBHEADER_BYTES - 1)));
    }
}

/**
 * @brief The data fields of the frames carry the packets one behind the other, each with the CRC-8 of the
 *        packet before it in the place of its sync byte, and the header of every frame points to the first
 *        packet that starts in its data field (clauses 5.1.4 and 5.1.6).
 *
 * The first packet has none before it; its first byte is left out of the comparison.
 */
TEST_P(Dvbs2EncoderTest, CarriesThePacketsInTheDataFieldsOfTheFrames) {
    const auto& testCase{GetParam()};
    const std::vector<TsPacket> packets{testPackets(PACKET_COUNT)};
    std::vector<uint8_t> expectedData;
    std::vector<std::size_t> expectedFirstPacketBits;
    const std::size_t dataFieldBytes{(testCase.basebandFrameBits / 8) - BBHEADER_BYTES};
    for (std::size_t packet{0}; packet < packets.size(); ++packet) {
        expectedData.insert(expectedData.end(), packets[packet].begin(), packets[packet].end());
        if (packet > 0) {
            expectedData[packet * 188] = dvb_receiver::crc8Of(std::span{packets[packet - 1]}.subspan(1));
        }
    }
    const std::size_t frameCount{expectedData.size() / dataFieldBytes};
    expectedData.resize(frameCount * dataFieldBytes);
    for (std::size_t frame{0}; frame < frameCount; ++frame) {
        expectedFirstPacketBits.push_back(((188 - ((frame * dataFieldBytes) % 188)) % 188) * 8);
    }

    const std::vector<std::vector<uint8_t>> basebandFrames{basebandFramesOf(testCase)};

    std::vector<uint8_t> data;
    std::vector<std::size_t> firstPacketBits;
    for (const std::vector<uint8_t>& frame: basebandFrames) {
        const std::span<const uint8_t> dataField{std::span{frame}.subspan(BBHEADER_BYTES)};
        data.insert(data.end(), dataField.begin(), dataField.end());
        firstPacketBits.push_back(static_cast<std::size_t>((frame[7] << 8U) | frame[8]));
    }
    ASSERT_FALSE(data.empty());
    data.front() = expectedData.front();
    EXPECT_EQ(data, expectedData);
    EXPECT_EQ(firstPacketBits, expectedFirstPacketBits);
}

/**
 * @brief A symbol carries the bits of the data field shared out over the 8190 symbols of a frame.
 */
TEST_P(Dvbs2EncoderTest, StatesTheBitsOfTheTransportStreamASymbolCarries) {
    const auto& testCase{GetParam()};
    const Dvbs2Encoder encoder{rateNamed(testCase.rate)};

    EXPECT_NEAR(encoder.bitsPerSymbol(),
                static_cast<double>(testCase.basebandFrameBits - (BBHEADER_BYTES * 8)) / PLFRAME_SYMBOLS,
                1e-12);
}

INSTANTIATE_TEST_SUITE_P(CodeRates, Dvbs2EncoderTest, ::testing::ValuesIn(makeDvbs2TestCases()),
                         [](const ::testing::TestParamInfo<Dvbs2TestCase>& info) {
                             return std::string{info.param.name};
                         });
