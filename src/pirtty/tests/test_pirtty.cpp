/**
 * @file test_pirtty.cpp
 * @brief Unit tests for the command line, the modes, the tones and the keying of a character of the radioteletype
 *        (RTTY) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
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
#include "pirtty.h"

class PirttyParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the message of a command line are stored as given, without a diagnostic.
 */
TEST_F(PirttyParseArgsTest, StoresTheFrequencyAndTheMessage) {
    pirtty::RttyParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pirtty::parseArgs, {"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'080'000U);
    EXPECT_EQ(params.message, "RYRY Q0CAL 599");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PirttyParseArgsTest, StoresTheCrystalError) {
    pirtty::RttyParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirtty::parseArgs, {"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode the message is sent in the RTTY 45 mode; without --ppm the crystal error stored for the board
 *        applies.
 */
TEST_F(PirttyParseArgsTest, DefaultsToTheRtty45Mode) {
    pirtty::RttyParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pirtty::parseArgs, {"pirtty", "--freq", "14.08e6", "--message", "RYRY"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pirtty::RttyMode::Rtty45);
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
     * @brief Command lines the transmitter cannot run: without the frequency or the message, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with an empty message, which would
     *        start a transmission of the framing alone, with a character the ITA2 alphabet does not have and with the
     *        baud rate of a mode, 45.45, in place of its name.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pirtty", "--message", "RYRY"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pirtty", "--freq", "14.08MHz", "--message", "RYRY"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingMessage",
                                       .arguments          = {"pirtty", "--freq", "14.08e6"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name               = "EmptyMessage",
                                       .arguments          = {"pirtty", "--freq", "14.08e6", "--message", ""},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name               = "MessageWithACharacterOutsideTheAlphabet",
                                       .arguments          = {"pirtty", "--freq", "14.08e6", "--message", "RYRY*"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"pirtty", "--freq", "14.08e6", "--message", "RYRY", "--mode", "45.45"},
                .expectedDiagnostic = "--mode: 45.45 not in {45,50,75}"},
        };
    }
}  // namespace

class PirttyRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PirttyRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pirtty::RttyParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pirtty::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PirttyRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RttyModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pirtty::RttyMode expectedMode{};
        double expectedBaudRate{};
        std::size_t expectedBitSamples{};
    };

    /**
     * @brief Render an RttyModeTestCase as its name and the expected timing for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RttyModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {baudRate=" << testCase.expectedBaudRate
            << ", bitSamples=" << testCase.expectedBitSamples << "}";
    }

    /**
     * @brief The three RTTY modes with a bit of 22, 20 and 13.33 ms: 1056, 960 and 640 samples of the 48 kHz DMA
     *        rate.
     */
    std::vector<RttyModeTestCase> makeRttyModeTestCases() {
        return {
            RttyModeTestCase{.name               = "Rtty45",
                             .modeValue          = "45",
                             .expectedMode       = pirtty::RttyMode::Rtty45,
                             .expectedBaudRate   = 45.45,
                             .expectedBitSamples = 1'056},
            RttyModeTestCase{.name               = "Rtty50",
                             .modeValue          = "50",
                             .expectedMode       = pirtty::RttyMode::Rtty50,
                             .expectedBaudRate   = 50.0,
                             .expectedBitSamples = 960},
            RttyModeTestCase{.name               = "Rtty75",
                             .modeValue          = "75",
                             .expectedMode       = pirtty::RttyMode::Rtty75,
                             .expectedBaudRate   = 75.0,
                             .expectedBitSamples = 640},
        };
    }
}  // namespace

class PirttyModeTest : public ::testing::TestWithParam<RttyModeTestCase> {};

/**
 * @brief Every --mode value selects the mode with its baud rate.
 */
