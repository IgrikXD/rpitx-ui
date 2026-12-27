/**
 * @file test_pirfgen.cpp
 * @brief Unit tests for the command line and the modes of the wideband RF generator transmitter.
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
#include "pirfgen.h"
#include "rfgen_processor.h"

class PirfgenParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the bandwidth of a command line are stored as given, without a diagnostic.
 */
TEST_F(PirfgenParseArgsTest, StoresTheFrequencyAndTheBandwidth) {
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pirfgen::parseArgs, {"pirfgen", "--freq", "434e6", "--bandwidth", "100000"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.bandwidth, 100'000.0F);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PirfgenParseArgsTest, StoresTheCrystalError) {
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirfgen::parseArgs, {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode and --sample-rate noise is generated at 500000 samples a second, with no number of tones;
 *        without --ppm the crystal error stored for the board applies.
 */
TEST_F(PirfgenParseArgsTest, DefaultsToNoiseAtFiveHundredThousandSamplesASecond) {
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pirfgen::parseArgs, {"pirfgen", "--freq", "434e6", "--bandwidth", "100000"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, RfGenMode::Noise);
    EXPECT_EQ(params.sampleRate, 500'000);
    EXPECT_FALSE(params.toneCount.has_value());
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief The sample rate and the number of tones are read as decimal numbers: a leading zero does not make them
 *        octal ones.
 */
TEST_F(PirfgenParseArgsTest, StoresTheSampleRateAndTheNumberOfTonesAsDecimalNumbers) {
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pirfgen::parseArgs,
                                                          {"pirfgen",
                                                           "--freq",
                                                           "434e6",
                                                           "--bandwidth",
                                                           "100000",
                                                           "--sample-rate",
                                                           "0250000",
                                                           "--mode",
                                                           "multitone",
                                                           "--tone-count",
                                                           "010"},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 250'000);
    EXPECT_EQ(params.toneCount, 10);
}

/**
 * @brief The --mode value is read in either case of its letters.
 */
TEST_F(PirfgenParseArgsTest, ReadsTheModeInEitherCaseOfItsLetters) {
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirfgen::parseArgs, {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--mode", "SWEEP"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, RfGenMode::Sweep);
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
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with a bandwidth or a sample rate
     *        of zero, with a sample rate that is not a whole number, with a mode it does not have, with a tone comb
     *        whose number of tones is not given and with a number of tones for a mode without a comb.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pirfgen", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pirfgen", "--freq", "434MHz", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingBandwidth",
                                       .arguments          = {"pirfgen", "--freq", "434e6"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{.name               = "ZeroBandwidth",
                                       .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "0"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "ZeroSampleRate",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--sample-rate", "0"},
                .expectedDiagnostic = "--sample-rate"},
            RefusedCommandLineTestCase{
                .name      = "FractionalSampleRate",
                .arguments = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--sample-rate", "500000.5"},
                .expectedDiagnostic = "--sample-rate"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--mode", "chirp"},
                .expectedDiagnostic = "--mode"},
            RefusedCommandLineTestCase{
                .name               = "ToneCombWithoutItsNumberOfTones",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--mode", "multitone"},
                .expectedDiagnostic = "--tone-count"},
            RefusedCommandLineTestCase{
                .name = "NumberOfTonesForASweep",
                .arguments =
                    {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--mode", "sweep", "--tone-count", "8"},
                .expectedDiagnostic = "--tone-count"},
            RefusedCommandLineTestCase{
                .name               = "NumberOfTonesForNoise",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--tone-count", "8"},
                .expectedDiagnostic = "--tone-count"},
        };
    }
}  // namespace

class PirfgenRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PirfgenRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pirfgen::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PirfgenRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RfGenModeTestCase {
        std::string_view name;
        std::vector<std::string> modeArguments;
        RfGenMode expectedMode{};
        std::string_view expectedModeName;
    };

    /**
     * @brief Render an RfGenModeTestCase as its name and the expected mode name for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RfGenModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The three --mode values, the tone comb with its number of tones.
     */
    std::vector<RfGenModeTestCase> makeRfGenModeTestCases() {
        return {
            RfGenModeTestCase{.name             = "Noise",
                              .modeArguments    = {"--mode", "noise"},
                              .expectedMode     = RfGenMode::Noise,
                              .expectedModeName = "noise"},
            RfGenModeTestCase{.name             = "Sweep",
                              .modeArguments    = {"--mode", "sweep"},
                              .expectedMode     = RfGenMode::Sweep,
                              .expectedModeName = "sweep"},
            RfGenModeTestCase{.name             = "Multitone",
                              .modeArguments    = {"--mode", "multitone", "--tone-count", "8"},
                              .expectedMode     = RfGenMode::Multitone,
                              .expectedModeName = "multitone"},
        };
    }
}  // namespace

class PirfgenModeTest : public ::testing::TestWithParam<RfGenModeTestCase> {};

/**
 * @brief Every --mode value selects its mode.
 */
TEST_P(PirfgenModeTest, SelectsTheModeOfTheValue) {
    const auto& testCase{GetParam()};
    std::vector<std::string> arguments{"pirfgen", "--freq", "434e6", "--bandwidth", "100000"};
    arguments.insert(arguments.end(), testCase.modeArguments.begin(), testCase.modeArguments.end());
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pirfgen::parseArgs, arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A mode is named by its --mode value.
 */
TEST_P(PirfgenModeTest, NamesTheModeByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{pirfgen::modeName(testCase.expectedMode)}, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PirfgenModeTest, ::testing::ValuesIn(makeRfGenModeTestCases()),
                         [](const ::testing::TestParamInfo<RfGenModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct BandwidthTestCase {
        std::string_view name;
        std::string_view bandwidth;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a BandwidthTestCase as its name, the bandwidth and the expected outcome for gtest listings
     *        and failure messages.
     */
    void PrintTo(const BandwidthTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {bandwidth=" << testCase.bandwidth
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief The 1 Hz minimum, the bandwidth just below it and bandwidths around a sample rate of 500000 Hz: the
     *        offsets reach half the bandwidth to either side of the carrier and have to stay below half the sample
     *        rate.
     */
    std::vector<BandwidthTestCase> makeBandwidthTestCases() {
        return {
            BandwidthTestCase{.name = "Minimum", .bandwidth = "1", .expectedAccepted = true},
            BandwidthTestCase{.name = "BelowTheMinimum", .bandwidth = "0.999", .expectedAccepted = false},
            BandwidthTestCase{.name = "BelowTheSampleRate", .bandwidth = "499999", .expectedAccepted = true},
            BandwidthTestCase{.name = "TheSampleRate", .bandwidth = "500000", .expectedAccepted = false},
        };
    }
}  // namespace

class PirfgenBandwidthTest : public CapturedStreamsMixin<::testing::TestWithParam<BandwidthTestCase>> {};

/**
 * @brief A bandwidth from 1 Hz to below the sample rate is accepted; any other is refused with a diagnostic that
 *        names --bandwidth.
 */
TEST_P(PirfgenBandwidthTest, AcceptsOnlyABandwidthFromOneHertzToBelowTheSampleRate) {
    const auto& testCase{GetParam()};
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirfgen::parseArgs,
        {"pirfgen", "--freq", "434e6", "--bandwidth", std::string{testCase.bandwidth}, "--sample-rate", "500000"},
        params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--bandwidth") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PirfgenBandwidthTest, ::testing::ValuesIn(makeBandwidthTestCases()),
                         [](const ::testing::TestParamInfo<BandwidthTestCase>& info) {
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
     * @brief Both ends of the 10000 - 500000 Hz range of the transmitter and the sample rates just outside it.
     */
    std::vector<SampleRateTestCase> makeSampleRateTestCases() {
        return {
            SampleRateTestCase{.name = "Minimum", .sampleRate = "10000", .expectedAccepted = true},
            SampleRateTestCase{.name = "Maximum", .sampleRate = "500000", .expectedAccepted = true},
            SampleRateTestCase{.name = "BelowTheMinimum", .sampleRate = "9999", .expectedAccepted = false},
            SampleRateTestCase{.name = "AboveTheMaximum", .sampleRate = "500001", .expectedAccepted = false},
        };
    }
}  // namespace

class PirfgenSampleRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SampleRateTestCase>> {};

/**
 * @brief A sample rate of 10000 - 500000 Hz is accepted; any other is refused with a diagnostic that names
 *        --sample-rate.
 */
TEST_P(PirfgenSampleRateTest, AcceptsOnlyTheSampleRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirfgen::parseArgs,
        {"pirfgen", "--freq", "434e6", "--bandwidth", "5000", "--sample-rate", std::string{testCase.sampleRate}},
        params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--sample-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PirfgenSampleRateTest, ::testing::ValuesIn(makeSampleRateTestCases()),
                         [](const ::testing::TestParamInfo<SampleRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ToneCountTestCase {
        std::string_view name;
        std::string_view toneCount;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a ToneCountTestCase as its name, the number of tones and the expected outcome for gtest
     *        listings and failure messages.
     */
    void PrintTo(const ToneCountTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {toneCount=" << testCase.toneCount
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 2 - 1024 tones of a comb, the numbers just outside them and one that is not a whole
     *        number.
     */
    std::vector<ToneCountTestCase> makeToneCountTestCases() {
        return {
            ToneCountTestCase{.name = "Minimum", .toneCount = "2", .expectedAccepted = true},
            ToneCountTestCase{.name = "Maximum", .toneCount = "1024", .expectedAccepted = true},
            ToneCountTestCase{.name = "BelowTheMinimum", .toneCount = "1", .expectedAccepted = false},
            ToneCountTestCase{.name = "AboveTheMaximum", .toneCount = "1025", .expectedAccepted = false},
            ToneCountTestCase{.name = "Fractional", .toneCount = "8.5", .expectedAccepted = false},
        };
    }
}  // namespace

class PirfgenToneCountTest : public CapturedStreamsMixin<::testing::TestWithParam<ToneCountTestCase>> {};

/**
 * @brief A comb of a whole number of 2 - 1024 tones is accepted; any other number of tones is refused with a
 *        diagnostic that names --tone-count.
 */
TEST_P(PirfgenToneCountTest, AcceptsOnlyTheToneCountsOfAComb) {
    const auto& testCase{GetParam()};
    pirfgen::RfGenParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pirfgen::parseArgs,
                                                          {"pirfgen",
                                                           "--freq",
                                                           "434e6",
                                                           "--bandwidth",
                                                           "100000",
                                                           "--mode",
                                                           "multitone",
                                                           "--tone-count",
                                                           std::string{testCase.toneCount}},
                                                          params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--tone-count") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PirfgenToneCountTest, ::testing::ValuesIn(makeToneCountTestCases()),
                         [](const ::testing::TestParamInfo<ToneCountTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PirfgenRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PirfgenRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pirfgen::run, {"pirfgen", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PirfgenRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pirfgen::run, {"pirfgen"})};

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
TEST_F(PirfgenRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pirfgen::run, {"pirfgen", "--freq", "1", "--bandwidth", "100000"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
