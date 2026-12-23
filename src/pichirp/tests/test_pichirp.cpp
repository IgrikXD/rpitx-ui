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
#include "pichirp.h"

class PichirpParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A complete command line is stored as given, with the cycle of the sweep in samples of the DMA rate and
 *        without a diagnostic.
 *
 * Half a second at the 200 kHz DMA rate is 100 000 samples.
 */
TEST_F(PichirpParseArgsTest, StoresTheSweepAndItsCycleInSamples) {
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs, {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.bandwidth, 100'000.0F);
    EXPECT_FLOAT_EQ(params.sweepTime, 0.5F);
    EXPECT_EQ(params.periodSamples, 100'000);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PichirpParseArgsTest, StoresTheCrystalError) {
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs,
        {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5", "--ppm", "-12.5"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --ppm the parameters hold no crystal error, so that the one stored for the board applies.
 */
TEST_F(PichirpParseArgsTest, StoresNoCrystalErrorWithoutPpm) {
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs, {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief The cycle of the sweep is the whole number of samples nearest to the sweep time.
 *
 * 0.7 ms is 140 samples of the 200 kHz DMA rate. The single-precision number nearest to 0.0007 lies below it and
 * gives 139.999995 samples, which a cut to whole samples would turn into 139.
 */
TEST_F(PichirpParseArgsTest, RoundsTheCycleToTheNearestSample) {
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs, {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.0007"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.periodSamples, 140);
}

/**
 * @brief A bandwidth just below the 200 kHz DMA rate is accepted without a diagnostic.
 */
TEST_F(PichirpParseArgsTest, AcceptsABandwidthBelowTheSampleRate) {
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs, {"pichirp", "--freq", "434e6", "--bandwidth", "199999", "--sweep-time", "0.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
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
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pichirp::parseArgs,
        {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", std::string{testCase.sweepTime}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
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
     * @brief Command lines the transmitter cannot run: without one of its three required options, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with a bandwidth that is zero,
     *        negative or not a number, with a sweep time that is not a number, with a bandwidth that reaches the
     *        200 kHz DMA rate, the limit of the transmitter for a peak deviation of half the bandwidth, and with a
     *        sweep time whose cycle lies outside 100 - 1 000 000 000 samples (80 and 1 000 200 000 samples).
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
            RefusedCommandLineTestCase{
                .name = "CrystalErrorBeyondTheCorrectedRange",
                .arguments =
                    {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorInHexadecimal",
                .arguments =
                    {"pichirp", "--freq", "434e6", "--bandwidth", "100000", "--sweep-time", "0.5", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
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
    pichirp::ChirpParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pichirp::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PichirpRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PichirpRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PichirpRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pichirp::run, {"pichirp", "--help"})};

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
    const int status{runCommandLine(pichirp::run, {"pichirp"})};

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
TEST_F(PichirpRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(
        runCommandLine(pichirp::run, {"pichirp", "--freq", "1", "--bandwidth", "100000", "--sweep-time", "0.5"}),
        std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
