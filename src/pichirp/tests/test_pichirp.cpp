/**
 * @file test_pichirp.cpp
 * @brief Unit tests for the command line of the sinusoidal FM chirp transmitter.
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
#include "pichirp.h"

namespace {
    using pichirp::ChirpParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, ChirpParameters& params) {
        auto argv{toArgv(arguments)};
        return pichirp::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PichirpParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A complete command line is stored as given, with the cycle of the sweep in samples of the DMA rate and
 *        without a diagnostic.
 *
 * Half a second at the 200 kHz DMA rate is 100 000 samples.
 */
TEST_F(PichirpParseArgsTest, StoresTheSweepAndItsCycleInSamples) {
    ChirpParameters params;

    const ParseResult result{
        parseCommandLine({"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.bandwidth, 100'000.0F);
    EXPECT_FLOAT_EQ(params.sweepTime, 0.5F);
    EXPECT_EQ(params.periodSamples, 100'000);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief The cycle of the sweep is the whole number of samples nearest to the sweep time.
 *
 * 0.7 ms is 140 samples of the 200 kHz DMA rate. The single-precision number nearest to 0.0007 lies below it and
 * gives 139.999995 samples, which a cut to whole samples would turn into 139.
 */
TEST_F(PichirpParseArgsTest, RoundsTheCycleToTheNearestSample) {
    ChirpParameters params;

    const ParseResult result{
        parseCommandLine({"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.0007"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.periodSamples, 140);
}

/**
 * @brief A bandwidth just below the 200 kHz DMA rate is accepted without a diagnostic.
 */
TEST_F(PichirpParseArgsTest, AcceptsABandwidthBelowTheSampleRate) {
    ChirpParameters params;

    const ParseResult result{
        parseCommandLine({"pichirp", "--freq", "434e6", "--bandwidth", "199999", "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_FLOAT_EQ(params.bandwidth, 199'999.0F);
    EXPECT_TRUE(capturedStderr().empty());
}

namespace {
    struct SweepTimeTestCase {
        std::string_view name;
        std::string_view sweepTime;
        int expectedPeriodSamples{};
    };

    /**
     * @brief Render a SweepTimeTestCase as its name, the sweep time and the expected cycle for gtest listings and
     *        failure messages.
     */
    void PrintTo(const SweepTimeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sweepTime=" << testCase.sweepTime
            << ", expectedPeriodSamples=" << testCase.expectedPeriodSamples << "}";
    }

    /**
     * @brief Both ends of the range of a cycle: 100 and 1 000 000 000 samples, 0.5 ms and 5000 s at the 200 kHz
     *        DMA rate.
     */
    std::vector<SweepTimeTestCase> makeSweepTimeTestCases() {
        return {
            SweepTimeTestCase{.name = "ShortestCycle", .sweepTime = "0.0005", .expectedPeriodSamples = 100},
            SweepTimeTestCase{.name = "LongestCycle", .sweepTime = "5000", .expectedPeriodSamples = 1'000'000'000},
        };
    }
}  // namespace

class PichirpSweepTimeTest : public CapturedStreamsMixin<::testing::TestWithParam<SweepTimeTestCase>> {};

/**
 * @brief A sweep time at either end of the range is accepted and gives the cycle its number of samples.
 */
TEST_P(PichirpSweepTimeTest, AcceptsACycleAtTheEndsOfTheSampleRange) {
    const auto& testCase{GetParam()};
    ChirpParameters params;

    const ParseResult result{parseCommandLine(
        {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", std::string{testCase.sweepTime}},
        params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.periodSamples, testCase.expectedPeriodSamples);
}

INSTANTIATE_TEST_SUITE_P(Limits, PichirpSweepTimeTest, ::testing::ValuesIn(makeSweepTimeTestCases()),
                         [](const ::testing::TestParamInfo<SweepTimeTestCase>& info) {
                             return std::string{info.param.name};
                         });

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
     * @brief Command lines the transmitter cannot run: without one of its three options, with a frequency that carries
     *        a unit, with a bandwidth that is zero, negative or not a number, with a sweep time that is not a number,
     *        with a bandwidth that reaches the 200 kHz DMA rate, the limit of the transmitter for a peak deviation of
     *        half the bandwidth, and with a sweep time whose cycle lies outside 100 - 1 000 000 000 samples (80 and
     *        1 000 200 000 samples).
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name      = "MissingFrequency",
                                       .arguments = {"pichirp", "--bandwidth", "100000", "--sweep-time", "0.5"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "FrequencyWithAUnit",
                .arguments          = {"pichirp", "--freq", "434MHz", "--bandwidth", "100000", "--sweep-time", "0.5"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "MissingBandwidth",
                                       .arguments          = {"pichirp", "--freq", "434e6", "--sweep-time", "0.5"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{.name               = "MissingSweepTime",
                                       .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--sweep-time"},
            RefusedCommandLineTestCase{
                .name               = "ZeroBandwidth",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "0", "--sweep-time", "0.5"},
                .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "NegativeBandwidth",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth=-100000", "--sweep-time", "0.5"},
                .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "BandwidthThatIsNotANumber",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "nan", "--sweep-time", "0.5"},
                .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "BandwidthAtTheSampleRate",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "200000", "--sweep-time", "0.5"},
                .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "SweepTimeThatIsNotANumber",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "nan"},
                .expectedDiagnostic = "--sweep-time"},
            RefusedCommandLineTestCase{
                .name               = "SweepTimeBelowTheShortestCycle",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.0004"},
                .expectedDiagnostic = "--sweep-time"},
            RefusedCommandLineTestCase{
                .name               = "SweepTimeAboveTheLongestCycle",
                .arguments          = {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "5001"},
                .expectedDiagnostic = "--sweep-time"},
        };
    }
}  // namespace

class PichirpRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PichirpRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    ChirpParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PichirpRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pichirp::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PichirpRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PichirpRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pichirp", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PichirpRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pichirp"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
