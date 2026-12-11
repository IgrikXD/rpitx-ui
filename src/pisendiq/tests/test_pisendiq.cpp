/**
 * @file test_pisendiq.cpp
 * @brief Unit tests for the command line of the IQ transmitter.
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
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "libsndfile_audio_source.h"
#include "pisendiq.h"

namespace {
    using pisendiq::SendIqParameters;
    using rpitx::audio::RawSampleFormat;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, SendIqParameters& params) {
        auto argv{toArgv(arguments)};
        return pisendiq::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PisendiqParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the IQ file of a command line are stored as given.
 */
TEST_F(PisendiqParseArgsTest, StoresTheFrequencyAndTheIqPath) {
    SendIqParameters params;

    const ParseResult result{parseCommandLine({"pisendiq", "--freq", "434e6", "--iq", "capture.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.iqPath, "capture.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --format, --gain and --loop a sound file is sent once as it is.
 */
TEST_F(PisendiqParseArgsTest, DefaultsToASoundFileSentOnceWithoutGain) {
    SendIqParameters params;

    const ParseResult result{parseCommandLine({"pisendiq", "--freq", "434e6", "--iq", "capture.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.format->name, "wav");
    EXPECT_DOUBLE_EQ(params.gain, 0.0);
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the path of the IQ file.
 */
TEST_F(PisendiqParseArgsTest, TakesTheSamplesFromStdin) {
    SendIqParameters params;

    const ParseResult result{parseCommandLine({"pisendiq", "--freq", "434e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the IQ file to be sent again and again.
 */
TEST_F(PisendiqParseArgsTest, StoresTheLoopRequestForAnIqFile) {
    SendIqParameters params;

    const ParseResult result{
        parseCommandLine({"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The sample rate of raw samples is read as a decimal number: a leading zero does not make it an octal
 *        one.
 */
TEST_F(PisendiqParseArgsTest, StoresTheSampleRateOfRawSamplesAsADecimalNumber) {
    SendIqParameters params;

    const ParseResult result{parseCommandLine(
        {"pisendiq", "--freq", "434e6", "--iq", "capture.iq", "--format", "s16", "--sample-rate", "048000"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 48'000);
}

/**
 * @brief A gain below 0 dB, an attenuation, is stored with its sign.
 */
TEST_F(PisendiqParseArgsTest, StoresAnAttenuationAsANegativeGain) {
    SendIqParameters params;

    const ParseResult result{
        parseCommandLine({"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--gain", "-6.5"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.gain, -6.5);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit,
     *        with no input or with both, with an input that is no file, with a loop over stdin, with a format
     *        outside the format table, with raw samples whose rate is not stated and with a rate stated for a
     *        sound file, whose header carries it.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pisendiq", "--iq", "capture.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pisendiq", "--freq", "434MHz", "--iq", "capture.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name = "NoInput", .arguments = {"pisendiq", "--freq", "434e6"}, .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "InputThatIsADevice",
                                       .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "/dev/null"},
                                       .expectedDiagnostic = "--iq"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pisendiq", "--freq", "434e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{
                .name               = "FormatOutsideTheFormatTable",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.iq", "--format", "s8"},
                .expectedDiagnostic = "--format"},
            RefusedCommandLineTestCase{
                .name               = "RawSamplesWithoutTheirSampleRate",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.iq", "--format", "u8"},
                .expectedDiagnostic = "--sample-rate"},
            RefusedCommandLineTestCase{
                .name               = "SampleRateOfASoundFile",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--sample-rate", "48000"},
                .expectedDiagnostic = "--sample-rate"},
        };
    }
}  // namespace

class PisendiqRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PisendiqRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    SendIqParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PisendiqRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct IqFormatTestCase {
        std::string_view name;
        std::vector<std::string> formatArguments;
        std::string_view expectedFormatName;
        std::optional<RawSampleFormat> expectedRawSampleFormat;
        float expectedZeroOffset{};
    };

    /**
     * @brief Render an IqFormatTestCase as its name and the expected format for gtest listings and failure
     *        messages.
     */
    void PrintTo(const IqFormatTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {expectedFormatName=" << testCase.expectedFormatName
            << ", rawSamples=" << testCase.expectedRawSampleFormat.has_value()
            << ", expectedZeroOffset=" << testCase.expectedZeroOffset << "}";
    }

    /**
     * @brief The five --format values, and one of them in upper case; a format of raw samples comes with their
     *        sample rate.
     *
     * Unsigned 8-bit IQ samples are 0 .. 255 around a zero of 127.5. Decoded as 8-bit audio they are taken
     * around 128 and divided by 128, which puts every value half a step, 0.5 / 128, too low.
     */
    std::vector<IqFormatTestCase> makeIqFormatTestCases() {
        return {
            IqFormatTestCase{.name                    = "SoundFile",
                             .formatArguments         = {"--format", "wav"},
                             .expectedFormatName      = "wav",
                             .expectedRawSampleFormat = std::nullopt,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Unsigned8",
                             .formatArguments         = {"--format", "u8", "--sample-rate", "48000"},
                             .expectedFormatName      = "u8",
                             .expectedRawSampleFormat = RawSampleFormat::Unsigned8,
                             .expectedZeroOffset      = 0.00390625F},
            IqFormatTestCase{.name                    = "Signed16",
                             .formatArguments         = {"--format", "s16", "--sample-rate", "48000"},
                             .expectedFormatName      = "s16",
                             .expectedRawSampleFormat = RawSampleFormat::Signed16,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Float32",
                             .formatArguments         = {"--format", "f32", "--sample-rate", "48000"},
                             .expectedFormatName      = "f32",
                             .expectedRawSampleFormat = RawSampleFormat::Float32,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Float64",
                             .formatArguments         = {"--format", "f64", "--sample-rate", "48000"},
                             .expectedFormatName      = "f64",
                             .expectedRawSampleFormat = RawSampleFormat::Float64,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "UpperCase",
                             .formatArguments         = {"--format", "S16", "--sample-rate", "48000"},
                             .expectedFormatName      = "s16",
                             .expectedRawSampleFormat = RawSampleFormat::Signed16,
                             .expectedZeroOffset      = 0.0F},
        };
    }
}  // namespace

class PisendiqFormatTest : public ::testing::TestWithParam<IqFormatTestCase> {};

/**
 * @brief Every --format value selects its format of the format table, whatever the case of its letters: the
 *        encoding of the raw samples and the correction of their zero.
 */
TEST_P(PisendiqFormatTest, SelectsTheFormatOfTheFormatTable) {
    const auto& testCase{GetParam()};
    std::vector<std::string> arguments{"pisendiq", "--freq", "434e6", "--iq", "capture.iq"};
    arguments.insert(arguments.end(), testCase.formatArguments.begin(), testCase.formatArguments.end());
    SendIqParameters params;

    const ParseResult result{parseCommandLine(arguments, params)};

    ASSERT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.format->name, testCase.expectedFormatName);
    EXPECT_EQ(params.format->rawSampleFormat, testCase.expectedRawSampleFormat);
    EXPECT_FLOAT_EQ(params.format->zeroOffset, testCase.expectedZeroOffset);
}

INSTANTIATE_TEST_SUITE_P(FormatTable, PisendiqFormatTest, ::testing::ValuesIn(makeIqFormatTestCases()),
                         [](const ::testing::TestParamInfo<IqFormatTestCase>& info) {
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
     * @brief Both ends of the 8000 - 3200000 Hz range of the transmitter and the sample rates just outside it.
     */
    std::vector<SampleRateTestCase> makeSampleRateTestCases() {
        return {
            SampleRateTestCase{.name = "Minimum", .sampleRate = "8000", .expectedAccepted = true},
            SampleRateTestCase{.name = "Maximum", .sampleRate = "3200000", .expectedAccepted = true},
            SampleRateTestCase{.name = "BelowTheMinimum", .sampleRate = "7999", .expectedAccepted = false},
            SampleRateTestCase{.name = "AboveTheMaximum", .sampleRate = "3200001", .expectedAccepted = false},
        };
    }
}  // namespace

class PisendiqSampleRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SampleRateTestCase>> {};

/**
 * @brief A sample rate of 8000 - 3200000 Hz is accepted for raw samples; one outside is refused with a
 *        diagnostic that names --sample-rate.
 */
TEST_P(PisendiqSampleRateTest, AcceptsOnlyTheSampleRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    SendIqParameters params;

    const ParseResult result{parseCommandLine({"pisendiq",
                                               "--freq",
                                               "434e6",
                                               "--iq",
                                               "capture.iq",
                                               "--format",
                                               "s16",
                                               "--sample-rate",
                                               std::string{testCase.sampleRate}},
                                              params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--sample-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(SampleRateRange, PisendiqSampleRateTest, ::testing::ValuesIn(makeSampleRateTestCases()),
                         [](const ::testing::TestParamInfo<SampleRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct GainTestCase {
        std::string_view name;
        std::string_view gain;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a GainTestCase as its name, the gain and the expected outcome for gtest listings and failure
     *        messages.
     */
    void PrintTo(const GainTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {gain=" << testCase.gain
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the -100 .. 100 dB range of the transmitter, the gains just outside it and the two
     *        values of a number that are no gain at all.
     */
    std::vector<GainTestCase> makeGainTestCases() {
        return {
            GainTestCase{.name = "LargestAttenuation", .gain = "-100", .expectedAccepted = true},
            GainTestCase{.name = "LargestGain", .gain = "100", .expectedAccepted = true},
            GainTestCase{.name = "BelowTheLargestAttenuation", .gain = "-100.1", .expectedAccepted = false},
            GainTestCase{.name = "AboveTheLargestGain", .gain = "100.1", .expectedAccepted = false},
            GainTestCase{.name = "Infinite", .gain = "inf", .expectedAccepted = false},
            GainTestCase{.name = "NotANumber", .gain = "nan", .expectedAccepted = false},
        };
    }
}  // namespace

class PisendiqGainTest : public CapturedStreamsMixin<::testing::TestWithParam<GainTestCase>> {};

/**
 * @brief A gain within 100 dB of 0 dB is accepted; any other is refused with a diagnostic that names --gain.
 */
TEST_P(PisendiqGainTest, AcceptsOnlyTheGainRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    SendIqParameters params;

    const ParseResult result{parseCommandLine(
        {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--gain", std::string{testCase.gain}}, params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--gain") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(GainRange, PisendiqGainTest, ::testing::ValuesIn(makeGainTestCases()),
                         [](const ::testing::TestParamInfo<GainTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pisendiq::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PisendiqRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PisendiqRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pisendiq", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PisendiqRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pisendiq"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
