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

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "piam.h"

namespace {
    using piam::AmParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, AmParameters& params) {
        auto argv{toArgv(arguments)};
        return piam::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PiamParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given; the file
 *        is sent once.
 */
TEST_F(PiamParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    AmParameters params;

    const ParseResult result{parseCommandLine({"piam", "--freq", "7.1e6", "--audio", "voice.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 7'100'000U);
    EXPECT_EQ(params.audioPath, "voice.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_FALSE(params.loop);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PiamParseArgsTest, TakesTheAudioFromStdin) {
    AmParameters params;

    const ParseResult result{parseCommandLine({"piam", "--freq", "7.1e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PiamParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    AmParameters params;

    const ParseResult result{parseCommandLine({"piam", "--freq", "7.1e6", "--audio", "voice.wav", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that is no number of
     *        hertz, with no audio source or with both, with audio that is no file and with a loop over stdin.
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
    AmParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PiamRefusedCommandLineTest, ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return piam::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PiamRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PiamRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"piam", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PiamRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"piam"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
