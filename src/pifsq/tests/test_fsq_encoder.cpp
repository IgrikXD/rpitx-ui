/**
 * @file test_fsq_encoder.cpp
 * @brief Unit tests for the encoding of a message into the tones of an FSQ transmission, against the varicode
 *        table and the transmit rules of fldigi.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "fsq_encoder.h"

namespace {
    using pifsq::encodeTransmission;
    using pifsq::isCallsign;
    using pifsq::isEncodable;
    using pifsq::MessageType;

    struct SentenceTestCase {
        std::string_view name;
        MessageType type{};
        std::string_view destination;
        std::string_view message;
        std::vector<uint8_t> expectedTones;
    };

    /**
     * @brief Render a SentenceTestCase as its name and its message for gtest listings and failure messages.
     */
    void PrintTo(const SentenceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\"}";
    }

    /**
     * @brief Sentences of the sender q0cal with the tones fldigi sends for them.
     *
     * The tones come from the varicode table (fsq_varicode.cxx), the sentence of tx_process() and the tone step of
     * send_symbol() of fldigi: "  \nq0cal:" and, in a directed sentence, the checksum "ce" of the callsign
     * (crc8.h), then the text and "  \b  " (directed) or "\n " (undirected).
     */
    std::vector<SentenceTestCase> makeSentenceTestCases() {
        return {
            SentenceTestCase{.name          = "DirectedToAllStations",
                             .type          = MessageType::Directed,
                             .destination   = "allcall",
                             .message       = "hi",
                             .expectedTones = {1, 2,  31, 16, 27, 25, 29, 31, 11, 3,  1,  5,  11, 13, 26,
                                               6, 10, 12, 25, 5,  6,  15, 25, 26, 27, 22, 21, 22, 23}},
            SentenceTestCase{
                .name          = "DirectedToOneStation",
                .type          = MessageType::Directed,
                .destination   = "q1rpi",
                .message       = "Test 73!",
                .expectedTones = {1,  2,  31, 16, 27, 25, 29, 31, 11, 3,  1,  5,  11, 29, 31, 29, 15, 32, 9,
                                  10, 31, 28, 1,  21, 9,  10, 18, 16, 20, 18, 30, 28, 29, 30, 25, 24, 25, 26}},
            SentenceTestCase{.name          = "Undirected",
                             .type          = MessageType::Undirected,
                             .destination   = "",
                             .message       = "cq cq",
                             .expectedTones = {1, 2, 31, 16, 27, 25, 29, 31, 11, 3, 1, 5, 23, 24, 28, 13, 9, 10}},
        };
    }
}  // namespace

class FsqSentenceTest : public ::testing::TestWithParam<SentenceTestCase> {};

/**
 * @brief A message is sent in the sentence of its type as the tones fldigi sends for the same sentence.
 */
TEST_P(FsqSentenceTest, SendsTheTonesOfTheReferenceTransmitter) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(encodeTransmission(testCase.type, "q0cal", testCase.destination, testCase.message),
              testCase.expectedTones);
}

