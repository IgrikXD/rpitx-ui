/**
 * @file test_opera_encoder.cpp
 * @brief Unit tests for the encoding of a callsign into the symbols of an Opera transmission, against the symbols
 *        of an independent encoder.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <array>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "opera_encoder.h"

namespace {
    /**
     * @brief Symbols of a transmission as a string of 1 (carrier on) and 0 (carrier off).
     */
    std::string symbolString(const std::array<bool, piopera::SYMBOL_COUNT>& symbols) {
        std::string text;
        text.reserve(symbols.size());
        for (const bool symbol: symbols) {
            text += symbol ? '1' : '0';
        }
        return text;
    }

    struct KnownAnswerTestCase {
        std::string_view name;
        std::string_view callsign;
        std::string_view expectedSymbols;
    };

    /**
     * @brief Render a KnownAnswerTestCase as its name and its callsign for gtest listings and failure messages.
     */
    void PrintTo(const KnownAnswerTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {callsign=" << testCase.callsign << "}";
    }

    /**
     * @brief Callsigns of the forms the code carries, with the symbols the reference encoder, the Opera encoder of
     *        the original rpitx package, generates for them; its decoder reads each back with a valid check value.
     *
     * Q0BS, Q0J and Q0B give a zero low byte and a zero high byte of the first check value and a zero high byte
     * of the second, which the code sends as 27 and 43. QQ0AB has a prefix of two characters and positions left
     * over behind it: a placement by the length of the callsign instead of by its prefix would move it. 0Q1ABC is
     * fictitious as well: no series of callsigns begins with 0.
     */
    std::vector<KnownAnswerTestCase> makeKnownAnswerTestCases() {
        return {
            KnownAnswerTestCase{.name            = "FiveCharacterCallsign",
                                .callsign        = "Q0CAL",
                                .expectedSymbols = "101101010010110101010011010100110100110010101010110011010100"
                                                   "101010101101001011010011001100110010110010101101001100101101"
                                                   "010011010101010011010100101100110101010101010011001101001100"
                                                   "11010100110011001010101100110011010011010011010100101100110"},
            KnownAnswerTestCase{.name            = "SixCharacterCallsign",
                                .callsign        = "QA1ABC",
                                .expectedSymbols = "101011001101010100101010110010101100110100110011010010101010"
                                                   "101010110100110101001101010101010011010101001100101010110011"
                                                   "001100101101001011001011001011001011001100101011001101001100"
                                                   "11010010110011010010110010101010101101001100110011010100101"},
            KnownAnswerTestCase{.name            = "TwoCharacterPrefixAndTwoLetterSuffix",
                                .callsign        = "QQ0AB",
                                .expectedSymbols = "101011010100110010101100110101010100110101010011010011001010"
                                                   "101100110100110101010100110010110010110011001100110010110011"
                                                   "001011001010110101001011001101010011001010101011010101001100"
                                                   "11010010101100110100101100101011001011010101010101010010110"},
            KnownAnswerTestCase{.name            = "DigitAtTheStart",
                                .callsign        = "0Q1ABC",
                                .expectedSymbols = "101100110100101100101101010011010100101101010101001010101011"
                                                   "010100101100101101001010110100101100110010101100101101010011"
                                                   "010100110011010101010100110010101010110011010101010100101011"
                                                   "01010100101011010011001010101100110010110101001101010100101"},
            KnownAnswerTestCase{.name            = "LastLetterAndDigitOfEveryPlace",
                                .callsign        = "QZ9ZZZ",
                                .expectedSymbols = "101011010010101011010010110100101010110100110011001101001101"
                                                   "001101010100110010110011010101001100101010101100110010110010"
                                                   "101011010011010101001011010100110010110011001010101101001010"
                                                   "11010100101101010101010100101010110010101010101011010010101"},
            KnownAnswerTestCase{.name            = "ZeroLowByteOfTheFirstCheckValue",
                                .callsign        = "Q0BS",
                                .expectedSymbols = "101101010010110011010101001100101010110010101010101011001101"
                                                   "010100110101001011010011001100110011001100101101001100101101"
                                                   "010011010101001011010100101100101101001100110011010101001100"
                                                   "11010010110101010101010010110011010011010011010100110010110"},
            KnownAnswerTestCase{.name            = "ZeroHighByteOfTheFirstCheckValue",
                                .callsign        = "Q0J",
                                .expectedSymbols = "101101010010101101010011001100110010110010101011010100110010"
                                                   "110010101101001011010011010010101101010011001101001100110010"
                                                   "110011001010101011010100101100101011010101001100110101001100"
                                                   "11010010101010110011010100110011010010101010110010101011001"},
            KnownAnswerTestCase{.name            = "ZeroHighByteOfTheSecondCheckValue",
                                .callsign        = "Q0B",
                                .expectedSymbols = "101101010010110011010011010011010100110010101010110011010100"
                                                   "101010110101001011010010101100110011001011001101001100101011"
                                                   "010011001010101101010100101100110101010100110010110101001100"
                                                   "11010010110011010101010100110011010011010011010101001101010"},
            KnownAnswerTestCase{.name            = "LowerCaseCallsign",
                                .callsign        = "q0cal",
                                .expectedSymbols = "101101010010110101010011010100110100110010101010110011010100"
                                                   "101010101101001011010011001100110010110010101101001100101101"
                                                   "010011010101010011010100101100110101010101010011001101001100"
                                                   "11010100110011001010101100110011010011010011010100101100110"},
        };
    }
}  // namespace

