/**
 * @file test_pimorse.cpp
 * @brief Unit tests for the command line, the message encoding and the keying samples of the Morse code CW OOK
 *        transmitter.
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
#include "pimorse.h"

class PimorseParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency, the speed and the message of a complete command line are stored as given,
 *        without a diagnostic.
 */
TEST_F(PimorseParseArgsTest, StoresTheFrequencyTheSpeedAndTheMessage) {
    pimorse::PimorseParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pimorse::parseArgs, {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.wpm, 20.0F);
    EXPECT_EQ(params.message, "CQ DE Q0CAL");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PimorseParseArgsTest, StoresTheCrystalError) {
    pimorse::PimorseParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pimorse::parseArgs,
                         {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL", "--ppm", "-12.5"},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --ppm the parameters hold no crystal error, so that the one stored for the board applies.
 */
TEST_F(PimorseParseArgsTest, StoresNoCrystalErrorWithoutPpm) {
    pimorse::PimorseParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pimorse::parseArgs, {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.crystalError, std::nullopt);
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
     * @brief Command lines the transmitter cannot run: without one of its three required options, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal and with an empty message, which
     *        would start a transmission that sends nothing.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pimorse", "--wpm", "20", "--message", "CQ"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name      = "FrequencyWithAUnit",
                                       .arguments = {"pimorse", "--freq", "434MHz", "--wpm", "20", "--message", "CQ"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorBeyondTheCorrectedRange",
                .arguments =
                    {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name      = "CrystalErrorInHexadecimal",
                .arguments = {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingSpeed",
                                       .arguments          = {"pimorse", "--freq", "434e6", "--message", "CQ"},
                                       .expectedDiagnostic = "--wpm"},
            RefusedCommandLineTestCase{.name               = "MissingMessage",
                                       .arguments          = {"pimorse", "--freq", "434e6", "--wpm", "20"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name      = "EmptyMessage",
                                       .arguments = {"pimorse", "--freq", "434e6", "--wpm", "20", "--message", ""},
                                       .expectedDiagnostic = "--message"},
        };
    }
}  // namespace

class PimorseRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PimorseRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pimorse::PimorseParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pimorse::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PimorseRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SpeedTestCase {
        std::string_view name;
        std::string_view wpm;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a SpeedTestCase as its name, the speed and the expected outcome for gtest listings and failure
     *        messages.
     */
    void PrintTo(const SpeedTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {wpm=" << testCase.wpm
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 1 - 200 WPM range of the transmitter, a fractional speed inside it and the speeds
     *        just outside it.
     */
    std::vector<SpeedTestCase> makeSpeedTestCases() {
        return {
            SpeedTestCase{.name = "Minimum", .wpm = "1", .expectedAccepted = true},
            SpeedTestCase{.name = "Fractional", .wpm = "12.5", .expectedAccepted = true},
            SpeedTestCase{.name = "Maximum", .wpm = "200", .expectedAccepted = true},
            SpeedTestCase{.name = "BelowTheMinimum", .wpm = "0.99", .expectedAccepted = false},
            SpeedTestCase{.name = "AboveTheMaximum", .wpm = "200.01", .expectedAccepted = false},
        };
    }
}  // namespace

class PimorseSpeedTest : public CapturedStreamsMixin<::testing::TestWithParam<SpeedTestCase>> {};

/**
 * @brief A speed of 1 - 200 WPM is accepted, whole or fractional; one outside is refused with a diagnostic that
 *        names --wpm.
 */
TEST_P(PimorseSpeedTest, AcceptsOnlyTheSpeedRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pimorse::PimorseParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pimorse::parseArgs,
                         {"pimorse", "--freq", "434e6", "--wpm", std::string{testCase.wpm}, "--message", "CQ"},
                         params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--wpm") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PimorseSpeedTest, ::testing::ValuesIn(makeSpeedTestCases()),
                         [](const ::testing::TestParamInfo<SpeedTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PimorseEncodeMessageTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every character becomes a keying stream of its own: its dits and dahs and the gap that ends it.
 *
 * Recommendation ITU-R M.1677-1 gives a dash three times the length of a dot, the space between the signals of
 * a letter one dot and the space between two letters three dots. S is three dots and O three dashes, so SOS has
 * streams of 8, 14 and 8 symbols.
 */
TEST_F(PimorseEncodeMessageTest, EncodesEveryCharacterAsAStreamOfItsOwn) {
    const std::vector<std::string> expectedCharacters{"10101000", "11101110111000", "10101000"};

    EXPECT_EQ(pimorse::encodeMessage("SOS"), expectedCharacters);
}

/**
 * @brief The space between two words is seven dots long, as Recommendation ITU-R M.1677-1 gives it.
 *
 * The three silent symbols that end the E and the four of the word space add up to the seven.
 */
TEST_F(PimorseEncodeMessageTest, SeparatesWordsBySevenSilentSymbols) {
    const std::vector<std::string> expectedCharacters{"1000", "0000", "111000"};

    EXPECT_EQ(pimorse::encodeMessage("E T"), expectedCharacters);
}

/**
 * @brief A character without a Morse code is left out of the transmission and reported on stdout with its place
 *        in the message.
 */
TEST_F(PimorseEncodeMessageTest, SkipsACharacterWithoutAMorseCode) {
    const std::vector<std::string> expectedCharacters{"1000", "111000"};

    EXPECT_EQ(pimorse::encodeMessage("E#T"), expectedCharacters);
    EXPECT_NE(capturedStdout().find(R"(message[01]="#", skipped)"), std::string::npos);
}

/**
 * @brief Every symbol of a character that ends the message takes OOK_UPSAMPLE samples, a 1 keyed and a 0 not.
 */
TEST(PimorseRenderCharacterTest, KeysEverySymbolForTheUpsampleFactor) {
    const auto symbolSamples{static_cast<std::ptrdiff_t>(pimorse::OOK_UPSAMPLE)};
    std::vector<unsigned char> samples;

    pimorse::renderCharacter("10", false, samples);

    ASSERT_EQ(samples.size(), 2 * pimorse::OOK_UPSAMPLE);
    EXPECT_EQ(std::count(samples.begin(), samples.begin() + symbolSamples, 1), symbolSamples);
    EXPECT_EQ(std::count(samples.begin() + symbolSamples, samples.end(), 0), symbolSamples);
}

namespace {
    /**
     * @brief Samples by which a DMA chain of ookburst starts behind the end of the chain before it.
     *
     * When a chain ends, the pacing FIFO of the PCM peripheral still holds the 64 samples of its depth, and the
     * block that fills the FIFO for the next chain adds one.
     */
    constexpr std::size_t CHAIN_START_SAMPLES{64 + 1};
}  // namespace

/**
 * @brief A character that another one follows loses the late start of the next DMA chain at its silent end.
 *
 * The chain of the next character starts CHAIN_START_SAMPLES behind the end of this one, so the gap of three
 * symbols comes out exact only when this one ends as many samples early; the keyed symbol keeps its length.
 */
TEST(PimorseRenderCharacterTest, ShortensTheSilentEndOfAFollowedCharacter) {
    const auto symbolSamples{static_cast<std::ptrdiff_t>(pimorse::OOK_UPSAMPLE)};
    std::vector<unsigned char> samples;

    pimorse::renderCharacter("1000", true, samples);

    ASSERT_EQ(samples.size(), (4 * pimorse::OOK_UPSAMPLE) - CHAIN_START_SAMPLES);
    EXPECT_EQ(std::count(samples.begin(), samples.begin() + symbolSamples, 1), symbolSamples);
    EXPECT_EQ(std::count(samples.begin() + symbolSamples, samples.end(), 1), 0);
}

/**
 * @brief The samples of the character rendered before are replaced, not kept in front of the new ones.
 */
TEST(PimorseRenderCharacterTest, ReplacesTheSamplesOfTheCharacterBefore) {
    std::vector<unsigned char> samples;
    pimorse::renderCharacter("11101000", false, samples);

    pimorse::renderCharacter("0", false, samples);

    EXPECT_EQ(samples, std::vector<unsigned char>(pimorse::OOK_UPSAMPLE, 0));
}

/**
 * @brief The DMA engine paces OOK_UPSAMPLE samples a symbol at the nearest whole Hz: 8333 Hz for the 50 / 3 symbols
 *        a second of 20 WPM (8333.3 Hz), 417 Hz for the 5 / 6 of 1 WPM (416.7 Hz).
 */
TEST(PimorsePacingRateTest, RoundsTheRateToTheNearestWholeHertz) {
    EXPECT_EQ(pimorse::pacingRate(50.0F / 3.0F), 8'333.0F);
    EXPECT_EQ(pimorse::pacingRate(5.0F / 6.0F), 417.0F);
}

class PimorseRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PimorseRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pimorse::run, {"pimorse", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PimorseRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pimorse::run, {"pimorse"})};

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
TEST_F(PimorseRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pimorse::run, {"pimorse", "--freq", "1", "--wpm", "20", "--message", "CQ"}),
                 std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