TEST_P(PirttyModeTest, SelectsTheBaudRateOfTheMode) {
    const auto& testCase{GetParam()};
    pirtty::RttyParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pirtty::parseArgs,
        {"pirtty", "--freq", "14.08e6", "--message", "RYRY", "--mode", std::string{testCase.modeValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
    EXPECT_DOUBLE_EQ(rpitx::cli::rowOf(pirtty::RTTY_MODES, params.mode).baudRate, testCase.expectedBaudRate);
}

/**
 * @brief A bit of the mode lasts 1056, 960 or 640 samples of the 48 kHz DMA rate.
 */
TEST_P(PirttyModeTest, GivesABitItsNumberOfSamples) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(pirtty::samplesPerBit(rpitx::cli::rowOf(pirtty::RTTY_MODES, testCase.expectedMode)),
              testCase.expectedBitSamples);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PirttyModeTest, ::testing::ValuesIn(makeRttyModeTestCases()),
                         [](const ::testing::TestParamInfo<RttyModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The tones that a receiver in USB mode hears are 1000 Hz for the space and 1170 Hz for the mark.
 */
TEST(PirttyToneTest, DefinesTheSpaceAndTheMarkTone) {
    EXPECT_EQ(pirtty::SPACE_TONE_HZ, 1'000);
    EXPECT_EQ(pirtty::MARK_TONE_HZ, 1'170);
}

namespace {
    /**
     * @brief Frequency deviation of the start polarity (condition A of Recommendation ITU-T S.1) in Hz: 170 Hz below
     *        the mark, the shift of amateur RTTY with the mark as the higher tone.
     */
    constexpr float SPACE_HZ{-170.0F};

    /**
     * @brief Frequency deviation of the stop polarity (condition Z) in Hz: the unmodulated carrier, the one deviation
     *        that the idle samples around the message transmit without an error.
     */
    constexpr float MARK_HZ{0.0F};
}  // namespace

/**
 * @brief A character is keyed as a start bit at the space, its units from the first on and a stop bit at the
 *        mark of one and a half bits.
 *
 * Recommendation ITU-T S.1 transmits unit 1 first and gives condition A the start and condition Z the
 * stop polarity. Only the first unit of the code is a Z, so a keying that began with the last unit would put the
 * mark four bits later. With two samples per bit: two at the space for the start bit, two at the mark for unit 1,
 * eight at the space for units 2 - 5 and three at the mark for the stop bit.
 */
TEST(PirttyAppendCharacterTest, KeysTheStartBitTheUnitsAndTheStopBit) {
    constexpr uint8_t firstUnitOnly{0b00001};
    constexpr std::size_t bitSamples{2};
    const std::vector<float> expectedSamples{SPACE_HZ,
                                             SPACE_HZ,
                                             MARK_HZ,
                                             MARK_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             SPACE_HZ,
                                             MARK_HZ,
                                             MARK_HZ,
                                             MARK_HZ};
    std::vector<float> samples;

    pirtty::appendCharacter(firstUnitOnly, bitSamples, samples);

    EXPECT_EQ(samples, expectedSamples);
}

/**
 * @brief A character lasts seven and a half bits: the start bit, the five units and a stop bit of one and a half.
 *
 * With the 1056 samples of a bit of the RTTY 45 mode that is 7920 samples, 1584 of them for the stop bit; a stop
 * bit of 1.6 bits would already give 8025.
 */
TEST(PirttyAppendCharacterTest, GivesACharacterSevenAndAHalfBits) {
    constexpr uint8_t noUnit{0b00000};
    constexpr std::size_t bitSamples{1'056};
    std::vector<float> samples;

    pirtty::appendCharacter(noUnit, bitSamples, samples);

    EXPECT_EQ(samples.size(), 7'920U);
}

/**
 * @brief The stop bit lasts one and a half bits and drops the half sample of an odd bit: 1584 samples for the 1056
 *        of a bit of the RTTY 45 mode, 4 for 3.
 */
TEST(PirttyStopSamplesTest, CutsTheFractionOfASample) {
    EXPECT_EQ(pirtty::stopSamples(1'056), 1'584U);
    EXPECT_EQ(pirtty::stopSamples(3), 4U);
}

/**
 * @brief The samples of a character go behind the ones the destination already holds.
 *
 * With two samples per bit a character of five units at the mark is two samples at the space for the start bit
 * and thirteen at the mark: ten for the units and three for the stop bit of one and a half bits.
 */
TEST(PirttyAppendCharacterTest, AppendsBehindTheSamplesTheDestinationHolds) {
    constexpr uint8_t allUnits{0b11111};
    constexpr std::size_t bitSamples{2};
    constexpr float heldSample{1.0F};
    std::vector<float> expectedSamples{heldSample, SPACE_HZ, SPACE_HZ};
    expectedSamples.insert(expectedSamples.end(), 13, MARK_HZ);
    std::vector<float> samples{heldSample};

    pirtty::appendCharacter(allUnits, bitSamples, samples);

    EXPECT_EQ(samples, expectedSamples);
}

class PirttyRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PirttyRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pirtty::run, {"pirtty", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PirttyRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pirtty::run, {"pirtty"})};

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
TEST_F(PirttyRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pirtty::run, {"pirtty", "--freq", "1", "--message", "RYRY"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
