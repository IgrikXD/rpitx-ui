/**
 * @file test_pisendiq.cpp
 * @brief Unit tests for the command line of the IQ transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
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
#include "cli_value_table.h"
#include "command_line.h"
#include "libsndfile_audio_source.h"
#include "pisendiq.h"

class PisendiqParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the IQ file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PisendiqParseArgsTest, StoresTheFrequencyAndTheIqPath) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.iqPath, "capture.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PisendiqParseArgsTest, StoresTheCrystalError) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --format, --gain and --loop a sound file is sent once as it is; without --ppm the crystal error stored
 *        for the board applies.
 */
TEST_F(PisendiqParseArgsTest, DefaultsToASoundFileSentOnceWithoutGain) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.format, pisendiq::IqFormat::Wav);
    EXPECT_DOUBLE_EQ(params.gain, 0.0);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the IQ file.
 */
TEST_F(PisendiqParseArgsTest, TakesTheSamplesFromStdin) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the IQ file to be sent again and again.
 */
TEST_F(PisendiqParseArgsTest, StoresTheLoopRequestForAnIqFile) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The sample rate of raw samples is read as a decimal number: a leading zero does not make it an octal
 *        one.
 *
 * 0100000 as an octal number would be 32768, a sample rate the transmitter has as well.
 */
TEST_F(PisendiqParseArgsTest, StoresTheSampleRateOfRawSamplesAsADecimalNumber) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisendiq::parseArgs,
        {"pisendiq", "--freq", "434e6", "--iq", "capture.iq", "--format", "s16", "--sample-rate", "0100000"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.sampleRate, 100'000);
}

/**
 * @brief A gain below 0 dB, an attenuation, is stored with its sign.
 */
TEST_F(PisendiqParseArgsTest, StoresAnAttenuationAsANegativeGain) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--gain", "-6.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.gain, -6.5);
}

/**
 * @brief A gain written with a plus sign, as in +6 dB, is stored as the number behind it.
 */
TEST_F(PisendiqParseArgsTest, StoresAGainWithAPlusSign) {
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisendiq::parseArgs, {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--gain", "+6"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.gain, 6.0);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit, with a
     *        crystal error beyond 200 ppm or in hexadecimal, with no input or with both, with an input that is no
     *        regular file, with a loop over stdin, with a format outside the format table, with raw samples whose rate
     *        is not stated and with a rate stated for a sound file, whose header carries it.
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
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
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
                .name               = "UnknownFormat",
                .arguments          = {"pisendiq", "--freq", "434e6", "--iq", "capture.iq", "--format", "s8"},
                .expectedDiagnostic = "--format: s8 not in {wav,u8,s16,f32,f64}"},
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
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pisendiq::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PisendiqRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct IqFormatTestCase {
        std::string_view name;
        std::vector<std::string> formatArguments;
        pisendiq::IqFormat expectedFormat{};
        std::optional<rpitx::audio::RawSampleFormat> expectedRawSampleFormat;
        float expectedZeroOffset{};
    };

    /**
     * @brief Render an IqFormatTestCase as its name and the expected format for gtest listings and failure
     *        messages.
     */
    void PrintTo(const IqFormatTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name
            << " {expectedFormat=" << rpitx::cli::rowOf(pisendiq::IQ_FORMATS, testCase.expectedFormat).name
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
                             .expectedFormat          = pisendiq::IqFormat::Wav,
                             .expectedRawSampleFormat = std::nullopt,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Unsigned8",
                             .formatArguments         = {"--format", "u8", "--sample-rate", "48000"},
                             .expectedFormat          = pisendiq::IqFormat::Unsigned8,
                             .expectedRawSampleFormat = rpitx::audio::RawSampleFormat::Unsigned8,
                             .expectedZeroOffset      = 0.00390625F},
            IqFormatTestCase{.name                    = "Signed16",
                             .formatArguments         = {"--format", "s16", "--sample-rate", "48000"},
                             .expectedFormat          = pisendiq::IqFormat::Signed16,
                             .expectedRawSampleFormat = rpitx::audio::RawSampleFormat::Signed16,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Float32",
                             .formatArguments         = {"--format", "f32", "--sample-rate", "48000"},
                             .expectedFormat          = pisendiq::IqFormat::Float32,
                             .expectedRawSampleFormat = rpitx::audio::RawSampleFormat::Float32,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "Float64",
                             .formatArguments         = {"--format", "f64", "--sample-rate", "48000"},
                             .expectedFormat          = pisendiq::IqFormat::Float64,
                             .expectedRawSampleFormat = rpitx::audio::RawSampleFormat::Float64,
                             .expectedZeroOffset      = 0.0F},
            IqFormatTestCase{.name                    = "UpperCase",
                             .formatArguments         = {"--format", "S16", "--sample-rate", "48000"},
                             .expectedFormat          = pisendiq::IqFormat::Signed16,
                             .expectedRawSampleFormat = rpitx::audio::RawSampleFormat::Signed16,
                             .expectedZeroOffset      = 0.0F},
        };
    }
}  // namespace

class PisendiqFormatTest : public ::testing::TestWithParam<IqFormatTestCase> {};

/**
 * @brief Every --format value selects its format of the format table, whatever the case of its letters: the
 *        encoding of the raw samples and the correction of their zero.
 */
