/**
 * @file test_parse_frequency.cpp
 * @brief Unit tests for rpitx::cli::parseFrequencyHz.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "cli_common.h"

namespace {
    struct ValidFrequencyTestCase {
        std::string_view name;
        std::string_view input;
        std::uint64_t expectedHz{};
    };

    /**
     * @brief Render a ValidFrequencyTestCase as its name plus the raw input text and the
     *        expected Hz result for gtest listings and failure messages.
     */
    void PrintTo(const ValidFrequencyTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\", expectedHz=" << testCase.expectedHz << "}";
    }

    /**
     * @brief Inputs the parser must accept: integer decimal notation across several magnitudes,
     *        scientific notation in both lower- and upper-case `e`, decimal-mantissa scientific
     *        whose mathematical result is integer-valued in Hz, a value at the 2^32 boundary
     *        to guard against silent 32-bit truncation, and the largest representable double
     *        strictly below 2^64 to probe the strict-less-than admit-side of the upper bound.
     */
    std::vector<ValidFrequencyTestCase> makeValidFrequencyTestCases() {
        return {
            ValidFrequencyTestCase{.name = "IntegerOne", .input = "1", .expectedHz = 1ULL},
            ValidFrequencyTestCase{.name = "IntegerKilohertz", .input = "1000", .expectedHz = 1'000ULL},
            ValidFrequencyTestCase{
                .name = "IntegerHundredMegahertz", .input = "100000000", .expectedHz = 100'000'000ULL},
            ValidFrequencyTestCase{.name = "ScientificLowerCaseE", .input = "100e6", .expectedHz = 100'000'000ULL},
            ValidFrequencyTestCase{.name = "ScientificUpperCaseE", .input = "100E6", .expectedHz = 100'000'000ULL},
            ValidFrequencyTestCase{
                .name = "DecimalMantissaIntegerHz", .input = "100.0e6", .expectedHz = 100'000'000ULL},
            ValidFrequencyTestCase{
                .name = "FractionalMantissaResolvesToInteger", .input = "100.5e6", .expectedHz = 100'500'000ULL},
            ValidFrequencyTestCase{.name = "GigahertzScientific", .input = "1.5e9", .expectedHz = 1'500'000'000ULL},
            ValidFrequencyTestCase{
                .name = "SixDecimalsResolveToInteger", .input = "1.234567e6", .expectedHz = 1'234'567ULL},
            ValidFrequencyTestCase{
                .name = "AtTwoToTheThirtyTwo", .input = "4294967296", .expectedHz = 4'294'967'296ULL},
            ValidFrequencyTestCase{.name       = "NearTwoToTheSixtyFour",
                                   .input      = "18446744073709549568",
                                   .expectedHz = 18'446'744'073'709'549'568ULL},
        };
    }
}  // namespace

class ParseFrequencyHzTest : public ::testing::TestWithParam<ValidFrequencyTestCase> {};

/**
 * @brief Valid frequency text resolves to the corresponding integer Hz value.
 *
 * AtTwoToTheThirtyTwo guards against silent 32-bit truncation that smaller cases cannot
 * detect. NearTwoToTheSixtyFour pins the strict `< 2^64` admit-side of the range check at
 * 18_446_744_073_709_549_568 - the largest representable double strictly below 2^64.
 *
 * The split assertions: ASSERT_TRUE prevents parsed.value() from throwing
 * bad_optional_access on a nullopt regression, giving a clean precondition-style failure;
 * EXPECT_EQ pins exact-Hz correctness against truncation or mantissa-handling regressions
 * that a has_value()-only check would miss.
 */
TEST_P(ParseFrequencyHzTest, ResolvesToExpectedHz) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseFrequencyHz(testCase.input)};

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed.value(), testCase.expectedHz);
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, ParseFrequencyHzTest, ::testing::ValuesIn(makeValidFrequencyTestCases()),
                         [](const ::testing::TestParamInfo<ValidFrequencyTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidFrequencyTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidFrequencyTestCase as its name plus the rejected input
     *        for gtest listings and failure messages.
     */
    void PrintTo(const InvalidFrequencyTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Inputs the parser must reject - one named case per distinct failure class,
     *        ordered by which parser gate they trip: truly-empty text; whitespace-only
     *        and wholly-non-numeric input; exponents beyond double's representable range;
     *        trailing non-numeric content (alphabetic, unit suffix, embedded whitespace,
     *        mixed-unit); IEEE-754 inf/nan; non-positive magnitudes in both notations;
     *        values at or above the 2^64 uint64 bound; and sub-integer fractional Hz.
     */
    std::vector<InvalidFrequencyTestCase> makeInvalidFrequencyTestCases() {
        return {
            InvalidFrequencyTestCase{.name = "Empty", .input = ""},
            InvalidFrequencyTestCase{.name = "Whitespace", .input = " "},
            InvalidFrequencyTestCase{.name = "NonNumeric", .input = "abc"},
            InvalidFrequencyTestCase{.name = "ExponentOverflowsDouble", .input = "1e999"},
            InvalidFrequencyTestCase{.name = "TrailingAlpha", .input = "100abc"},
            InvalidFrequencyTestCase{.name = "TrailingUnit", .input = "100Hz"},
            InvalidFrequencyTestCase{.name = "TrailingSpace", .input = "100 "},
            InvalidFrequencyTestCase{.name = "TrailingScientificUnit", .input = "1e6kHz"},
            InvalidFrequencyTestCase{.name = "InfinityLiteral", .input = "inf"},
            InvalidFrequencyTestCase{.name = "NanLiteral", .input = "nan"},
            InvalidFrequencyTestCase{.name = "NegativeInteger", .input = "-1"},
            InvalidFrequencyTestCase{.name = "NegativeScientific", .input = "-1e3"},
            InvalidFrequencyTestCase{.name = "Zero", .input = "0"},
            InvalidFrequencyTestCase{.name = "ZeroDecimal", .input = "0.0"},
            InvalidFrequencyTestCase{.name = "AtTwoToTheSixtyFour", .input = "18446744073709551616"},
            InvalidFrequencyTestCase{.name = "AboveTwoToTheSixtyFour", .input = "1e20"},
            InvalidFrequencyTestCase{.name = "FractionalHzDecimal", .input = "100.5"},
            InvalidFrequencyTestCase{.name = "FractionalHzScientific", .input = "1.55e1"},
        };
    }
}  // namespace

class ParseFrequencyHzRejectionTest : public ::testing::TestWithParam<InvalidFrequencyTestCase> {};

/**
 * @brief Inputs that violate the parser's contract round-trip to std::nullopt.
 *
 * One named case per distinct failure class so a regression in any single gate is
 * attributable from the case name alone. AtTwoToTheSixtyFour / AboveTwoToTheSixtyFour
 * are distinct from ExponentOverflowsDouble - the first two overflow uint64, the latter
 * overflows double's exponent range.
 *
 * Comparing against std::nullopt rather than negating has_value() keeps failure messages
 * readable - gtest's pretty-printer surfaces the wrapped value on mismatch.
 */
TEST_P(ParseFrequencyHzRejectionTest, ReturnsNullopt) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseFrequencyHz(testCase.input)};

    EXPECT_EQ(parsed, std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, ParseFrequencyHzRejectionTest,
                         ::testing::ValuesIn(makeInvalidFrequencyTestCases()),
                         [](const ::testing::TestParamInfo<InvalidFrequencyTestCase>& info) {
                             return std::string{info.param.name};
                         });
