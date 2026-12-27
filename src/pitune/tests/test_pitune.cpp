/**
 * @file test_pitune.cpp
 * @brief Unit tests for the command line of the unmodulated carrier transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "active_transmitter.h"
#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "command_line.h"
#include "pitune.h"

class PituneParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief --freq is stored as the carrier frequency in whole Hz, without a diagnostic; without --ppm the crystal
 *        error stored for the board applies.
 *
 * "434.5e6" is 434 500 000 Hz: the fraction in the mantissa tells the exact conversion from one that stops at
 * the decimal point (434) or drops the exponent.
 */
TEST_F(PituneParseArgsTest, StoresTheCarrierFrequency) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'500'000U);
    EXPECT_EQ(params.crystalError, std::nullopt);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PituneParseArgsTest, StoresTheCrystalError) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief A frequency that is not a whole number of Hz is refused with a diagnostic that names the option, and
 *        the carrier frequency stays as it was.
 */
TEST_F(PituneParseArgsTest, RefusesAFrequencyOfFractionalHertz) {
    pitune::TuneParameters params{.transmissionFrequency = 144'000'000U, .crystalError = std::nullopt};

    const rpitx::cli::ParseResult result{
        parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434000000.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_EQ(params.transmissionFrequency, 144'000'000U);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--freq"), std::string_view::npos);
}

namespace {
    struct RefusedCommandLineTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view expectedDiagnostic;
    };

    /**
     * @brief Render a RefusedCommandLineTestCase as its name and the text expected in the diagnostic for gtest
     *        listings and failure messages.
     */
    void PrintTo(const RefusedCommandLineTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedDiagnostic=" << testCase.expectedDiagnostic << "}";
    }

    /**
     * @brief Command lines the transmitter cannot run: without the frequency, and with a crystal error beyond 200 ppm
     *        or in hexadecimal.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name = "MissingFrequency", .arguments = {"pitune"}, .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorBeyondTheCorrectedRange",
                                       .arguments          = {"pitune", "--freq", "434.5e6", "--ppm", "200.5"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorInHexadecimal",
                                       .arguments          = {"pitune", "--freq", "434.5e6", "--ppm", "0x10"},
                                       .expectedDiagnostic = "--ppm"},
        };
    }
}  // namespace

class PituneRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PituneRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pitune::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PituneRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PituneRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PituneRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pitune::run, {"pitune", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PituneRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pitune::run, {"pitune"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}

/**
 * @brief run refuses to start without the transmitter lock: it throws ahead of the start-up line, and main prints the
 *        reason.
 *
 * As root the stand-in for an active transmitter holds the lock; without root rights the lock file cannot be opened.
 * No board can generate a carrier of 1 Hz, so even a run without the lock would transmit nothing.
 */
TEST_F(PituneRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pitune::run, {"pitune", "--freq", "1"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
