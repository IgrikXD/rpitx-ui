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
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pichirp::run(static_cast<int>(argv.size()), argv.data());
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, the help follows it.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PichirpParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A complete command line is stored as given, with the cycle of the sweep in samples of the DMA rate.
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

namespace {
    struct MissingOptionTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view missingOption;
    };

    /**
     * @brief Render a MissingOptionTestCase as its name and the option left out for gtest listings and failure
     *        messages.
     */
    void PrintTo(const MissingOptionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {missingOption=" << testCase.missingOption << "}";
    }

    /**
     * @brief A complete command line with each of its three options left out in turn.
     */
    std::vector<MissingOptionTestCase> makeMissingOptionTestCases() {
        return {
            MissingOptionTestCase{.name          = "Frequency",
                                  .arguments     = {"pichirp", "--bandwidth", "100000", "--sweep-time", "0.5"},
                                  .missingOption = "--freq"},
            MissingOptionTestCase{.name          = "Bandwidth",
                                  .arguments     = {"pichirp", "--freq", "434e6", "--sweep-time", "0.5"},
                                  .missingOption = "--bandwidth"},
            MissingOptionTestCase{.name          = "SweepTime",
                                  .arguments     = {"pichirp", "--freq", "434e6", "--bandwidth", "100000"},
                                  .missingOption = "--sweep-time"},
        };
    }
}  // namespace

class PichirpMissingOptionTest : public CapturedStreamsMixin<::testing::TestWithParam<MissingOptionTestCase>> {};

/**
 * @brief Every option is required: a command line without one is refused with a diagnostic that names it.
 */
TEST_P(PichirpMissingOptionTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    ChirpParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.missingOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(RequiredOptions, PichirpMissingOptionTest, ::testing::ValuesIn(makeMissingOptionTestCases()),
                         [](const ::testing::TestParamInfo<MissingOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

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

INSTANTIATE_TEST_SUITE_P(CycleRange, PichirpSweepTimeTest, ::testing::ValuesIn(makeSweepTimeTestCases()),
                         [](const ::testing::TestParamInfo<SweepTimeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RefusedSweepTimeTestCase {
        std::string_view name;
        std::string_view sweepTime;
    };

    /**
     * @brief Render a RefusedSweepTimeTestCase as its name and the sweep time for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RefusedSweepTimeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sweepTime=" << testCase.sweepTime << "}";
    }

    /**
     * @brief Sweep times just outside the range of a cycle: 80 samples and 1 000 200 000 samples.
     */
    std::vector<RefusedSweepTimeTestCase> makeRefusedSweepTimeTestCases() {
        return {
            RefusedSweepTimeTestCase{.name = "BelowTheShortestCycle", .sweepTime = "0.0004"},
            RefusedSweepTimeTestCase{.name = "AboveTheLongestCycle", .sweepTime = "5001"},
        };
    }
}  // namespace

class PichirpSweepTimeRejectionTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedSweepTimeTestCase>> {
};

/**
 * @brief A sweep time whose cycle lies outside 100 - 1 000 000 000 samples is refused with a diagnostic that
 *        names --sweep-time.
 */
TEST_P(PichirpSweepTimeRejectionTest, RefusesACycleOutsideTheSampleRange) {
    const auto& testCase{GetParam()};
    ChirpParameters params;

    const ParseResult result{parseCommandLine(
        {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", std::string{testCase.sweepTime}},
        params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--sweep-time"), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(CycleRange, PichirpSweepTimeRejectionTest,
                         ::testing::ValuesIn(makeRefusedSweepTimeTestCases()),
                         [](const ::testing::TestParamInfo<RefusedSweepTimeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct BandwidthTestCase {
        std::string_view name;
        std::string_view bandwidth;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a BandwidthTestCase as its name, the bandwidth and the expected outcome for gtest listings and
     *        failure messages.
     */
    void PrintTo(const BandwidthTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {bandwidth=" << testCase.bandwidth
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Bandwidths just below, at and above the 200 kHz DMA rate.
     */
    std::vector<BandwidthTestCase> makeBandwidthTestCases() {
        return {
            BandwidthTestCase{.name = "BelowTheSampleRate", .bandwidth = "199999", .expectedAccepted = true},
            BandwidthTestCase{.name = "AtTheSampleRate", .bandwidth = "200000", .expectedAccepted = false},
            BandwidthTestCase{.name = "AboveTheSampleRate", .bandwidth = "250000", .expectedAccepted = false},
        };
    }
}  // namespace

class PichirpBandwidthTest : public CapturedStreamsMixin<::testing::TestWithParam<BandwidthTestCase>> {};

/**
 * @brief Only a bandwidth below the DMA rate is accepted; another one is refused with a diagnostic that names
 *        --bandwidth.
 *
 * The peak deviation is half the bandwidth, and samples at 200 kHz carry deviations below 100 kHz only.
 */
TEST_P(PichirpBandwidthTest, AcceptsOnlyABandwidthBelowTheSampleRate) {
    const auto& testCase{GetParam()};
    ChirpParameters params;

    const ParseResult result{parseCommandLine(
        {"pichirp", "--freq", "434e6", "--bandwidth", std::string{testCase.bandwidth}, "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--bandwidth") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(NyquistLimit, PichirpBandwidthTest, ::testing::ValuesIn(makeBandwidthTestCases()),
                         [](const ::testing::TestParamInfo<BandwidthTestCase>& info) {
                             return std::string{info.param.name};
                         });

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
 * The start-up line is printed right before the transmission is set up, so an empty stdout shows that the
 * refusal ended run ahead of it.
 */
TEST_F(PichirpRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pichirp"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
}
