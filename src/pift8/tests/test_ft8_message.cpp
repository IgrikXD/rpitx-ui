/**
 * @file test_ft8_message.cpp
 * @brief Unit tests for the packing of FT8 messages into their payload.
 *
 * The expected payloads follow packjt77.f90 of WSJT-X 2.6.1. Those of the telemetry messages and of the free
 * texts that WSJT-X sends as such are the ones ft8code prints. The others come from a reference written from the
 * Fortran source, which agrees with ft8code on 40 messages of every kind tested here. WSJT-X itself differs from
 * the transmitter in two rules: it does not take the fictitious callsigns of the Q series for standard ones, and
 * it sends a report beyond the range as another report where the transmitter sends the message as free text.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "ft8_message.h"

namespace {
    using pift8::MessageType;
    using pift8::normalizeMessage;
    using pift8::PackedMessage;
    using pift8::packMessage;
    using pift8::payloadOf;

    struct NormalizeTestCase {
        std::string_view name;
        std::string_view message;
        std::string_view expectedMessage;
    };

    /**
     * @brief Render a NormalizeTestCase as its name and both messages for gtest listings and failure messages.
     */
    void PrintTo(const NormalizeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\", expectedMessage=\""
            << testCase.expectedMessage << "\"}";
    }

    /**
     * @brief Messages as they may be typed, with the form FT8 programs work with: upper case, one space between
     *        the words and none around them.
     */
    std::vector<NormalizeTestCase> makeNormalizeTestCases() {
        return {
            NormalizeTestCase{.name = "LowerCase", .message = "cq q0cal jo01", .expectedMessage = "CQ Q0CAL JO01"},
            NormalizeTestCase{.name = "MixedCase", .message = "Tnx 73 gl", .expectedMessage = "TNX 73 GL"},
            NormalizeTestCase{.name = "SpacesAround", .message = "  CQ Q0CAL  ", .expectedMessage = "CQ Q0CAL"},
            NormalizeTestCase{
                .name = "SpacesBetween", .message = "Q1A   Q0CAL    73", .expectedMessage = "Q1A Q0CAL 73"},
            NormalizeTestCase{.name            = "OtherCharactersKept",
                              .message         = "<q1a> pj4/q0cal +05",
                              .expectedMessage = "<Q1A> PJ4/Q0CAL +05"},
            NormalizeTestCase{.name = "SpacesOnly", .message = "   ", .expectedMessage = ""},
            NormalizeTestCase{.name = "Empty", .message = "", .expectedMessage = ""},
        };
    }
}  // namespace

class Ft8NormalizeMessageTest : public ::testing::TestWithParam<NormalizeTestCase> {};

/**
 * @brief A message is brought into the form FT8 programs work with.
 */
TEST_P(Ft8NormalizeMessageTest, WritesTheMessageInUpperCaseWithSingleSpaces) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(normalizeMessage(testCase.message), testCase.expectedMessage);
}

