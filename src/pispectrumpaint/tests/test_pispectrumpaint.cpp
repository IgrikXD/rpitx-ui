/**
 * @file test_pispectrumpaint.cpp
 * @brief Unit tests for the command line of the spectrum painting transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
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
#include "pispectrumpaint.h"

class PispectrumpaintParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency, the bandwidth and the picture path of a command line are stored as given,
 *        without a diagnostic: stdin is not read.
 */
TEST_F(PispectrumpaintParseArgsTest, StoresTheFrequencyTheBandwidthAndThePicturePath) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pispectrumpaint::parseArgs,
                         {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--image", "picture.pgm"},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.bandwidth, 100'000.0F);
    EXPECT_EQ(params.imagePath, "picture.pgm");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PispectrumpaintParseArgsTest, StoresTheCrystalError) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pispectrumpaint::parseArgs,
        {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--image", "picture.pgm", "--ppm", "-12.5"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --sample-rate and --loop the picture is painted once at 10000 pixels a second; without --ppm the
 *        crystal error stored for the board applies.
 */
TEST_F(PispectrumpaintParseArgsTest, DefaultsToASinglePictureAtTenThousandPixelsASecond) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pispectrumpaint::parseArgs,
                         {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--image", "picture.pgm"},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 10'000);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the picture path.
 */
TEST_F(PispectrumpaintParseArgsTest, TakesThePictureFromStdin) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pispectrumpaint::parseArgs,
                         {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--stdin"},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the picture of a file to be painted again and again.
 */
TEST_F(PispectrumpaintParseArgsTest, StoresTheLoopRequestForAPictureFile) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pispectrumpaint::parseArgs,
        {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--image", "picture.pgm", "--loop"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The sample rate is read as a decimal number: a leading zero does not make it an octal one.
 *
 * 020000 as an octal number would be 8192, a sample rate the transmitter has as well.
 */
TEST_F(PispectrumpaintParseArgsTest, StoresTheSampleRateAsADecimalNumber) {
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pispectrumpaint::parseArgs,
                                                          {"pispectrumpaint",
                                                           "--freq",
                                                           "434e6",
                                                           "--bandwidth",
                                                           "100000",
                                                           "--sample-rate",
                                                           "020000",
                                                           "--image",
                                                           "picture.pgm"},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 20'000);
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
     * @brief Command lines the transmitter cannot run: without the frequency or the bandwidth, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with no picture source or with
     *        both, with a picture that is no regular file and with a loop over stdin.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name               = "MissingFrequency",
                .arguments          = {"pispectrumpaint", "--bandwidth", "100000", "--image", "picture.pgm"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name      = "FrequencyWithAUnit",
                .arguments = {"pispectrumpaint", "--freq", "434MHz", "--bandwidth", "100000", "--image", "picture.pgm"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorBeyondTheCorrectedRange",
                                       .arguments          = {"pispectrumpaint",
                                                              "--freq",
                                                              "434e6",
                                                              "--bandwidth",
                                                              "100000",
                                                              "--image",
                                                              "picture.pgm",
                                                              "--ppm",
                                                              "200.5"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorInHexadecimal",
                                       .arguments          = {"pispectrumpaint",
                                                              "--freq",
                                                              "434e6",
                                                              "--bandwidth",
                                                              "100000",
                                                              "--image",
                                                              "picture.pgm",
                                                              "--ppm",
                                                              "0x10"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name      = "MissingBandwidth",
                                       .arguments = {"pispectrumpaint", "--freq", "434e6", "--image", "picture.pgm"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{.name      = "NoPictureSource",
                                       .arguments = {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "FileAndStdin",
                                       .arguments          = {"pispectrumpaint",
                                                              "--freq",
                                                              "434e6",
                                                              "--bandwidth",
                                                              "100000",
                                                              "--image",
                                                              "picture.pgm",
                                                              "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{
                .name      = "PictureThatIsADevice",
                .arguments = {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--image", "/dev/null"},
                .expectedDiagnostic = "--image"},
            RefusedCommandLineTestCase{
                .name      = "LoopOverStdin",
                .arguments = {"pispectrumpaint", "--freq", "434e6", "--bandwidth", "100000", "--stdin", "--loop"},
                .expectedDiagnostic = "--loop"},
        };
    }
}  // namespace

class PispectrumpaintRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PispectrumpaintRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pispectrumpaint::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PispectrumpaintRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SampleRateTestCase {
        std::string_view name;
        std::string_view sampleRate;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a SampleRateTestCase as its name, the sample rate and the expected outcome for gtest listings
     *        and failure messages.
     */
    void PrintTo(const SampleRateTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {sampleRate=" << testCase.sampleRate
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 1000 - 250000 Hz range of the transmitter, the sample rates just outside it and one
     *        that is not a whole number of hertz.
     */
    std::vector<SampleRateTestCase> makeSampleRateTestCases() {
        return {
            SampleRateTestCase{.name = "Minimum", .sampleRate = "1000", .expectedAccepted = true},
            SampleRateTestCase{.name = "Maximum", .sampleRate = "250000", .expectedAccepted = true},
            SampleRateTestCase{.name = "BelowTheMinimum", .sampleRate = "999", .expectedAccepted = false},
            SampleRateTestCase{.name = "AboveTheMaximum", .sampleRate = "250001", .expectedAccepted = false},
            SampleRateTestCase{.name = "Fractional", .sampleRate = "10000.5", .expectedAccepted = false},
        };
    }
}  // namespace

class PispectrumpaintSampleRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SampleRateTestCase>> {};

/**
 * @brief A whole sample rate of 1000 - 250000 Hz is accepted; any other is refused with a diagnostic that names
 *        --sample-rate.
 */
TEST_P(PispectrumpaintSampleRateTest, AcceptsOnlyTheSampleRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pispectrumpaint::parseArgs,
                                                          {"pispectrumpaint",
                                                           "--freq",
                                                           "434e6",
                                                           "--bandwidth",
                                                           "100000",
                                                           "--sample-rate",
                                                           std::string{testCase.sampleRate},
                                                           "--image",
                                                           "picture.pgm"},
                                                          params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--sample-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PispectrumpaintSampleRateTest, ::testing::ValuesIn(makeSampleRateTestCases()),
                         [](const ::testing::TestParamInfo<SampleRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct BandwidthTestCase {
        std::string_view name;
        std::string_view frequency;
        std::string_view bandwidth;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a BandwidthTestCase as its name, the carrier frequency, the bandwidth and the expected outcome
     *        for gtest listings and failure messages.
     */
    void PrintTo(const BandwidthTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {frequency=" << testCase.frequency
            << ", bandwidth=" << testCase.bandwidth << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief The widest band of 2 MHz and one a hertz wider, a bandwidth of zero, and bands whose lower edge lies
     *        a hertz above 0 Hz and on it: the band spans the carrier frequency +- half the bandwidth.
     */
    std::vector<BandwidthTestCase> makeBandwidthTestCases() {
        return {
            BandwidthTestCase{
                .name = "WidestBand", .frequency = "434e6", .bandwidth = "2000000", .expectedAccepted = true},
            BandwidthTestCase{
                .name = "AboveTheWidestBand", .frequency = "434e6", .bandwidth = "2000001", .expectedAccepted = false},
            BandwidthTestCase{
                .name = "ZeroBandwidth", .frequency = "434e6", .bandwidth = "0", .expectedAccepted = false},
            BandwidthTestCase{.name             = "LowerEdgeAboveZeroHertz",
                              .frequency        = "50001",
                              .bandwidth        = "100000",
                              .expectedAccepted = true},
            BandwidthTestCase{
                .name = "LowerEdgeOnZeroHertz", .frequency = "50000", .bandwidth = "100000", .expectedAccepted = false},
        };
    }
}  // namespace

class PispectrumpaintBandwidthTest : public CapturedStreamsMixin<::testing::TestWithParam<BandwidthTestCase>> {};

/**
 * @brief A band of up to 2 MHz that stays above 0 Hz is accepted; any other is refused with a diagnostic that
 *        names --bandwidth.
 */
TEST_P(PispectrumpaintBandwidthTest, AcceptsOnlyABandTheTransmitterCanPaint) {
    const auto& testCase{GetParam()};
    pispectrumpaint::SpectrumPaintParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pispectrumpaint::parseArgs,
                                                          {"pispectrumpaint",
                                                           "--freq",
                                                           std::string{testCase.frequency},
                                                           "--bandwidth",
                                                           std::string{testCase.bandwidth},
                                                           "--image",
                                                           "picture.pgm"},
                                                          params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--bandwidth") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PispectrumpaintBandwidthTest, ::testing::ValuesIn(makeBandwidthTestCases()),
                         [](const ::testing::TestParamInfo<BandwidthTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PispectrumpaintRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PispectrumpaintRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pispectrumpaint::run, {"pispectrumpaint", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PispectrumpaintRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pispectrumpaint::run, {"pispectrumpaint"})};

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
TEST_F(PispectrumpaintRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pispectrumpaint::run,
                                {"pispectrumpaint", "--freq", "1", "--bandwidth", "1", "--image", "picture.pgm"}),
                 std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
