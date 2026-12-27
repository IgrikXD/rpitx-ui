/**
 * @file test_decimal_text.cpp
 * @brief Unit tests for rpitx::cli::decimalText, rpitx::cli::secondsText and rpitx::cli::parseDecimalNumber.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "cli_decimal_text.h"

namespace {
    struct FloatTextTestCase {
        std::string_view name;
        float value{};
        std::string_view expectedText;
    };

    /**
     * @brief Render a FloatTextTestCase as its name and the expected text for gtest listings and failure messages.
     */
    void PrintTo(const FloatTextTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedText=\"" << testCase.expectedText << "\"}";
    }

    /**
     * @brief Values of the float options: whole numbers of six, seven and eight digits - the default stream format
     *        writes the last two with an exponent -, fractions that it rounds to six significant digits or that a
     *        float holds only approximately (0.1, 0.0005), a negative value, zero, and the largest float, whose 39
     *        digits are longer than the first buffer of the text.
     */
    std::vector<FloatTextTestCase> makeFloatTextTestCases() {
        return {
            FloatTextTestCase{.name = "WholeNumber", .value = 100'000.0F, .expectedText = "100000"},
            FloatTextTestCase{.name = "SevenDigits", .value = 1'500'000.0F, .expectedText = "1500000"},
            FloatTextTestCase{
                .name = "SevenDigitsWithOneSignificant", .value = 2'000'000.0F, .expectedText = "2000000"},
            FloatTextTestCase{.name = "EightDigits", .value = 10'000'000.0F, .expectedText = "10000000"},
            FloatTextTestCase{.name = "SevenSignificantDigits", .value = 123'456.7F, .expectedText = "123456.7"},
            FloatTextTestCase{.name = "HalfBehindSixDigits", .value = 199'999.5F, .expectedText = "199999.5"},
            FloatTextTestCase{.name = "TenthHeldApproximately", .value = 0.1F, .expectedText = "0.1"},
            FloatTextTestCase{.name = "SmallFraction", .value = 0.0005F, .expectedText = "0.0005"},
            FloatTextTestCase{.name = "NegativeFraction", .value = -6.5F, .expectedText = "-6.5"},
            FloatTextTestCase{.name = "Zero", .value = 0.0F, .expectedText = "0"},
            FloatTextTestCase{.name         = "LargestFloat",
                              .value        = std::numeric_limits<float>::max(),
                              .expectedText = "340282346638528859811704183484516925440"},
        };
    }
}  // namespace

class DecimalTextFloatTest : public ::testing::TestWithParam<FloatTextTestCase> {};

/**
 * @brief A float is written as the shortest decimal text without an exponent that reads back as the same float.
 */
TEST_P(DecimalTextFloatTest, WritesTheShortestTextOfTheValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(rpitx::cli::decimalText(testCase.value), testCase.expectedText);
}

INSTANTIATE_TEST_SUITE_P(FloatValues, DecimalTextFloatTest, ::testing::ValuesIn(makeFloatTextTestCases()),
                         [](const ::testing::TestParamInfo<FloatTextTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct DoubleTextTestCase {
        std::string_view name;
        double value{};
        std::string_view expectedText;
    };

    /**
     * @brief Render a DoubleTextTestCase as its name and the expected text for gtest listings and failure messages.
     */
    void PrintTo(const DoubleTextTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedText=\"" << testCase.expectedText << "\"}";
    }

    /**
     * @brief Values of the double options: a whole number of seven digits, fractions of nine and of one significant
     *        digit, a value below 0.0001, which the default stream format writes with an exponent, and a negative
     *        value.
     */
    std::vector<DoubleTextTestCase> makeDoubleTextTestCases() {
        return {
            DoubleTextTestCase{.name = "SevenDigits", .value = 1'000'000.0, .expectedText = "1000000"},
            DoubleTextTestCase{.name = "NineSignificantDigits", .value = 123.456789, .expectedText = "123.456789"},
            DoubleTextTestCase{.name = "TenthHeldApproximately", .value = 0.1, .expectedText = "0.1"},
            DoubleTextTestCase{.name = "BelowATenThousandth", .value = 0.00001, .expectedText = "0.00001"},
            DoubleTextTestCase{.name = "NegativeFraction", .value = -6.5, .expectedText = "-6.5"},
        };
    }
}  // namespace

class DecimalTextDoubleTest : public ::testing::TestWithParam<DoubleTextTestCase> {};

/**
 * @brief A double is written as the shortest decimal text without an exponent that reads back as the same double.
 */
TEST_P(DecimalTextDoubleTest, WritesTheShortestTextOfTheValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(rpitx::cli::decimalText(testCase.value), testCase.expectedText);
}

INSTANTIATE_TEST_SUITE_P(DoubleValues, DecimalTextDoubleTest, ::testing::ValuesIn(makeDoubleTextTestCases()),
                         [](const ::testing::TestParamInfo<DoubleTextTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SecondsTextTestCase {
        std::string_view name;
        double seconds{};
        std::string_view expectedText;
    };

    /**
     * @brief Render a SecondsTextTestCase as its name and the expected text for gtest listings and failure messages.
     */
    void PrintTo(const SecondsTextTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedText=\"" << testCase.expectedText << "\"}";
    }

    /**
     * @brief Times of a transmission: a fraction of a second, one that rounds up and one that rounds down at the
     *        fourth digit behind the point, two that lie exactly half way and go to the even digit (2.1875 and
     *        4.3125 s: a POCSAG call of one and of three batches at 512 bit/s), one with two digits behind the point,
     *        a whole number of seconds before and after the rounding, a time below half a millisecond and one of
     *        seven digits in front of the point.
     */
    std::vector<SecondsTextTestCase> makeSecondsTextTestCases() {
        return {
            SecondsTextTestCase{.name = "FractionOfASecond", .seconds = 0.42, .expectedText = "0.42"},
            SecondsTextTestCase{.name = "RoundedUpAtTheFourthDigit", .seconds = 0.1656, .expectedText = "0.166"},
            SecondsTextTestCase{.name = "RoundedDownAtTheFourthDigit", .seconds = 7.5 / 45.45, .expectedText = "0.165"},
            SecondsTextTestCase{.name = "TieUpToTheEvenDigit", .seconds = 2.1875, .expectedText = "2.188"},
            SecondsTextTestCase{.name = "TieDownToTheEvenDigit", .seconds = 4.3125, .expectedText = "4.312"},
            SecondsTextTestCase{.name = "TwoDigitsBehindThePoint", .seconds = 12.64, .expectedText = "12.64"},
            SecondsTextTestCase{.name = "WholeNumber", .seconds = 30.0, .expectedText = "30"},
            SecondsTextTestCase{.name = "WholeNumberAfterRounding", .seconds = 29.9996, .expectedText = "30"},
            SecondsTextTestCase{.name = "BelowHalfAMillisecond", .seconds = 0.0004, .expectedText = "0"},
            SecondsTextTestCase{.name = "SevenDigitsInFront", .seconds = 1'234'567.8901, .expectedText = "1234567.89"},
        };
    }
}  // namespace

class SecondsTextTest : public ::testing::TestWithParam<SecondsTextTestCase> {};

/**
 * @brief A time is rounded to the millisecond and written without an exponent and without trailing zeros.
 */
TEST_P(SecondsTextTest, WritesTheTimeToTheMillisecond) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(rpitx::cli::secondsText(testCase.seconds), testCase.expectedText);
}

INSTANTIATE_TEST_SUITE_P(TransmissionTimes, SecondsTextTest, ::testing::ValuesIn(makeSecondsTextTestCases()),
                         [](const ::testing::TestParamInfo<SecondsTextTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidDecimalNumberTestCase {
        std::string_view name;
        std::string_view input;
        double expectedNumber{};
    };

    /**
     * @brief Render a ValidDecimalNumberTestCase as its name, the input text and the expected number for gtest listings
     *        and failure messages.
     */
    void PrintTo(const ValidDecimalNumberTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\", expectedNumber=" << testCase.expectedNumber
            << "}";
    }

    /**
     * @brief Notations the parser reads: zero, a whole number, a fraction below zero, a plus sign in front of a
     *        number, a fraction without a digit in front of its point and scientific notation with an exponent of
     *        either sign.
     */
    std::vector<ValidDecimalNumberTestCase> makeValidDecimalNumberTestCases() {
        return {
            ValidDecimalNumberTestCase{.name = "Zero", .input = "0", .expectedNumber = 0.0},
            ValidDecimalNumberTestCase{.name = "WholeNumber", .input = "6", .expectedNumber = 6.0},
            ValidDecimalNumberTestCase{.name = "NegativeFraction", .input = "-6.5", .expectedNumber = -6.5},
            ValidDecimalNumberTestCase{.name = "PlusSign", .input = "+6", .expectedNumber = 6.0},
            ValidDecimalNumberTestCase{.name = "FractionWithoutALeadingDigit", .input = ".25", .expectedNumber = 0.25},
            ValidDecimalNumberTestCase{.name = "ScientificNotation", .input = "1e1", .expectedNumber = 10.0},
            ValidDecimalNumberTestCase{.name = "NegativeExponent", .input = "-25e-1", .expectedNumber = -2.5},
        };
    }
}  // namespace

class ParseDecimalNumberTest : public ::testing::TestWithParam<ValidDecimalNumberTestCase> {};

/**
 * @brief A number in decimal or scientific notation resolves to its value.
 */
TEST_P(ParseDecimalNumberTest, ResolvesToTheNumber) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseDecimalNumber(testCase.input)};

    ASSERT_TRUE(parsed.has_value());
    EXPECT_DOUBLE_EQ(parsed.value(), testCase.expectedNumber);
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, ParseDecimalNumberTest,
                         ::testing::ValuesIn(makeValidDecimalNumberTestCases()),
                         [](const ::testing::TestParamInfo<ValidDecimalNumberTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidDecimalNumberTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidDecimalNumberTestCase as its name and the rejected input for gtest listings and failure
     *        messages.
     */
    void PrintTo(const InvalidDecimalNumberTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Texts the parser must reject: no number at all, a sign without a number or in front of another sign,
     *        values that are not finite, a hexadecimal number, a digit separator, white space around the number and
     *        a number with anything behind it.
     */
    std::vector<InvalidDecimalNumberTestCase> makeInvalidDecimalNumberTestCases() {
        return {
            InvalidDecimalNumberTestCase{.name = "Empty", .input = ""},
            InvalidDecimalNumberTestCase{.name = "NonNumeric", .input = "ppm"},
            InvalidDecimalNumberTestCase{.name = "PlusSignAlone", .input = "+"},
            InvalidDecimalNumberTestCase{.name = "PlusSignInFrontOfAMinusSign", .input = "+-6"},
            InvalidDecimalNumberTestCase{.name = "TwoPlusSigns", .input = "++6"},
            InvalidDecimalNumberTestCase{.name = "NanLiteral", .input = "nan"},
            InvalidDecimalNumberTestCase{.name = "InfinityLiteral", .input = "inf"},
            InvalidDecimalNumberTestCase{.name = "ExponentOverflowsDouble", .input = "1e999"},
            InvalidDecimalNumberTestCase{.name = "Hexadecimal", .input = "0x10"},
            InvalidDecimalNumberTestCase{.name = "HexadecimalWithAnExponent", .input = "0x1p4"},
            InvalidDecimalNumberTestCase{.name = "DigitSeparator", .input = "1_0"},
            InvalidDecimalNumberTestCase{.name = "LeadingSpace", .input = " 6"},
            InvalidDecimalNumberTestCase{.name = "TrailingSpace", .input = "6 "},
            InvalidDecimalNumberTestCase{.name = "TrailingUnit", .input = "6ppm"},
            InvalidDecimalNumberTestCase{.name = "DecimalComma", .input = "6,5"},
        };
    }
}  // namespace

class ParseDecimalNumberRejectionTest : public ::testing::TestWithParam<InvalidDecimalNumberTestCase> {};

/**
 * @brief A text that is not one finite number in decimal or scientific notation resolves to std::nullopt.
 */
TEST_P(ParseDecimalNumberRejectionTest, ReturnsNullopt) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseDecimalNumber(testCase.input)};

    EXPECT_EQ(parsed, std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, ParseDecimalNumberRejectionTest,
                         ::testing::ValuesIn(makeInvalidDecimalNumberTestCases()),
                         [](const ::testing::TestParamInfo<InvalidDecimalNumberTestCase>& info) {
                             return std::string{info.param.name};
                         });
