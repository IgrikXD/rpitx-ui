/**
 * @file test_piam.cpp
 * @brief Unit tests for the command line of the AM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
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
#include "piam.h"

class PiamParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: the file is sent once and stdin is not read.
 */
TEST_F(PiamParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piam::parseArgs, {"piam", "--freq", "7.1e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 7'100'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_FALSE(params.loop);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PiamParseArgsTest, StoresTheCrystalError) {
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        piam::parseArgs, {"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --ppm the parameters hold no crystal error, so that the one stored for the board applies.
 */
TEST_F(PiamParseArgsTest, StoresNoCrystalErrorWithoutPpm) {
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piam::parseArgs, {"piam", "--freq", "7.1e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PiamParseArgsTest, TakesTheAudioFromStdin) {
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piam::parseArgs, {"piam", "--freq", "7.1e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PiamParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piam::parseArgs, {"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit, with a
     *        crystal error beyond 200 ppm or in hexadecimal, with no audio source or with both, with audio that is no
     *        regular file and with a loop over stdin.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"piam", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"piam", "--freq", "7.1MHz", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "NoAudioSource", .arguments = {"piam", "--freq", "7.1e6"}, .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "AudioThatIsADevice",
                                       .arguments          = {"piam", "--freq", "7.1e6", "--audio", "/dev/null"},
                                       .expectedDiagnostic = "--audio"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"piam", "--freq", "7.1e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
        };
    }
}  // namespace

class PiamRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PiamRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    piam::AmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(piam::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PiamRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PiamRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PiamRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(piam::run, {"piam", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PiamRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(piam::run, {"piam"})};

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
TEST_F(PiamRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(piam::run, {"piam", "--freq", "1", "--audio", "voice.wav"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
