/**
 * @file test_piook.cpp
 * @brief Unit tests for the command line of the on-off keying (OOK) transmitter and for the layout of a keying sequence
 *        on the 10 us grid of its DMA chain.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "piook.h"

namespace {
    using piook::KeyingInterval;
    using piook::KeyingRun;
    using piook::keyingRuns;
    using piook::MessageType;
    using piook::OokParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, OokParameters& params) {
        auto argv{toArgv(arguments)};
        return piook::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }

    /**
     * @brief Carrier on for the samples.
     */
    constexpr bool PULSE{true};

    /**
     * @brief Carrier off for the samples.
     */
    constexpr bool GAP{false};

    /**
     * @brief Sequence of count intervals of duration microseconds each, pulses and gaps in turn from a pulse on.
     */
    std::vector<KeyingInterval> alternatingSequence(std::size_t count, double duration) {
        std::vector<KeyingInterval> sequence;
        sequence.reserve(count);
        for (std::size_t index{0}; index < count; ++index) {
            sequence.push_back({.carrierOn = index % 2 == 0, .duration = duration});
        }
        return sequence;
    }
}  // namespace

class PiookParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A message of symbols is stored with its symbol time, its repeat count and its pause, without a
 *        diagnostic, and its keying sequence has one interval per symbol.
 */
