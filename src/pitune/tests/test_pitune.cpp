/**
 * @file test_pitune.cpp
 * @brief Unit tests for the command line of the unmodulated carrier transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pitune.h"

namespace {
    using pitune::TuneParameters;
    using rpitx::cli::ParseResult;

    /**
     * @brief Project arguments onto the `char* argv[]` contract of main; arguments has to outlive the result.
     */
    std::vector<char*> toArgv(std::vector<std::string>& arguments) {
        std::vector<char*> argv;
        argv.reserve(arguments.size());
        for (auto& argument: arguments) {
            argv.push_back(argument.data());
        }
        return argv;
    }

    /**
     * @brief Drive parseArgs with an inline argument list.
     */
    ParseResult parseCommandLine(std::vector<std::string> arguments, TuneParameters& params) {
        auto argv{toArgv(arguments)};
        return pitune::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PituneParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief --freq is stored as the carrier frequency in whole Hz and nothing is printed.
 *
 * "434.5e6" is 434 500 000 Hz: the fraction in the mantissa tells the exact conversion from one that stops at
 * the decimal point (434) or drops the exponent.
 */
TEST_F(PituneParseArgsTest, StoresTheCarrierFrequency) {
    TuneParameters params;

    const ParseResult result{parseCommandLine({"pitune", "--freq", "434.5e6"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'500'000U);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A command line without --freq is refused with a diagnostic that names the option.
 */
TEST_F(PituneParseArgsTest, RefusesAMissingFrequency) {
    TuneParameters params;

    const ParseResult result{parseCommandLine({"pitune"}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--freq"), std::string_view::npos);
}

/**
 * @brief A frequency that is not a whole number of Hz is refused with a diagnostic that names the option, and
 *        the carrier frequency stays as it was.
 */
TEST_F(PituneParseArgsTest, RefusesAFrequencyOfFractionalHertz) {
    TuneParameters params{.transmissionFrequency = 144'000'000U};

    const ParseResult result{parseCommandLine({"pitune", "--freq", "434000000.5"}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_EQ(params.transmissionFrequency, 144'000'000U);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--freq"), std::string_view::npos);
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the carrier is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pitune::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PituneRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PituneRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pitune", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PituneRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pitune"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
