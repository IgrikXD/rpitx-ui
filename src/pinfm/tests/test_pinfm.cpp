/**
 * @file test_pinfm.cpp
 * @brief Unit tests for the command line and the deviation modes of the narrow-band FM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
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
#include "cli_value_table.h"
#include "command_line.h"
#include "pinfm.h"

class PinfmParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PinfmParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 145'500'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PinfmParseArgsTest, StoresTheCrystalError) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode and --loop the audio is sent once in the wide mode; without --ppm the crystal error stored for
 *        the board applies.
 */
TEST_F(PinfmParseArgsTest, DefaultsToASingleTransmissionInTheWideMode) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pinfm::NfmMode::Wide);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PinfmParseArgsTest, TakesTheAudioFromStdin) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PinfmParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The --mode value is read in either case of its letters.
 */
TEST_F(PinfmParseArgsTest, ReadsTheModeInEitherCaseOfItsLetters) {
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pinfm::parseArgs, {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--mode", "NARROW"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pinfm::NfmMode::Narrow);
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
     *        regular file, with a loop over stdin and with a mode the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pinfm", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pinfm", "--freq", "145.5MHz", "--audio", "voice.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "NoAudioSource", .arguments = {"pinfm", "--freq", "145.5e6"}, .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "AudioThatIsADevice",
                                       .arguments          = {"pinfm", "--freq", "145.5e6", "--audio", "/dev/null"},
                                       .expectedDiagnostic = "--audio"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pinfm", "--freq", "145.5e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--mode", "medium"},
                .expectedDiagnostic = "--mode: medium not in {narrow,wide}"},
        };
    }
}  // namespace

class PinfmRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PinfmRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pinfm::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PinfmRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct NfmModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pinfm::NfmMode expectedMode{};
        float expectedPeakDeviation{};
        std::string_view expectedModeName;
    };

    /**
     * @brief Render an NfmModeTestCase as its name, the --mode value, the expected peak deviation and the expected
     *        mode name for gtest listings and failure messages.
     */
    void PrintTo(const NfmModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedPeakDeviation=" << testCase.expectedPeakDeviation
            << ", expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The two --mode values with the peak deviation of their channel spacing, 2.5 kHz in 12.5 kHz channels
     *        and 5 kHz in 25 kHz channels.
     */
    std::vector<NfmModeTestCase> makeNfmModeTestCases() {
        return {
            NfmModeTestCase{.name                  = "Narrow",
                            .modeValue             = "narrow",
                            .expectedMode          = pinfm::NfmMode::Narrow,
                            .expectedPeakDeviation = 2'500.0F,
                            .expectedModeName      = "narrow"},
            NfmModeTestCase{.name                  = "Wide",
                            .modeValue             = "wide",
                            .expectedMode          = pinfm::NfmMode::Wide,
                            .expectedPeakDeviation = 5'000.0F,
                            .expectedModeName      = "wide"},
        };
    }
}  // namespace

class PinfmModeTest : public ::testing::TestWithParam<NfmModeTestCase> {};

/**
 * @brief Every --mode value selects its mode.
 */
TEST_P(PinfmModeTest, SelectsTheModeOfTheValue) {
    const auto& testCase{GetParam()};
    pinfm::NfmParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pinfm::parseArgs,
        {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--mode", std::string{testCase.modeValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A mode deviates the carrier by the peak deviation of its channel spacing.
 */
TEST_P(PinfmModeTest, GivesTheModeItsPeakDeviation) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(rpitx::cli::rowOf(pinfm::NFM_MODES, testCase.expectedMode).peakDeviation,
                    testCase.expectedPeakDeviation);
}

/**
 * @brief A mode is named by its --mode value.
 */
TEST_P(PinfmModeTest, NamesTheModeByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(rpitx::cli::rowOf(pinfm::NFM_MODES, testCase.expectedMode).name, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PinfmModeTest, ::testing::ValuesIn(makeNfmModeTestCases()),
                         [](const ::testing::TestParamInfo<NfmModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PinfmRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PinfmRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pinfm::run, {"pinfm", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PinfmRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pinfm::run, {"pinfm"})};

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
TEST_F(PinfmRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pinfm::run, {"pinfm", "--freq", "1", "--audio", "voice.wav"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