TEST_F(PiookParseArgsTest, StoresAMessageOfSymbols) {
    OokParameters params;

    const ParseResult result{parseCommandLine({"piook",
                                               "--freq",
                                               "433.92e6",
                                               "--message",
                                               "1010 1100",
                                               "--symbol-time",
                                               "350",
                                               "--repeat",
                                               "3",
                                               "--pause",
                                               "10000"},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 433'920'000U);
    EXPECT_EQ(params.type, MessageType::Symbols);
    EXPECT_EQ(params.message, "1010 1100");
    EXPECT_DOUBLE_EQ(params.symbolTime, 350.0);
    EXPECT_EQ(params.repeat, 3U);
    EXPECT_DOUBLE_EQ(params.pause, 10'000.0);
    EXPECT_EQ(params.sequence.size(), 8U);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A message of timings, the type named in either case of its letters, is stored with one interval per
 *        duration.
 */
TEST_F(PiookParseArgsTest, StoresAMessageOfTimings) {
    OokParameters params;

    const ParseResult result{
        parseCommandLine({"piook", "--freq", "433.92e6", "--message", "350,-1050,350", "--type", "TIMINGS"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.type, MessageType::Timings);
    EXPECT_EQ(params.sequence.size(), 3U);
}

/**
 * @brief Without --type, --repeat and --pause the message is one of symbols, sent once without a pause.
 */
TEST_F(PiookParseArgsTest, DefaultsToOneTransmissionOfSymbols) {
    OokParameters params;

    const ParseResult result{
        parseCommandLine({"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.type, MessageType::Symbols);
    EXPECT_EQ(params.repeat, 1U);
    EXPECT_DOUBLE_EQ(params.pause, 0.0);
}

/**
 * @brief A symbol time and a pause of exactly one sample of the 10 us grid are accepted.
 */
TEST_F(PiookParseArgsTest, AcceptsASymbolTimeAndAPauseOfOneSample) {
    OokParameters params;

    const ParseResult result{parseCommandLine(
        {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "10", "--pause", "10"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.symbolTime, 10.0);
    EXPECT_DOUBLE_EQ(params.pause, 10.0);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Pulses and gaps of exactly one sample of the 10 us grid are accepted in a message of timings.
 */
TEST_F(PiookParseArgsTest, AcceptsTimingsOfOneSample) {
    OokParameters params;

    const ParseResult result{
        parseCommandLine({"piook", "--freq", "433.92e6", "--message", "10 10 10", "--type", "timings"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(capturedStderr().empty());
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
     * @brief Command lines the transmitter cannot run: without the frequency or the message, with a frequency that
     *        carries a unit, with an unknown type, with a symbol time that is not a number, with a symbol time, a pause
     *        or a pulse below the 10 us grid, with a pause below zero, with a repeat count that is no whole decimal
     *        number from 1 on, with a symbol time where the type has none or without one where it needs it, and with a
     *        message outside its notation or without a pulse.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"piook", "--message", "101", "--symbol-time", "350"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "FrequencyWithAUnit",
                .arguments          = {"piook", "--freq", "433.92MHz", "--message", "101", "--symbol-time", "350"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "MissingMessage",
                                       .arguments          = {"piook", "--freq", "433.92e6", "--symbol-time", "350"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name               = "SymbolsWithoutASymbolTime",
                                       .arguments          = {"piook", "--freq", "433.92e6", "--message", "101"},
                                       .expectedDiagnostic = "--symbol-time"},
            RefusedCommandLineTestCase{
                .name               = "SymbolTimeBelowTheGrid",
                .arguments          = {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "9.9"},
                .expectedDiagnostic = "--symbol-time"},
            RefusedCommandLineTestCase{
                .name               = "SymbolTimeThatIsNotANumber",
                .arguments          = {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "short"},
                .expectedDiagnostic = "--symbol-time"},
            RefusedCommandLineTestCase{.name               = "SymbolTimeWithTimings",
                                       .arguments          = {"piook",
                                                              "--freq",
                                                              "433.92e6",
                                                              "--message",
                                                              "350 1050",
                                                              "--type",
                                                              "timings",
                                                              "--symbol-time",
                                                              "350"},
                                       .expectedDiagnostic = "--symbol-time"},
            RefusedCommandLineTestCase{
                .name = "PauseBelowTheGrid",
                .arguments =
                    {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--pause", "5"},
                .expectedDiagnostic = "--pause"},
            RefusedCommandLineTestCase{
                .name      = "PauseBelowZero",
                .arguments = {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--pause=-10"},
                .expectedDiagnostic = "--pause"},
            RefusedCommandLineTestCase{
                .name = "RepeatCountOfZero",
                .arguments =
                    {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--repeat", "0"},
                .expectedDiagnostic = "--repeat"},
            RefusedCommandLineTestCase{
                .name = "HexadecimalRepeatCount",
                .arguments =
                    {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--repeat", "0x10"},
                .expectedDiagnostic = "--repeat"},
            RefusedCommandLineTestCase{
                .name = "FractionalRepeatCount",
                .arguments =
                    {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--repeat", "2.5"},
                .expectedDiagnostic = "--repeat"},
            RefusedCommandLineTestCase{
                .name               = "SymbolsWithAnotherCharacter",
                .arguments          = {"piook", "--freq", "433.92e6", "--message", "1021", "--symbol-time", "350"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "SymbolsWithoutAPulse",
                .arguments          = {"piook", "--freq", "433.92e6", "--message", "000", "--symbol-time", "350"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "PulseBelowTheGrid",
                .arguments          = {"piook", "--freq", "433.92e6", "--message", "5 350", "--type", "timings"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name = "UnknownType",
                .arguments =
                    {"piook", "--freq", "433.92e6", "--message", "101", "--symbol-time", "350", "--type", "pulses"},
                .expectedDiagnostic = "--type"},
        };
    }
}  // namespace

class PiookRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PiookRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    OokParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PiookRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Run of the DMA chain in a comparable form: carrier on or off, number of 10 us samples.
     */
    using Run = std::pair<bool, uint32_t>;

    /**
     * @brief Runs of a transmission in a comparable form.
     */
    std::vector<Run> comparable(const std::vector<KeyingRun>& runs) {
        std::vector<Run> result;
        result.reserve(runs.size());
        for (const KeyingRun& run: runs) {
            result.emplace_back(run.carrierOn, run.samples);
        }
        return result;
    }

    struct KeyingRunsTestCase {
        std::string_view name;
        std::vector<KeyingInterval> sequence;
        uint32_t repeat{};
        double pause{};
        std::vector<Run> expectedRuns;
    };

    /**
     * @brief Render a KeyingRunsTestCase as its name, its repeat count and its pause for gtest listings and
     *        failure messages.
     */
    void PrintTo(const KeyingRunsTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {repeat=" << testCase.repeat << ", pause=" << testCase.pause << "}";
    }

    /**
     * @brief Sequences laid out on the grid of 10 us samples.
     *
     * Pulses and gaps of 14 us end at 14, 28, 42 and 56 us; the grid steps nearest to these edges are 1, 3, 4 and
     * 6, so the runs are 1, 2, 1 and 2 samples long, where a rounding of every duration by itself would give 1
     * sample each. A gap of 4 us between two pulses of 500 us moves no edge to another step. A pulse of 200 ms
     * has 20 000 samples, more than the 16 383 of one run: the DMA channels count the bytes of a transfer in 16
     * bits, and the 65 535 bytes hold 16 383 samples of 4 bytes. Between two repetitions the gap that ends the
     * sequence and the pause make one run.
     */
    std::vector<KeyingRunsTestCase> makeKeyingRunsTestCases() {
        return {
            KeyingRunsTestCase{.name         = "DurationsOnTheGrid",
                               .sequence     = {{.carrierOn = PULSE, .duration = 500.0},
                                                {.carrierOn = GAP, .duration = 1'000.0},
                                                {.carrierOn = PULSE, .duration = 250.0}},
                               .repeat       = 1,
                               .pause        = 0.0,
                               .expectedRuns = {{PULSE, 50}, {GAP, 100}, {PULSE, 25}}},
            KeyingRunsTestCase{.name         = "EqualNeighboursJoin",
                               .sequence     = {{.carrierOn = PULSE, .duration = 500.0},
                                                {.carrierOn = PULSE, .duration = 500.0},
                                                {.carrierOn = GAP, .duration = 500.0},
                                                {.carrierOn = GAP, .duration = 500.0}},
                               .repeat       = 1,
                               .pause        = 0.0,
                               .expectedRuns = {{PULSE, 100}, {GAP, 100}}},
            KeyingRunsTestCase{.name         = "EdgesAtTheNearestStepOfTheWholeTimeLine",
                               .sequence     = {{.carrierOn = PULSE, .duration = 14.0},
                                                {.carrierOn = GAP, .duration = 14.0},
                                                {.carrierOn = PULSE, .duration = 14.0},
                                                {.carrierOn = GAP, .duration = 14.0}},
                               .repeat       = 1,
                               .pause        = 0.0,
                               .expectedRuns = {{PULSE, 1}, {GAP, 2}, {PULSE, 1}, {GAP, 2}}},
            KeyingRunsTestCase{.name         = "GapThatMovesNoEdge",
                               .sequence     = {{.carrierOn = PULSE, .duration = 500.0},
                                                {.carrierOn = GAP, .duration = 4.0},
                                                {.carrierOn = PULSE, .duration = 500.0}},
                               .repeat       = 1,
                               .pause        = 0.0,
                               .expectedRuns = {{PULSE, 100}}},
            KeyingRunsTestCase{.name         = "PulseLongerThanARun",
                               .sequence     = {{.carrierOn = PULSE, .duration = 200'000.0}},
                               .repeat       = 1,
                               .pause        = 0.0,
                               .expectedRuns = {{PULSE, 16'383}, {PULSE, 3'617}}},
            KeyingRunsTestCase{
                .name         = "RepetitionsWithoutAPause",
                .sequence     = {{.carrierOn = PULSE, .duration = 500.0}, {.carrierOn = GAP, .duration = 500.0}},
                .repeat       = 3,
                .pause        = 0.0,
                .expectedRuns = {{PULSE, 50}, {GAP, 50}, {PULSE, 50}, {GAP, 50}, {PULSE, 50}, {GAP, 50}}},
            KeyingRunsTestCase{
                .name         = "PauseBetweenTheRepetitionsOnly",
                .sequence     = {{.carrierOn = PULSE, .duration = 500.0}, {.carrierOn = GAP, .duration = 500.0}},
                .repeat       = 2,
                .pause        = 1'000.0,
                .expectedRuns = {{PULSE, 50}, {GAP, 150}, {PULSE, 50}, {GAP, 50}}},
        };
    }
}  // namespace

class PiookKeyingRunsTest : public ::testing::TestWithParam<KeyingRunsTestCase> {};

/**
 * @brief The sequence, its repetitions and the pauses between them become runs of 10 us samples whose edges lie
 *        at the grid steps nearest to their places.
 */
TEST_P(PiookKeyingRunsTest, LaysTheTransmissionOutOnTheGrid) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(comparable(keyingRuns(testCase.sequence, testCase.repeat, testCase.pause)), testCase.expectedRuns);
}

INSTANTIATE_TEST_SUITE_P(Sequences, PiookKeyingRunsTest, ::testing::ValuesIn(makeKeyingRunsTestCases()),
                         [](const ::testing::TestParamInfo<KeyingRunsTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Runs of the DMA chain.
     */
    constexpr std::size_t CHAIN_RUNS{16'384};

    /**
     * @brief Most samples of one run.
     */
    constexpr uint32_t RUN_SAMPLES{16'383};

    /**
     * @brief Step of the grid, the time of one sample, in microseconds.
     */
    constexpr double GRID_STEP_US{10.0};
}  // namespace

/**
 * @brief A transmission of as many pulses and gaps as the DMA chain has runs, 16 384, is laid out.
 */
TEST(PiookKeyingRunsLimitTest, AcceptsAsManyRunsAsTheChainHolds) {
    const auto runs{keyingRuns(alternatingSequence(CHAIN_RUNS, GRID_STEP_US), 1, 0.0)};

    EXPECT_EQ(runs.size(), CHAIN_RUNS);
}

/**
 * @brief A transmission with one pulse or gap more than the DMA chain has runs is refused.
 */
TEST(PiookKeyingRunsLimitTest, RefusesMoreRunsThanTheChainHolds) {
    const auto sequence{alternatingSequence(CHAIN_RUNS + 1, GRID_STEP_US)};

    EXPECT_THROW({ [[maybe_unused]] const auto runs{keyingRuns(sequence, 1, 0.0)}; }, std::runtime_error);
}

/**
 * @brief One pulse as long as the whole DMA chain fills every run to its limit.
 *
 * 16 384 runs of 16 383 samples of 10 us are 2 684 190 720 us.
 */
TEST(PiookKeyingRunsLimitTest, AcceptsAPulseAsLongAsTheChain) {
    constexpr double chainTime{2'684'190'720.0};
    const std::vector<KeyingInterval> sequence{{.carrierOn = PULSE, .duration = chainTime}};

    const auto runs{keyingRuns(sequence, 1, 0.0)};

    EXPECT_EQ(runs.size(), CHAIN_RUNS);
    EXPECT_TRUE(
        std::ranges::all_of(runs, [](const KeyingRun& run) { return run.carrierOn && run.samples == RUN_SAMPLES; }));
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return piook::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PiookRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PiookRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"piook", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PiookRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"piook"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
