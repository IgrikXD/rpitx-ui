/**
 * @file test_crystal_error.cpp
 * @brief Unit tests for the crystal error of the board on the command line: rpitx::cli::parseCrystalError and
 *        rpitx::cli::addCrystalErrorOption.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_common.h"
#include "cli_crystal_error.h"
#include "cli_parse_result.h"
#include "command_line.h"

namespace {
    struct CrystalErrorTestCase {
        std::string_view name;
        std::string_view input;
        double expectedPpm{};
    };

    /**
     * @brief Render a CrystalErrorTestCase as its name, the input text and the expected crystal error for gtest
     *        listings and failure messages.
     */
    void PrintTo(const CrystalErrorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\", expectedPpm=" << testCase.expectedPpm << "}";
    }

    /**
     * @brief A crystal that runs fast, one that runs slow and one without an error, and both ends of the 200 ppm
     *        the transmitters correct.
     */
    std::vector<CrystalErrorTestCase> makeCrystalErrorTestCases() {
        return {
            CrystalErrorTestCase{.name = "FastCrystal", .input = "10.4", .expectedPpm = 10.4},
            CrystalErrorTestCase{.name = "SlowCrystal", .input = "-32.5", .expectedPpm = -32.5},
            CrystalErrorTestCase{.name = "NoError", .input = "0", .expectedPpm = 0.0},
            CrystalErrorTestCase{.name = "LargestErrorOfAFastCrystal", .input = "200", .expectedPpm = 200.0},
            CrystalErrorTestCase{.name = "LargestErrorOfASlowCrystal", .input = "-200", .expectedPpm = -200.0},
        };
    }
}  // namespace

class ParseCrystalErrorTest : public ::testing::TestWithParam<CrystalErrorTestCase> {};

/**
 * @brief A decimal number within 200 ppm of 0 resolves to the crystal error.
 */
TEST_P(ParseCrystalErrorTest, ResolvesToTheCrystalError) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseCrystalError(testCase.input)};

    ASSERT_TRUE(parsed.has_value());
    EXPECT_DOUBLE_EQ(parsed.value(), testCase.expectedPpm);
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, ParseCrystalErrorTest, ::testing::ValuesIn(makeCrystalErrorTestCases()),
                         [](const ::testing::TestParamInfo<CrystalErrorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RefusedCrystalErrorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render a RefusedCrystalErrorTestCase as its name and the rejected input for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RefusedCrystalErrorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Texts the parser must reject: values just beyond either end of the 200 ppm the transmitters correct,
     *        and a text that is no number.
     */
    std::vector<RefusedCrystalErrorTestCase> makeRefusedCrystalErrorTestCases() {
        return {
            RefusedCrystalErrorTestCase{.name = "BeyondTheLargestErrorOfAFastCrystal", .input = "200.1"},
            RefusedCrystalErrorTestCase{.name = "BeyondTheLargestErrorOfASlowCrystal", .input = "-200.1"},
            RefusedCrystalErrorTestCase{.name = "NotANumber", .input = "fast"},
        };
    }
}  // namespace

class ParseCrystalErrorRejectionTest : public ::testing::TestWithParam<RefusedCrystalErrorTestCase> {};

/**
 * @brief A text that is not one decimal number within 200 ppm of 0 resolves to std::nullopt.
 */
TEST_P(ParseCrystalErrorRejectionTest, ReturnsNullopt) {
    const auto& testCase{GetParam()};
    const auto parsed{rpitx::cli::parseCrystalError(testCase.input)};

    EXPECT_EQ(parsed, std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(RefusedInputMatrix, ParseCrystalErrorRejectionTest,
                         ::testing::ValuesIn(makeRefusedCrystalErrorTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCrystalErrorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive parseCliApp for an application that takes --ppm alone, with an inline argument list.
     */
    rpitx::cli::ParseResult parseCrystalErrorOption(std::vector<std::string> arguments,
                                                    std::optional<double>& crystalError) {
        CLI::App app{"test"};
        rpitx::cli::addCrystalErrorOption(app, crystalError);
        auto argv{toArgv(arguments)};
        return rpitx::cli::parseCliApp(app, static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class CrystalErrorOptionTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief --ppm assigns the crystal error of the command line, without a diagnostic.
 *
 * +10.4 carries the plus sign that the parser of a crystal error admits in front of a number.
 */
TEST_F(CrystalErrorOptionTest, AssignsTheCrystalErrorOfTheCommandLine) {
    std::optional<double> crystalError;

    const rpitx::cli::ParseResult result{parseCrystalErrorOption({"prog", "--ppm", "+10.4"}, crystalError)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(crystalError.has_value());
    EXPECT_DOUBLE_EQ(crystalError.value(), 10.4);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A command line without --ppm leaves the crystal error empty.
 */
TEST_F(CrystalErrorOptionTest, LeavesTheCrystalErrorEmptyWithoutTheOption) {
    std::optional<double> crystalError;

    const rpitx::cli::ParseResult result{parseCrystalErrorOption({"prog"}, crystalError)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(crystalError, std::nullopt);
}

/**
 * @brief A crystal error beyond 200 ppm is refused with a diagnostic that names the option and the range.
 */
TEST_F(CrystalErrorOptionTest, RefusesACrystalErrorBeyondTheCorrectedRange) {
    std::optional<double> crystalError;

    const rpitx::cli::ParseResult result{parseCrystalErrorOption({"prog", "--ppm", "-200.5"}, crystalError)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_EQ(crystalError, std::nullopt);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--ppm"), std::string_view::npos);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("[-200, 200] ppm"), std::string_view::npos);
}

/**
 * @brief A hexadecimal crystal error is refused: the option takes a number in decimal or scientific notation only.
 */
TEST_F(CrystalErrorOptionTest, RefusesAHexadecimalCrystalError) {
    std::optional<double> crystalError;

    const rpitx::cli::ParseResult result{parseCrystalErrorOption({"prog", "--ppm", "0x10"}, crystalError)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_EQ(crystalError, std::nullopt);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--ppm"), std::string_view::npos);
}
