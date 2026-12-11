/**
 * @file test_piopera.cpp
 * @brief Unit tests for the command line and the modes of the Opera beacon transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "piopera.h"

namespace {
    using piopera::OperaParameters;
    using piopera::samplesPerSymbol;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, OperaParameters& params) {
        auto argv{toArgv(arguments)};
        return piopera::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PioperaParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency, the callsign and the mode of a complete command line are stored as given.
 */
TEST_F(PioperaParseArgsTest, StoresFrequencyCallsignAndMode) {
    OperaParameters params;

    const ParseResult result{
        parseCommandLine({"piopera", "--freq", "434e6", "--callsign", "QA1ABC", "--mode", "op2"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.callsign, "QA1ABC");
    EXPECT_EQ(params.mode->name, "op2");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --mode the callsign is sent in the Op05 mode.
 */
TEST_F(PioperaParseArgsTest, DefaultsToTheOp05Mode) {
    OperaParameters params;

    const ParseResult result{parseCommandLine({"piopera", "--freq", "434e6", "--callsign", "Q0CAL"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->name, "op05");
}

/**
 * @brief The letters of the callsign are stored in upper case, the case they are sent in.
 */
TEST_F(PioperaParseArgsTest, StoresTheCallsignInUpperCase) {
    OperaParameters params;

    const ParseResult result{parseCommandLine({"piopera", "--freq", "434e6", "--callsign", "q0cal"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.callsign, "Q0CAL");
}

namespace {
    struct RefusedCommandLineTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view namedOption;
    };

    /**
     * @brief Render a RefusedCommandLineTestCase as its name and the option its diagnostic names for gtest
     *        listings and failure messages.
     */
    void PrintTo(const RefusedCommandLineTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {namedOption=" << testCase.namedOption << "}";
    }

    /**
     * @brief Command lines without a required option, with a frequency that carries a unit, with a callsign the
     *        code cannot carry and with a mode the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name = "NoFrequency", .arguments = {"piopera", "--callsign", "Q0CAL"}, .namedOption = "--freq"},
            RefusedCommandLineTestCase{.name        = "FrequencyWithAUnit",
                                       .arguments   = {"piopera", "--freq", "434MHz", "--callsign", "Q0CAL"},
                                       .namedOption = "--freq"},
            RefusedCommandLineTestCase{
                .name = "NoCallsign", .arguments = {"piopera", "--freq", "434e6"}, .namedOption = "--callsign"},
            RefusedCommandLineTestCase{.name        = "CallsignTheCodeCannotCarry",
                                       .arguments   = {"piopera", "--freq", "434e6", "--callsign", "Q0CALL"},
                                       .namedOption = "--callsign"},
            RefusedCommandLineTestCase{.name        = "EmptyCallsign",
                                       .arguments   = {"piopera", "--freq", "434e6", "--callsign", ""},
                                       .namedOption = "--callsign"},
            RefusedCommandLineTestCase{
                .name        = "ModeOutsideTheModeTable",
                .arguments   = {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", "op3"},
                .namedOption = "--mode"},
        };
    }
}  // namespace

class PioperaRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line that cannot be sent as written is refused with a diagnostic that names the option at
 *        fault.
 */
TEST_P(PioperaRefusedCommandLineTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    OperaParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.namedOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PioperaRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct OperaModeTestCase {
        std::string_view name;
        std::string_view mode;
        uint32_t expectedSymbolMs{};
    };

    /**
     * @brief Render an OperaModeTestCase as its name and the expected symbol duration for gtest listings and
     *        failure messages.
     */
    void PrintTo(const OperaModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedSymbolMs=" << testCase.expectedSymbolMs << "}";
    }

    /**
     * @brief The seven Opera modes, one of them written in upper case: a symbol lasts 256 ms times the number
     *        of the mode, half of that in Op05.
     */
    std::vector<OperaModeTestCase> makeOperaModeTestCases() {
        return {
            OperaModeTestCase{.name = "Op05", .mode = "op05", .expectedSymbolMs = 128},
            OperaModeTestCase{.name = "Op1", .mode = "op1", .expectedSymbolMs = 256},
            OperaModeTestCase{.name = "Op2", .mode = "op2", .expectedSymbolMs = 512},
            OperaModeTestCase{.name = "Op4", .mode = "op4", .expectedSymbolMs = 1'024},
            OperaModeTestCase{.name = "Op8", .mode = "op8", .expectedSymbolMs = 2'048},
            OperaModeTestCase{.name = "Op16", .mode = "op16", .expectedSymbolMs = 4'096},
            OperaModeTestCase{.name = "Op32", .mode = "op32", .expectedSymbolMs = 8'192},
            OperaModeTestCase{.name = "Op4InUpperCase", .mode = "OP4", .expectedSymbolMs = 1'024},
        };
    }
}  // namespace

class PioperaModeTest : public ::testing::TestWithParam<OperaModeTestCase> {};

/**
 * @brief Every --mode value, in either case of its letters, selects the symbol duration of its mode: as many
 *        samples of the 1 kHz DMA rate as the symbol has milliseconds.
 */
TEST_P(PioperaModeTest, SelectsTheSymbolDurationOfTheMode) {
    const auto& testCase{GetParam()};
    OperaParameters params;

    const ParseResult result{parseCommandLine(
        {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", std::string{testCase.mode}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->symbolMs, testCase.expectedSymbolMs);
    EXPECT_EQ(samplesPerSymbol(*params.mode), std::size_t{testCase.expectedSymbolMs});
}

INSTANTIATE_TEST_SUITE_P(ModeTable, PioperaModeTest, ::testing::ValuesIn(makeOperaModeTestCases()),
                         [](const ::testing::TestParamInfo<OperaModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return piopera::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PioperaRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PioperaRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"piopera", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PioperaRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"piopera"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