INSTANTIATE_TEST_SUITE_P(Messages, Ft8NormalizeMessageTest, ::testing::ValuesIn(makeNormalizeTestCases()),
                         [](const ::testing::TestParamInfo<NormalizeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct PackTestCase {
        std::string_view name;
        std::string_view message;
        MessageType expectedType{};
        std::string_view expectedPayload;
    };

    /**
     * @brief Render a PackTestCase as its name and the message for gtest listings and failure messages.
     */
    void PrintTo(const PackTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\"}";
    }

    /**
     * @brief Messages of every kind the transmitter sends as written, with their 77 bits.
     *
     * A standard message is two fields of 28 bits for the callsigns (or DE, QRZ, CQ, CQ with three digits or up
     * to four letters, or the hash of a callsign in angle brackets), each followed by a bit for the suffix /R or
     * /P, a bit for the R in front of a grid or a report, 15 bits for the grid, the report, RRR, RR73, 73 or
     * nothing, and the type 1, or 2 with a /P. A nonstandard message is the 12-bit hash of one callsign, the
     * other one in full in 58 bits, a bit that tells which comes first, two bits for RRR, RR73 or 73, a bit for
     * CQ and the type 4. Telemetry is 71 bits of hexadecimal digits and free text 71 bits of 13 characters, both
     * of the type 0 with the subtypes 5 and 0.
     */
    std::vector<PackTestCase> makePackTestCases() {
        return {
            PackTestCase{
                .name            = "CqWithAGrid",
                .message         = "CQ Q0CAL JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000000000000100000010101101100111000010011000100010011000001001"},
            PackTestCase{
                .name            = "CqWithLetters",
                .message         = "CQ DX Q0CAL JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000100011011110000010101101100111000010011000100010011000001001"},
            PackTestCase{
                .name            = "CqWithFourLetters",
                .message         = "CQ TEST Q0CAL JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000011000010101111110010000010101101100111000010011000100010011000001001"},
            PackTestCase{
                .name            = "CqWithDigits",
                .message         = "CQ 123 Q0CAL JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000000011111100000010101101100111000010011000100010011000001001"},
            PackTestCase{
                .name            = "CqWithoutAGrid",
                .message         = "CQ Q1RPI",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000000000000100000010101110000101010101001000111111010010001001"},
            PackTestCase{
                .name            = "DeWithAGrid",
                .message         = "DE Q0CAL JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000000000000000000010101101100111000010011000100010011000001001"},
            PackTestCase{
                .name            = "Qrz",
                .message         = "QRZ Q0CAL",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000000000000000000000000010000010101101100111000010011000111111010010001001"},
            PackTestCase{
                .name            = "TwoCallsigns",
                .message         = "Q0CAL Q1A",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001100000010101101111000110011000000111111010010001001"},
            PackTestCase{
                .name            = "Report",
                .message         = "Q1A Q0CAL -15",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111010100100001"},
            PackTestCase{
                .name            = "ReportOfZero",
                .message         = "Q0CAL Q1RPI +00",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001100000010101110000101010101001000111111010110011001"},
            PackTestCase{
                .name            = "RogerAndReport",
                .message         = "Q0CAL Q1A R+07",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001100000010101101111000110011000001111111010111010001"},
            PackTestCase{
                .name            = "LowestDirectReport",
                .message         = "Q1A Q0CAL -30",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111010010101001"},
            PackTestCase{
                .name            = "HighestWrappedReport",
                .message         = "Q1A Q0CAL -31",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111011111001001"},
            PackTestCase{
                .name            = "LowestReportWithRoger",
                .message         = "Q1A Q0CAL R-50",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011001111111011100110001"},
            PackTestCase{
                .name            = "HighestReport",
                .message         = "Q1A Q0CAL +50",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111011100101001"},
            PackTestCase{
                .name            = "Rrr",
                .message         = "Q1A Q0CAL RRR",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111010010010001"},
            PackTestCase{
                .name            = "Rr73",
                .message         = "Q0CAL Q1A RR73",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001100000010101101111000110011000000111111001110101001"},
            PackTestCase{
                .name            = "SeventyThree",
                .message         = "Q1A Q0CAL 73",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000010101101100111000010011000111111010010100001"},
            PackTestCase{
                .name            = "RoverSuffixesAndRogerWithAGrid",
                .message         = "Q0CAL/R Q1A/R R JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001101000010101101111000110011000011100010011000001001"},
            PackTestCase{
                .name            = "RoverSuffixOfTheFirstCallsign",
                .message         = "Q0CAL/R Q1A JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001101000010101101111000110011000000100010011000001001"},
            PackTestCase{
                .name            = "PortableSuffix",
                .message         = "Q0CAL/P Q1A JO01",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110110011100001001101000010101101111000110011000000100010011000001010"},
            PackTestCase{
                .name            = "HashedFirstCallsign",
                .message         = "<PJ4/Q0CAL> Q1A -11",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00000010111001000010000010110000010101101111000110011000000111111010101000001"},
            PackTestCase{
                .name            = "HashedSecondCallsign",
                .message         = "Q1A <PJ4/Q0CAL> RR73",
                .expectedType    = MessageType::Standard,
                .expectedPayload = "00001010110111100011001100000000000101110010000100000101100111111001110101001"},
            PackTestCase{
                .name            = "NonstandardCallsignBehindAHash",
                .message         = "<Q1A> PJ4/Q0CAL RR73",
                .expectedType    = MessageType::Nonstandard,
                .expectedPayload = "10001011010100000000000110100011101000110001010011000011000011001101000100100"},
            PackTestCase{
                .name            = "NonstandardCallsignAheadOfAHash",
                .message         = "PJ4/Q0CAL <Q1A> 73",
                .expectedType    = MessageType::Nonstandard,
                .expectedPayload = "10001011010100000000000110100011101000110001010011000011000011001101001110100"},
            PackTestCase{
                .name            = "NonstandardCallsignWithRrr",
                .message         = "<Q0CAL> Q1RPI/QRP RRR",
                .expectedType    = MessageType::Nonstandard,
                .expectedPayload = "10001000110000000000000110101100001101011110100001010010111010001101100010100"},
            PackTestCase{
                .name            = "CqOfANonstandardCallsign",
                .message         = "CQ PJ4/Q0CAL",
                .expectedType    = MessageType::Nonstandard,
                .expectedPayload = "00111011000100000000000110100011101000110001010011000011000011001101000001100"},
            PackTestCase{
                .name            = "Telemetry",
                .message         = "123456789ABCDEF012",
                .expectedType    = MessageType::Telemetry,
                .expectedPayload = "00100100011010001010110011110001001101010111100110111101111000000010010101000"},
            PackTestCase{
                .name            = "LargestTelemetry",
                .message         = "7FFFFFFFFFFFFFFFFF",
                .expectedType    = MessageType::Telemetry,
                .expectedPayload = "11111111111111111111111111111111111111111111111111111111111111111111111101000"},
            PackTestCase{
                .name            = "FreeText",
                .message         = "TNX 73 GL",
                .expectedType    = MessageType::FreeText,
                .expectedPayload = "00000000000000000000001000011010110010000111101011111000101011110000000000000"},
            PackTestCase{
                .name            = "FreeTextOfThirteenCharacters",
                .message         = "RPITX-UI TEST",
                .expectedType    = MessageType::FreeText,
                .expectedPayload = "01011101100001100101011110010100011111011111101001100010111000100001100000000"},
            PackTestCase{
                .name            = "FreeTextOfOneWord",
                .message         = "HELLO",
                .expectedType    = MessageType::FreeText,
                .expectedPayload = "00000000000000000000000000000000000000000000011011010000011011110000101000000"},
        };
    }
}  // namespace

class Ft8PackMessageTest : public ::testing::TestWithParam<PackTestCase> {};

/**
 * @brief A message is packed into the 77 bits of its kind.
 */
TEST_P(Ft8PackMessageTest, PacksTheMessageIntoThePayloadOfItsKind) {
    const auto& testCase{GetParam()};

    const PackedMessage packed{packMessage(testCase.message)};

    EXPECT_EQ(packed.payload, payloadOf(testCase.expectedPayload));
    EXPECT_EQ(packed.type, testCase.expectedType);
}

/**
 * @brief A message of these kinds is received as it is written.
 */
TEST_P(Ft8PackMessageTest, NamesTheMessageAsTheTextReceiversPrint) {
    const auto& testCase{GetParam()};

    const PackedMessage packed{packMessage(testCase.message)};

    EXPECT_EQ(packed.received, testCase.message);
}

INSTANTIATE_TEST_SUITE_P(Messages, Ft8PackMessageTest, ::testing::ValuesIn(makePackTestCases()),
                         [](const ::testing::TestParamInfo<PackTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A standard message whose report lies beyond the 50 dB receivers print back is sent as free text when
 *        it fits one: as free text it is received as written.
 */
TEST(Ft8PackMessageFallbackTest, SendsAMessageWithAReportBeyondTheRangeAsFreeText) {
    constexpr std::string_view message{"Q1A Q0CAL -55"};

    const PackedMessage packed{packMessage(message)};

    EXPECT_EQ(packed.type, MessageType::FreeText);
    EXPECT_EQ(packed.payload,
              payloadOf("01011000011000000001010110110001010000110110100100000000111101111011010000000"));
    EXPECT_EQ(packed.received, message);
}

/**
 * @brief A call to all stations with 73 behind the callsign is no standard message and is sent as free text.
 *
 * A standard CQ takes a grid locator or nothing behind the callsign (pack77_1 of packjt77.f90).
 */
TEST(Ft8PackMessageFallbackTest, SendsACallToAllStationsWithAnEndingAsFreeText) {
    constexpr std::string_view message{"CQ Q0CAL 73"};

    const PackedMessage packed{packMessage(message)};

    EXPECT_EQ(packed.type, MessageType::FreeText);
    EXPECT_EQ(packed.payload,
              payloadOf("00000000000001100111011111000101001010011011101000100001110010111010100000000"));
    EXPECT_EQ(packed.received, message);
}

/**
 * @brief Of a text that fits no other kind of message and is longer than 13 characters, the first 13 are sent
 *        and named as the text receivers print.
 */
TEST(Ft8PackMessageFallbackTest, CutsALongerTextToTheThirteenCharactersOfFreeText) {
    const PackedMessage packed{packMessage("THE QUICK BROWN FOX")};

    EXPECT_EQ(packed.type, MessageType::FreeText);
    EXPECT_EQ(packed.payload,
              payloadOf("01100011011011010101011011001011111000101110011001110111000001100010001000000"));
    EXPECT_EQ(packed.received, "THE QUICK BRO");
}
