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

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "active_transmitter.h"
#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "command_line.h"
#include "pitune.h"

class PituneParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief --freq is stored as the carrier frequency in whole Hz, without a diagnostic.
 *
 * "434.5e6" is 434 500 000 Hz: the fraction in the mantissa tells the exact conversion from one that stops at
 * the decimal point (434) or drops the exponent.
 */
TEST_F(PituneParseArgsTest, StoresTheCarrierFrequency) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'500'000U);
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
 * @brief Without --ppm the parameters hold no crystal error, so that the one stored for the board applies.
 */
TEST_F(PituneParseArgsTest, StoresNoCrystalErrorWithoutPpm) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief A crystal error beyond 200 ppm is refused with a diagnostic that names the option, and the parameters hold
 *        none.
 */
TEST_F(PituneParseArgsTest, RefusesACrystalErrorBeyondTheCorrectedRange) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6", "--ppm", "200.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_EQ(params.crystalError, std::nullopt);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--ppm"), std::string_view::npos);
}

/**
 * @brief A hexadecimal crystal error is refused with a diagnostic that names the option, and the parameters hold none.
 */
TEST_F(PituneParseArgsTest, RefusesAHexadecimalCrystalError) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pitune::parseArgs, {"pitune", "--freq", "434.5e6", "--ppm", "0x10"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_EQ(params.crystalError, std::nullopt);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--ppm"), std::string_view::npos);
}

/**
 * @brief A command line without --freq is refused with a diagnostic that names the option.
 */
TEST_F(PituneParseArgsTest, RefusesAMissingFrequency) {
    pitune::TuneParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pitune::parseArgs, {"pitune"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--freq"), std::string_view::npos);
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
