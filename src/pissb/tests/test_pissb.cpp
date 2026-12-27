/**
 * @file test_pissb.cpp
 * @brief Unit tests for the command line and the sidebands of the SSB transmitter.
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
#include "pissb.h"
#include "ssb_processor.h"

class PissbParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PissbParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'200'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PissbParseArgsTest, StoresTheCrystalError) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --sideband and --loop the audio is sent once in the upper sideband; without --ppm the crystal error
 *        stored for the board applies.
 */
TEST_F(PissbParseArgsTest, DefaultsToASingleTransmissionInTheUpperSideband) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, SsbMode::USB);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PissbParseArgsTest, TakesTheAudioFromStdin) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PissbParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The --sideband value is read in either case of its letters.
 */
TEST_F(PissbParseArgsTest, ReadsTheSidebandInEitherCaseOfItsLetters) {
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pissb::parseArgs, {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--sideband", "LSB"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, SsbMode::LSB);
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
     *        regular file, with a loop over stdin and with a sideband the transmitter does not send.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pissb", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pissb", "--freq", "14.2MHz", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "NoAudioSource", .arguments = {"pissb", "--freq", "14.2e6"}, .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "AudioThatIsADevice",
                                       .arguments          = {"pissb", "--freq", "14.2e6", "--audio", "/dev/null"},
                                       .expectedDiagnostic = "--audio"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pissb", "--freq", "14.2e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{
                .name               = "UnknownSideband",
                .arguments          = {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--sideband", "dsb"},
                .expectedDiagnostic = "--sideband"},
        };
    }
}  // namespace

class PissbRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PissbRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pissb::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PissbRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SidebandTestCase {
        std::string_view name;
        std::string_view sidebandValue;
        SsbMode expectedMode{};
        std::string_view expectedModeName;
    };

    /**
     * @brief Render a SidebandTestCase as its name, the --sideband value and the expected name for gtest
     *        listings and failure messages.
     */
    void PrintTo(const SidebandTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sidebandValue=" << testCase.sidebandValue
            << ", expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The two --sideband values.
     */
    std::vector<SidebandTestCase> makeSidebandTestCases() {
        return {
            SidebandTestCase{
                .name = "Upper", .sidebandValue = "usb", .expectedMode = SsbMode::USB, .expectedModeName = "usb"},
            SidebandTestCase{
                .name = "Lower", .sidebandValue = "lsb", .expectedMode = SsbMode::LSB, .expectedModeName = "lsb"},
        };
    }
}  // namespace

class PissbSidebandTest : public ::testing::TestWithParam<SidebandTestCase> {};

/**
 * @brief Every --sideband value selects its sideband.
 */
TEST_P(PissbSidebandTest, SelectsTheSidebandOfTheValue) {
    const auto& testCase{GetParam()};
    pissb::PissbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pissb::parseArgs,
        {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--sideband", std::string{testCase.sidebandValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A sideband is named by its --sideband value.
 */
TEST_P(PissbSidebandTest, NamesTheSidebandByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{pissb::modeName(testCase.expectedMode)}, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PissbSidebandTest, ::testing::ValuesIn(makeSidebandTestCases()),
                         [](const ::testing::TestParamInfo<SidebandTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PissbRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PissbRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pissb::run, {"pissb", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PissbRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pissb::run, {"pissb"})};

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
TEST_F(PissbRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pissb::run, {"pissb", "--freq", "1", "--audio", "voice.wav"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