TEST_P(PisendiqFormatTest, SelectsTheFormatOfTheValue) {
    const auto& testCase{GetParam()};
    std::vector<std::string> arguments{"pisendiq", "--freq", "434e6", "--iq", "capture.iq"};
    arguments.insert(arguments.end(), testCase.formatArguments.begin(), testCase.formatArguments.end());
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pisendiq::parseArgs, arguments, params)};

    ASSERT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.format, testCase.expectedFormat);
    const pisendiq::IqFormatSpec format{rpitx::cli::rowOf(pisendiq::IQ_FORMATS, params.format)};
    EXPECT_EQ(format.rawSampleFormat, testCase.expectedRawSampleFormat);
    EXPECT_FLOAT_EQ(format.zeroOffset, testCase.expectedZeroOffset);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PisendiqFormatTest, ::testing::ValuesIn(makeIqFormatTestCases()),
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
     * @brief Both ends of the 8000 - 3200000 Hz range of the transmitter, the sample rates just outside it and one
     *        that is not a whole number of hertz.
     */
    std::vector<SampleRateTestCase> makeSampleRateTestCases() {
        return {
            SampleRateTestCase{.name = "Minimum", .sampleRate = "8000", .expectedAccepted = true},
            SampleRateTestCase{.name = "Maximum", .sampleRate = "3200000", .expectedAccepted = true},
            SampleRateTestCase{.name = "BelowTheMinimum", .sampleRate = "7999", .expectedAccepted = false},
            SampleRateTestCase{.name = "AboveTheMaximum", .sampleRate = "3200001", .expectedAccepted = false},
            SampleRateTestCase{.name = "Fractional", .sampleRate = "48000.5", .expectedAccepted = false},
        };
    }
}  // namespace

class PisendiqSampleRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SampleRateTestCase>> {};

/**
 * @brief A whole sample rate of 8000 - 3200000 Hz is accepted for raw samples; any other is refused with a
 *        diagnostic that names --sample-rate.
 */
TEST_P(PisendiqSampleRateTest, AcceptsOnlyTheSampleRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pisendiq::parseArgs,
                                                          {"pisendiq",
                                                           "--freq",
                                                           "434e6",
                                                           "--iq",
                                                           "capture.iq",
                                                           "--format",
                                                           "s16",
                                                           "--sample-rate",
                                                           std::string{testCase.sampleRate}},
                                                          params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--sample-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PisendiqSampleRateTest, ::testing::ValuesIn(makeSampleRateTestCases()),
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
     * @brief Both ends of the -100 .. 100 dB range of the transmitter, the gains just outside it, a gain that is
     *        not a number, a gain in scientific notation, gains that CLI11 would read as well (empty, hexadecimal,
     *        with a digit separator or a leading space) and a gain with a plus sign in front of a minus sign.
     */
    std::vector<GainTestCase> makeGainTestCases() {
        return {
            GainTestCase{.name = "LargestAttenuation", .gain = "-100", .expectedAccepted = true},
            GainTestCase{.name = "LargestGain", .gain = "100", .expectedAccepted = true},
            GainTestCase{.name = "BelowTheLargestAttenuation", .gain = "-100.1", .expectedAccepted = false},
            GainTestCase{.name = "AboveTheLargestGain", .gain = "100.1", .expectedAccepted = false},
            GainTestCase{.name = "NotANumber", .gain = "nan", .expectedAccepted = false},
            GainTestCase{.name = "ScientificNotation", .gain = "1e1", .expectedAccepted = true},
            GainTestCase{.name = "Empty", .gain = "", .expectedAccepted = false},
            GainTestCase{.name = "Hexadecimal", .gain = "0x10", .expectedAccepted = false},
            GainTestCase{.name = "HexadecimalWithAnExponent", .gain = "0x1p4", .expectedAccepted = false},
            GainTestCase{.name = "DigitSeparator", .gain = "1_0", .expectedAccepted = false},
            GainTestCase{.name = "LeadingSpace", .gain = " 6", .expectedAccepted = false},
            GainTestCase{.name = "PlusSignInFrontOfAMinusSign", .gain = "+-6", .expectedAccepted = false},
        };
    }
}  // namespace

class PisendiqGainTest : public CapturedStreamsMixin<::testing::TestWithParam<GainTestCase>> {};

/**
 * @brief A gain in decimal or scientific notation within 100 dB of 0 dB is accepted; any other is refused with a
 *        diagnostic that names --gain.
 */
TEST_P(PisendiqGainTest, AcceptsOnlyDecimalGainsWithinTheRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pisendiq::SendIqParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisendiq::parseArgs,
                         {"pisendiq", "--freq", "434e6", "--iq", "capture.wav", "--gain", std::string{testCase.gain}},
                         params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--gain") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Gains, PisendiqGainTest, ::testing::ValuesIn(makeGainTestCases()),
                         [](const ::testing::TestParamInfo<GainTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PisendiqRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PisendiqRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pisendiq::run, {"pisendiq", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PisendiqRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pisendiq::run, {"pisendiq"})};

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
TEST_F(PisendiqRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pisendiq::run, {"pisendiq", "--freq", "1", "--iq", "capture.wav"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
