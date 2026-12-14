/**
 * @file test_pissb.cpp
 * @brief Unit tests for the command line and the sidebands of the SSB transmitter.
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
#include "pissb.h"
#include "ssb_processor.h"

namespace {
    using pissb::modeName;
    using pissb::PissbParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, PissbParameters& params) {
        auto argv{toArgv(arguments)};
        return pissb::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PissbParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PissbParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    PissbParameters params;

    const ParseResult result{parseCommandLine({"pissb", "--freq", "14.2e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'200'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --sideband and --loop the audio is sent once in the upper sideband.
 */
TEST_F(PissbParseArgsTest, DefaultsToASingleTransmissionInTheUpperSideband) {
    PissbParameters params;

    const ParseResult result{parseCommandLine({"pissb", "--freq", "14.2e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, SsbMode::USB);
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PissbParseArgsTest, TakesTheAudioFromStdin) {
    PissbParameters params;

    const ParseResult result{parseCommandLine({"pissb", "--freq", "14.2e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PissbParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    PissbParameters params;

    const ParseResult result{parseCommandLine({"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The --sideband value is read in either case of its letters.
 */
TEST_F(PissbParseArgsTest, ReadsTheSidebandInEitherCaseOfItsLetters) {
    PissbParameters params;

    const ParseResult result{
        parseCommandLine({"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--sideband", "LSB"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit, with no
     *        audio source or with both, with audio that is no regular file, with a loop over stdin and with a sideband
     *        the transmitter does not send.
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
    PissbParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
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
    PissbParameters params;

    const ParseResult result{parseCommandLine(
        {"pissb", "--freq", "14.2e6", "--audio", "voice.wav", "--sideband", std::string{testCase.sidebandValue}},
        params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A sideband is named by its --sideband value.
 */
TEST_P(PissbSidebandTest, NamesTheSidebandByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{modeName(testCase.expectedMode)}, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PissbSidebandTest, ::testing::ValuesIn(makeSidebandTestCases()),
                         [](const ::testing::TestParamInfo<SidebandTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pissb::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PissbRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PissbRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pissb", "--help"})};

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
    const int status{runCommandLine({"pissb"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