class OperaKnownAnswerTest : public ::testing::TestWithParam<KnownAnswerTestCase> {};

/**
 * @brief A callsign, in either case of its letters, is encoded into the symbols the reference encoder generates
 *        for it.
 */
TEST_P(OperaKnownAnswerTest, EncodesTheCallsignAsTheReferenceEncoderDoes) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(symbolString(piopera::encodeTransmission(testCase.callsign)), testCase.expectedSymbols);
}

INSTANTIATE_TEST_SUITE_P(CallsignForms, OperaKnownAnswerTest, ::testing::ValuesIn(makeKnownAnswerTestCases()),
                         [](const ::testing::TestParamInfo<KnownAnswerTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct EncodableTestCase {
        std::string_view name;
        std::string_view callsign;
        bool expectedEncodable{};
    };

    /**
     * @brief Render an EncodableTestCase as its name, its callsign and the expected answer for gtest listings and
     *        failure messages.
     */
    void PrintTo(const EncodableTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {callsign=\"" << testCase.callsign
            << "\", expectedEncodable=" << testCase.expectedEncodable << "}";
    }

    /**
     * @brief Callsigns of the form the code carries - one or two letters or digits, a digit, one to three
     *        letters - and callsigns that break each part of it.
     */
    std::vector<EncodableTestCase> makeEncodableTestCases() {
        return {
            EncodableTestCase{.name = "ShortestCallsign", .callsign = "Q1A", .expectedEncodable = true},
            EncodableTestCase{.name = "LongestCallsign", .callsign = "QA1ABC", .expectedEncodable = true},
            EncodableTestCase{.name = "DigitAtTheStart", .callsign = "0Q1ABC", .expectedEncodable = true},
            EncodableTestCase{.name = "DigitInThePrefix", .callsign = "Q90AB", .expectedEncodable = true},
            EncodableTestCase{.name = "LowerCase", .callsign = "q0cal", .expectedEncodable = true},
            EncodableTestCase{.name = "Empty", .callsign = "", .expectedEncodable = false},
            EncodableTestCase{.name = "NoDigit", .callsign = "QCAL", .expectedEncodable = false},
            EncodableTestCase{.name = "NoLetterBehindTheDigit", .callsign = "Q0", .expectedEncodable = false},
            EncodableTestCase{.name = "FourLettersBehindTheDigit", .callsign = "Q0CALL", .expectedEncodable = false},
            EncodableTestCase{.name = "ThreeCharactersBeforeTheDigit", .callsign = "QAB1C", .expectedEncodable = false},
            EncodableTestCase{.name = "DigitInTheSuffix", .callsign = "Q0C4L", .expectedEncodable = false},
            EncodableTestCase{.name = "SevenCharacters", .callsign = "QA1ABCD", .expectedEncodable = false},
            EncodableTestCase{.name = "SpaceInside", .callsign = "Q0 AL", .expectedEncodable = false},
        };
    }
}  // namespace

class OperaEncodableTest : public ::testing::TestWithParam<EncodableTestCase> {};

/**
 * @brief Only a callsign of one or two letters or digits, a digit and one to three letters can be carried.
 */
TEST_P(OperaEncodableTest, TellsWhetherTheCodeCarriesTheCallsign) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(piopera::isEncodable(testCase.callsign), testCase.expectedEncodable);
}

INSTANTIATE_TEST_SUITE_P(CallsignForms, OperaEncodableTest, ::testing::ValuesIn(makeEncodableTestCases()),
                         [](const ::testing::TestParamInfo<EncodableTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A callsign the code cannot carry is refused with std::invalid_argument instead of sent as another one.
 */
TEST(OperaEncoderTest, RefusesACallsignTheCodeCannotCarry) {
    EXPECT_THROW(
        { [[maybe_unused]] const auto symbols{piopera::encodeTransmission("Q0CALL")}; }, std::invalid_argument);
}
