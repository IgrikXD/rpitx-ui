/**
 * @file test_crystal_error.cpp
 * @brief Unit tests for rpitx::cli::parseCrystalError and rpitx::cli::crystalErrorRangeText.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "cli_crystal_error.h"

namespace {
    struct ValidCrystalErrorTestCase {
        std::string_view name;
        std::string_view input;
        double expectedPpm{};
    };

    /**
     * @brief Render a ValidCrystalErrorTestCase as its name, the input text and the expected crystal error for gtest
     *        listings and failure messages.
     */
    void PrintTo(const ValidCrystalErrorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\", expectedPpm=" << testCase.expectedPpm << "}";
    }

    /**
     * @brief A crystal that runs fast, one that runs slow and one without an error, and both ends of the 200 ppm
     *        the transmitters correct.
     */
    std::vector<ValidCrystalErrorTestCase> makeValidCrystalErrorTestCases() {
        return {
            ValidCrystalErrorTestCase{.name = "FastCrystal", .input = "10.4", .expectedPpm = 10.4},
            ValidCrystalErrorTestCase{.name = "SlowCrystal", .input = "-32.5", .expectedPpm = -32.5},
            ValidCrystalErrorTestCase{.name = "NoError", .input = "0", .expectedPpm = 0.0},
            ValidCrystalErrorTestCase{.name = "LargestErrorOfAFastCrystal", .input = "200", .expectedPpm = 200.0},
            ValidCrystalErrorTestCase{.name = "LargestErrorOfASlowCrystal", .input = "-200", .expectedPpm = -200.0},
        };
    }
}  // namespace

class ParseCrystalErrorTest : public ::testing::TestWithParam<ValidCrystalErrorTestCase> {};

/**
 * @brief A decimal number within 200 ppm of 0 resolves to the crystal error.
 */
TEST_P(ParseCrystalErrorTest, ResolvesToTheCrystalError) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseCrystalError(testCase.input)};

    ASSERT_TRUE(parsed.has_value());
    EXPECT_DOUBLE_EQ(parsed.value(), testCase.expectedPpm);
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, ParseCrystalErrorTest, ::testing::ValuesIn(makeValidCrystalErrorTestCases()),
                         [](const ::testing::TestParamInfo<ValidCrystalErrorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidCrystalErrorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidCrystalErrorTestCase as its name and the rejected input for gtest listings and failure
     *        messages.
     */
    void PrintTo(const InvalidCrystalErrorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Texts the parser must reject: values just beyond either end of the 200 ppm the transmitters correct,
     *        and a text that is no number.
     */
    std::vector<InvalidCrystalErrorTestCase> makeInvalidCrystalErrorTestCases() {
        return {
            InvalidCrystalErrorTestCase{.name = "BeyondTheLargestErrorOfAFastCrystal", .input = "200.1"},
            InvalidCrystalErrorTestCase{.name = "BeyondTheLargestErrorOfASlowCrystal", .input = "-200.1"},
            InvalidCrystalErrorTestCase{.name = "NotANumber", .input = "fast"},
        };
    }
}  // namespace

class ParseCrystalErrorRejectionTest : public ::testing::TestWithParam<InvalidCrystalErrorTestCase> {};

/**
 * @brief A text that is not one decimal number within 200 ppm of 0 resolves to std::nullopt.
 */
TEST_P(ParseCrystalErrorRejectionTest, ReturnsNullopt) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseCrystalError(testCase.input)};

    EXPECT_EQ(parsed, std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, ParseCrystalErrorRejectionTest,
                         ::testing::ValuesIn(makeInvalidCrystalErrorTestCases()),
                         [](const ::testing::TestParamInfo<InvalidCrystalErrorTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The range of the crystal errors is written with both of its ends and the unit.
 */
TEST(CrystalErrorRangeTextTest, NamesBothEndsInPpm) {
    EXPECT_EQ(rpitx::cli::crystalErrorRangeText(), "[-200, 200] ppm");
}
