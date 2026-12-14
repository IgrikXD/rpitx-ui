/**
 * @file test_pinfm.cpp
 * @brief Unit tests for the command line and the deviation modes of the narrow-band FM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pinfm.h"

namespace {
    using pinfm::modeName;
    using pinfm::NfmMode;
    using pinfm::NfmParameters;
    using pinfm::peakDeviationFor;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, NfmParameters& params) {
        auto argv{toArgv(arguments)};
        return pinfm::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PinfmParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PinfmParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    NfmParameters params;

    const ParseResult result{parseCommandLine({"pinfm", "--freq", "145.5e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 145'500'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --mode and --loop the audio is sent once in the wide mode.
 */
TEST_F(PinfmParseArgsTest, DefaultsToASingleTransmissionInTheWideMode) {
    NfmParameters params;

    const ParseResult result{parseCommandLine({"pinfm", "--freq", "145.5e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, NfmMode::Wide);
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PinfmParseArgsTest, TakesTheAudioFromStdin) {
    NfmParameters params;

    const ParseResult result{parseCommandLine({"pinfm", "--freq", "145.5e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PinfmParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    NfmParameters params;

    const ParseResult result{
        parseCommandLine({"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The --mode value is read in either case of its letters.
 */
TEST_F(PinfmParseArgsTest, ReadsTheModeInEitherCaseOfItsLetters) {
    NfmParameters params;

    const ParseResult result{
        parseCommandLine({"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--mode", "NARROW"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, NfmMode::Narrow);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit, with no
     *        audio source or with both, with audio that is no regular file, with a loop over stdin and with a mode the
     *        transmitter does not have.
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
                .expectedDiagnostic = "--mode"},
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
    NfmParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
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
        NfmMode expectedMode{};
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
                            .expectedMode          = NfmMode::Narrow,
                            .expectedPeakDeviation = 2'500.0F,
                            .expectedModeName      = "narrow"},
            NfmModeTestCase{.name                  = "Wide",
                            .modeValue             = "wide",
                            .expectedMode          = NfmMode::Wide,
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
    NfmParameters params;

    const ParseResult result{parseCommandLine(
        {"pinfm", "--freq", "145.5e6", "--audio", "voice.wav", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A mode deviates the carrier by the peak deviation of its channel spacing.
 */
TEST_P(PinfmModeTest, GivesTheModeItsPeakDeviation) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(peakDeviationFor(testCase.expectedMode), testCase.expectedPeakDeviation);
}

/**
 * @brief A mode is named by its --mode value.
 */
TEST_P(PinfmModeTest, NamesTheModeByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{modeName(testCase.expectedMode)}, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PinfmModeTest, ::testing::ValuesIn(makeNfmModeTestCases()),
                         [](const ::testing::TestParamInfo<NfmModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pinfm::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PinfmRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PinfmRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pinfm", "--help"})};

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
    const int status{runCommandLine({"pinfm"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
