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

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "piopera.h"

namespace {
    using piopera::OperaMode;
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
 * @brief The carrier frequency and the callsign of a command line are stored as given, without a diagnostic.
 */
TEST_F(PioperaParseArgsTest, StoresTheFrequencyAndTheCallsign) {
    OperaParameters params;

    const ParseResult result{parseCommandLine({"piopera", "--freq", "434e6", "--callsign", "QA1ABC"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.callsign, "QA1ABC");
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
     * @brief Command lines the transmitter cannot run: without the frequency or the callsign, with a frequency that
     *        carries a unit, with a callsign the code cannot carry and with a mode the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"piopera", "--callsign", "Q0CAL"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"piopera", "--freq", "434MHz", "--callsign", "Q0CAL"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "MissingCallsign",
                                       .arguments          = {"piopera", "--freq", "434e6"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{.name               = "CallsignTheCodeCannotCarry",
                                       .arguments          = {"piopera", "--freq", "434e6", "--callsign", "Q0CALL"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", "op3"},
                .expectedDiagnostic = "--mode"},
        };
    }
}  // namespace

class PioperaRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PioperaRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    OperaParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PioperaRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct OperaModeTestCase {
        std::string_view name;
        std::string_view modeValue;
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
     * @brief The seven Opera modes and op4 in upper case: a symbol lasts 256 ms times the number of the mode
     *        (0.5 for Op05).
     */
    std::vector<OperaModeTestCase> makeOperaModeTestCases() {
        return {
            OperaModeTestCase{.name = "Op05", .modeValue = "op05", .expectedSymbolMs = 128},
            OperaModeTestCase{.name = "Op1", .modeValue = "op1", .expectedSymbolMs = 256},
            OperaModeTestCase{.name = "Op2", .modeValue = "op2", .expectedSymbolMs = 512},
            OperaModeTestCase{.name = "Op4", .modeValue = "op4", .expectedSymbolMs = 1'024},
            OperaModeTestCase{.name = "Op8", .modeValue = "op8", .expectedSymbolMs = 2'048},
            OperaModeTestCase{.name = "Op16", .modeValue = "op16", .expectedSymbolMs = 4'096},
            OperaModeTestCase{.name = "Op32", .modeValue = "op32", .expectedSymbolMs = 8'192},
            OperaModeTestCase{.name = "UpperCase", .modeValue = "OP4", .expectedSymbolMs = 1'024},
        };
    }
}  // namespace

class PioperaModeTest : public ::testing::TestWithParam<OperaModeTestCase> {};

/**
 * @brief Every --mode value, in either case of its letters, selects the symbol duration of its mode.
 */
TEST_P(PioperaModeTest, SelectsTheSymbolDurationOfTheMode) {
    const auto& testCase{GetParam()};
    OperaParameters params;

    const ParseResult result{parseCommandLine(
        {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->symbolMs, testCase.expectedSymbolMs);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PioperaModeTest, ::testing::ValuesIn(makeOperaModeTestCases()),
                         [](const ::testing::TestParamInfo<OperaModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A symbol lasts as many samples of the 1 kHz DMA rate as it has milliseconds.
 */
TEST(PioperaSamplesPerSymbolTest, GivesASymbolASampleForEveryMillisecond) {
    constexpr OperaMode mode{.name = "op2", .symbolMs = 512};

    EXPECT_EQ(samplesPerSymbol(mode), 512U);
}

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
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PioperaRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"piopera"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