INSTANTIATE_TEST_SUITE_P(Sentences, FsqSentenceTest, ::testing::ValuesIn(makeSentenceTestCases()),
                         [](const ::testing::TestParamInfo<SentenceTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A callsign is sent as it is written: capital letters take their own symbols, and the checksum of a
 *        directed sentence is that of the callsign as written, "a7" for Q0CAL.
 */
TEST(FsqSentenceCaseTest, SendsTheCallsignAsItIsWritten) {
    const std::vector<uint8_t> expectedTones{1,  2,  31, 16, 13, 24, 22, 26, 23, 25, 22, 2,  32, 24, 22, 24, 32,
                                             30, 32, 12, 25, 29, 31, 11, 24, 25, 1,  11, 12, 13, 8,  7,  8,  9};

    EXPECT_EQ(encodeTransmission(MessageType::Directed, "Q0CAL", "allcall", "hi"), expectedTones);
}

namespace {
    /**
     * @brief Tones of a sequence of symbols by the incremental frequency keying of FSQ: every symbol moves the
     *        tone up by its value plus one, modulo the 33 tones, starting from tone 0.
     */
    std::vector<uint8_t> tonesOf(const std::vector<uint8_t>& symbols) {
        constexpr int toneCount{33};
        std::vector<uint8_t> tones;
        tones.reserve(symbols.size());
        int tone{0};
        for (const uint8_t symbol: symbols) {
            tone = (tone + symbol + 1) % toneCount;
            tones.push_back(static_cast<uint8_t>(tone));
        }
        return tones;
    }

    struct VaricodeTestCase {
        std::string_view name;
        char character{};
        std::vector<uint8_t> expectedSymbols;
    };

    /**
     * @brief Render a VaricodeTestCase as its name and the code of its character for gtest listings and failure
     *        messages.
     */
    void PrintTo(const VaricodeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {character=" << static_cast<int>(testCase.character) << "}";
    }

    /**
     * @brief Characters of every group of the FSQ varicode with their symbols in the table of fldigi: one symbol
     *        for the space, the lower-case letters and the full stop, two for every other character, the second
     *        one 29, 30 or 31.
     */
    std::vector<VaricodeTestCase> makeVaricodeTestCases() {
        return {
            VaricodeTestCase{.name = "Space", .character = ' ', .expectedSymbols = {0}},
            VaricodeTestCase{.name = "LowerCaseA", .character = 'a', .expectedSymbols = {1}},
            VaricodeTestCase{.name = "LowerCaseZ", .character = 'z', .expectedSymbols = {26}},
            VaricodeTestCase{.name = "FullStop", .character = '.', .expectedSymbols = {27}},
            VaricodeTestCase{.name = "CommercialAt", .character = '@', .expectedSymbols = {0, 29}},
            VaricodeTestCase{.name = "UpperCaseA", .character = 'A', .expectedSymbols = {1, 29}},
            VaricodeTestCase{.name = "UpperCaseZ", .character = 'Z', .expectedSymbols = {26, 29}},
            VaricodeTestCase{.name = "QuestionMark", .character = '?', .expectedSymbols = {28, 29}},
            VaricodeTestCase{.name = "Tilde", .character = '~', .expectedSymbols = {0, 30}},
            VaricodeTestCase{.name = "DigitOne", .character = '1', .expectedSymbols = {1, 30}},
            VaricodeTestCase{.name = "DigitNine", .character = '9', .expectedSymbols = {9, 30}},
            VaricodeTestCase{.name = "DigitZero", .character = '0', .expectedSymbols = {10, 30}},
            VaricodeTestCase{.name = "ExclamationMark", .character = '!', .expectedSymbols = {11, 30}},
            VaricodeTestCase{.name = "Slash", .character = '/', .expectedSymbols = {23, 30}},
            VaricodeTestCase{.name = "GreaterThanSign", .character = '>', .expectedSymbols = {27, 30}},
            VaricodeTestCase{.name = "EqualsSign", .character = '=', .expectedSymbols = {0, 31}},
            VaricodeTestCase{.name = "Underscore", .character = '_', .expectedSymbols = {5, 31}},
            VaricodeTestCase{.name = "ClosingBrace", .character = '}', .expectedSymbols = {8, 31}},
            VaricodeTestCase{.name = "GraveAccent", .character = '`', .expectedSymbols = {9, 31}},
        };
    }
}  // namespace

class FsqVaricodeTest : public ::testing::TestWithParam<VaricodeTestCase> {};

/**
 * @brief A character of the message is sent as the symbols the varicode table gives it.
 *
 * The character is the whole message of an undirected sentence of the sender "a": two spaces (0), a line feed
 * (28), the "a" (1), a colon (24, 30), the character, a line feed and a space.
 */
TEST_P(FsqVaricodeTest, SendsTheSymbolsOfTheCharacter) {
    const auto& testCase{GetParam()};
    std::vector<uint8_t> expectedSymbols{0, 0, 28, 1, 24, 30};
    expectedSymbols.insert(expectedSymbols.end(), testCase.expectedSymbols.begin(), testCase.expectedSymbols.end());
    expectedSymbols.insert(expectedSymbols.end(), {28, 0});

    const auto tones{encodeTransmission(MessageType::Undirected, "a", "", std::string{testCase.character})};

    EXPECT_EQ(tones, tonesOf(expectedSymbols));
}

INSTANTIATE_TEST_SUITE_P(VaricodeTable, FsqVaricodeTest, ::testing::ValuesIn(makeVaricodeTestCases()),
                         [](const ::testing::TestParamInfo<VaricodeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CallsignTestCase {
        std::string_view name;
        std::string_view callsign;
        bool expectedCallsign{};
    };

    /**
     * @brief Render a CallsignTestCase as its name, its callsign and the expected answer for gtest listings and
     *        failure messages.
     */
    void PrintTo(const CallsignTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {callsign=\"" << testCase.callsign
            << "\", expectedCallsign=" << testCase.expectedCallsign << "}";
    }

    /**
     * @brief Callsigns of 1 - 19 letters, digits or slashes, and strings with another length or character.
     */
    std::vector<CallsignTestCase> makeCallsignTestCases() {
        return {
            CallsignTestCase{.name = "LowerCase", .callsign = "q0cal", .expectedCallsign = true},
            CallsignTestCase{.name = "UpperCase", .callsign = "Q0CAL", .expectedCallsign = true},
            CallsignTestCase{.name = "WithASlash", .callsign = "q0cal/p", .expectedCallsign = true},
            CallsignTestCase{.name = "OneCharacter", .callsign = "q", .expectedCallsign = true},
            CallsignTestCase{.name = "NineteenCharacters", .callsign = "q0calq0calq0calq0ca", .expectedCallsign = true},
            CallsignTestCase{.name = "TwentyCharacters", .callsign = "q0calq0calq0calq0cal", .expectedCallsign = false},
            CallsignTestCase{.name = "Empty", .callsign = "", .expectedCallsign = false},
            CallsignTestCase{.name = "WithASpace", .callsign = "q0 cal", .expectedCallsign = false},
            CallsignTestCase{.name = "WithAColon", .callsign = "q0cal:", .expectedCallsign = false},
            CallsignTestCase{.name = "WithAHyphen", .callsign = "q0cal-2", .expectedCallsign = false},
            CallsignTestCase{.name = "WithAnUnderscore", .callsign = "q0_cal", .expectedCallsign = false},
        };
    }
}  // namespace

class FsqCallsignTest : public ::testing::TestWithParam<CallsignTestCase> {};

/**
 * @brief A callsign is 1 - 19 letters, digits or slashes.
 *
 * fldigi and the FSQCall program look for the callsign of the sender in the 19 characters in front of the
 * colon, where a colon or a space would end it early; a hyphen, an underscore and the other trigger characters
 * of fldigi end the callsign of a destination.
 */
TEST_P(FsqCallsignTest, TellsACallsignFromOtherText) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(isCallsign(testCase.callsign), testCase.expectedCallsign);
}

INSTANTIATE_TEST_SUITE_P(CallsignForms, FsqCallsignTest, ::testing::ValuesIn(makeCallsignTestCases()),
                         [](const ::testing::TestParamInfo<CallsignTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct EncodableTestCase {
        std::string_view name;
        std::string_view message;
        bool expectedEncodable{};
    };

    /**
     * @brief Render an EncodableTestCase as its name and the expected answer for gtest listings and failure
     *        messages.
     */
    void PrintTo(const EncodableTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {expectedEncodable=" << testCase.expectedEncodable << "}";
    }

    /**
     * @brief Both ends of the printable ASCII characters, and the characters next to them and beyond ASCII.
     */
    std::vector<EncodableTestCase> makeEncodableTestCases() {
        return {
            EncodableTestCase{.name = "SpaceAndTilde", .message = " ~", .expectedEncodable = true},
            EncodableTestCase{.name = "MixedText", .message = "Hello, World! 73 de q0cal", .expectedEncodable = true},
            EncodableTestCase{.name = "LineFeed", .message = "a\nb", .expectedEncodable = false},
            EncodableTestCase{.name = "UnitSeparator", .message = "\x1F", .expectedEncodable = false},
            EncodableTestCase{.name = "Delete", .message = "\x7F", .expectedEncodable = false},
            EncodableTestCase{.name = "EightBitCharacter", .message = "caf\xE9", .expectedEncodable = false},
        };
    }
}  // namespace

class FsqEncodableTest : public ::testing::TestWithParam<EncodableTestCase> {};

/**
 * @brief A message is encodable when all of its characters are printable ASCII characters.
 */
TEST_P(FsqEncodableTest, TellsWhetherEveryCharacterIsPrintableAscii) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(isEncodable(testCase.message), testCase.expectedEncodable);
}

INSTANTIATE_TEST_SUITE_P(CharacterSet, FsqEncodableTest, ::testing::ValuesIn(makeEncodableTestCases()),
                         [](const ::testing::TestParamInfo<EncodableTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RefusedTransmissionTestCase {
        std::string_view name;
        MessageType type{};
        std::string_view callsign;
        std::string_view destination;
        std::string_view message;
    };

    /**
     * @brief Render a RefusedTransmissionTestCase as its name for gtest listings and failure messages.
     */
    void PrintTo(const RefusedTransmissionTestCase& testCase, std::ostream* os) {
        *os << testCase.name;
    }

    /**
     * @brief Transmissions with a sender or a destination that is no callsign and with a message the varicode
     *        cannot carry.
     */
    std::vector<RefusedTransmissionTestCase> makeRefusedTransmissionTestCases() {
        return {
            RefusedTransmissionTestCase{.name        = "SenderIsNoCallsign",
                                        .type        = MessageType::Undirected,
                                        .callsign    = "q0 cal",
                                        .destination = "",
                                        .message     = "cq"},
            RefusedTransmissionTestCase{.name        = "DestinationIsNoCallsign",
                                        .type        = MessageType::Directed,
                                        .callsign    = "q0cal",
                                        .destination = "all stations",
                                        .message     = "cq"},
            RefusedTransmissionTestCase{.name        = "MessageOutsideTheVaricode",
                                        .type        = MessageType::Undirected,
                                        .callsign    = "q0cal",
                                        .destination = "",
                                        .message     = "caf\xE9"},
        };
    }
}  // namespace

class FsqRefusedTransmissionTest : public ::testing::TestWithParam<RefusedTransmissionTestCase> {};

/**
 * @brief A transmission that cannot be encoded as written is refused with std::invalid_argument.
 */
TEST_P(FsqRefusedTransmissionTest, ThrowsInvalidArgument) {
    const auto& testCase{GetParam()};

    EXPECT_THROW(
        {
            [[maybe_unused]] const auto tones{
                encodeTransmission(testCase.type, testCase.callsign, testCase.destination, testCase.message)};
        },
        std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(Refusals, FsqRefusedTransmissionTest, ::testing::ValuesIn(makeRefusedTransmissionTestCases()),
                         [](const ::testing::TestParamInfo<RefusedTransmissionTestCase>& info) {
                             return std::string{info.param.name};
                         });
