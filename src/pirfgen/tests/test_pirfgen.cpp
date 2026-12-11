/**
 * @file test_pirfgen.cpp
 * @brief Unit tests for the command line and the modes of the wideband RF generator.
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
#include "pirfgen.h"
#include "rfgen_processor.h"

namespace {
    using pirfgen::modeName;
    using pirfgen::RfGenParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, RfGenParameters& params) {
        auto argv{toArgv(arguments)};
        return pirfgen::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PirfgenParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the bandwidth of a command line are stored as given.
 */
TEST_F(PirfgenParseArgsTest, StoresTheFrequencyAndTheBandwidth) {
    RfGenParameters params;

    const ParseResult result{parseCommandLine({"pirfgen", "--freq", "434e6", "--bandwidth", "100000"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.bandwidth, 100'000.0F);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --mode and --sample-rate noise is generated at 500000 samples a second, with no number of
 *        tones.
 */
TEST_F(PirfgenParseArgsTest, DefaultsToNoiseAtFiveHundredThousandSamplesASecond) {
    RfGenParameters params;

    const ParseResult result{parseCommandLine({"pirfgen", "--freq", "434e6", "--bandwidth", "100000"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, RfGenMode::Noise);
    EXPECT_EQ(params.sampleRate, 500'000);
    EXPECT_FALSE(params.toneCount.has_value());
}

/**
 * @brief The sample rate and the number of tones are read as decimal numbers: a leading zero does not make them
 *        octal ones.
 */
TEST_F(PirfgenParseArgsTest, StoresTheSampleRateAndTheNumberOfTonesAsDecimalNumbers) {
    RfGenParameters params;

    const ParseResult result{parseCommandLine({"pirfgen",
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

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 250'000);
    EXPECT_EQ(params.toneCount, 10);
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
     * @brief Command lines the generator cannot run: without the frequency or the bandwidth, with a frequency
     *        that carries a unit, with a band or a sample rate of nothing, with a mode it does not have, with a
     *        tone comb whose number of tones is not given and with a number of tones for a mode without a comb.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pirfgen", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pirfgen", "--freq", "434MHz", "--bandwidth", "100000"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "MissingBandwidth",
                                       .arguments          = {"pirfgen", "--freq", "434e6"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{.name               = "NoBand",
                                       .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "0"},
                                       .expectedDiagnostic = "--bandwidth"},
            RefusedCommandLineTestCase{
                .name               = "NoSampleRate",
                .arguments          = {"pirfgen", "--freq", "434e6", "--bandwidth", "100000", "--sample-rate", "0"},
                .expectedDiagnostic = "--sample-rate"},
            RefusedCommandLineTestCase{
                .name               = "ModeTheGeneratorDoesNotHave",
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
 * @brief A command line the generator cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PirfgenRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    RfGenParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PirfgenRefusedCommandLineTest,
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
     * @brief The three --mode values, the tone comb with its number of tones, and one of them in upper case.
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
            RfGenModeTestCase{.name             = "UpperCase",
                              .modeArguments    = {"--mode", "SWEEP"},
                              .expectedMode     = RfGenMode::Sweep,
                              .expectedModeName = "sweep"},
        };
    }
}  // namespace

class PirfgenModeTest : public ::testing::TestWithParam<RfGenModeTestCase> {};

/**
 * @brief Every --mode value selects its mode, whatever the case of its letters.
 */
TEST_P(PirfgenModeTest, SelectsTheModeOfTheValue) {
    const auto& testCase{GetParam()};
    std::vector<std::string> arguments{"pirfgen", "--freq", "434e6", "--bandwidth", "100000"};
    arguments.insert(arguments.end(), testCase.modeArguments.begin(), testCase.modeArguments.end());
    RfGenParameters params;

    const ParseResult result{parseCommandLine(arguments, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A mode is named by its --mode value.
 */
TEST_P(PirfgenModeTest, NamesTheModeByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{modeName(testCase.expectedMode)}, testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(Modes, PirfgenModeTest, ::testing::ValuesIn(makeRfGenModeTestCases()),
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
     * @brief Bandwidths around a sample rate of 500000 Hz: the offsets reach half the bandwidth to either side of
     *        the carrier and have to stay below half the sample rate.
     */
    std::vector<BandwidthTestCase> makeBandwidthTestCases() {
        return {
            BandwidthTestCase{.name = "BelowTheSampleRate", .bandwidth = "499999", .expectedAccepted = true},
            BandwidthTestCase{.name = "TheSampleRate", .bandwidth = "500000", .expectedAccepted = false},
            BandwidthTestCase{.name = "AboveTheSampleRate", .bandwidth = "500001", .expectedAccepted = false},
        };
    }
}  // namespace

class PirfgenBandwidthTest : public CapturedStreamsMixin<::testing::TestWithParam<BandwidthTestCase>> {};

/**
 * @brief A bandwidth below the sample rate is accepted; one that reaches it is refused with a diagnostic that
 *        names --bandwidth.
 */
TEST_P(PirfgenBandwidthTest, AcceptsOnlyABandwidthBelowTheSampleRate) {
    const auto& testCase{GetParam()};
    RfGenParameters params;

    const ParseResult result{parseCommandLine(
        {"pirfgen", "--freq", "434e6", "--bandwidth", std::string{testCase.bandwidth}, "--sample-rate", "500000"},
        params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--bandwidth") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Bandwidths, PirfgenBandwidthTest, ::testing::ValuesIn(makeBandwidthTestCases()),
                         [](const ::testing::TestParamInfo<BandwidthTestCase>& info) {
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
     * @brief Both ends of the 2 - 1024 tones of a comb and the numbers just outside them.
     */
    std::vector<ToneCountTestCase> makeToneCountTestCases() {
        return {
            ToneCountTestCase{.name = "Minimum", .toneCount = "2", .expectedAccepted = true},
            ToneCountTestCase{.name = "Maximum", .toneCount = "1024", .expectedAccepted = true},
            ToneCountTestCase{.name = "BelowTheMinimum", .toneCount = "1", .expectedAccepted = false},
            ToneCountTestCase{.name = "AboveTheMaximum", .toneCount = "1025", .expectedAccepted = false},
        };
    }
}  // namespace

class PirfgenToneCountTest : public CapturedStreamsMixin<::testing::TestWithParam<ToneCountTestCase>> {};

/**
 * @brief A comb of 2 - 1024 tones is accepted; any other number of tones is refused with a diagnostic that
 *        names --tone-count.
 */
TEST_P(PirfgenToneCountTest, AcceptsOnlyTheToneCountsOfAComb) {
    const auto& testCase{GetParam()};
    RfGenParameters params;

    const ParseResult result{parseCommandLine({"pirfgen",
                                               "--freq",
                                               "434e6",
                                               "--bandwidth",
                                               "100000",
                                               "--mode",
                                               "multitone",
                                               "--tone-count",
                                               std::string{testCase.toneCount}},
                                              params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--tone-count") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(ToneCounts, PirfgenToneCountTest, ::testing::ValuesIn(makeToneCountTestCases()),
                         [](const ::testing::TestParamInfo<ToneCountTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pirfgen::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PirfgenRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PirfgenRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pirfgen", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PirfgenRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pirfgen"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
