/**
 * @file test_pirtty.cpp
 * @brief Unit tests for the command line, the modes and the keying of a character of the radioteletype (RTTY)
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
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pirtty.h"

namespace {
    using pirtty::appendCharacter;
    using pirtty::RTTY_MODES;
    using pirtty::RttyMode;
    using pirtty::RttyParameters;
    using pirtty::samplesPerBit;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, RttyParameters& params) {
        auto argv{toArgv(arguments)};
        return pirtty::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PirttyParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the message of a command line are stored as given, without a diagnostic.
 */
TEST_F(PirttyParseArgsTest, StoresTheFrequencyAndTheMessage) {
    RttyParameters params;

    const ParseResult result{parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'080'000U);
    EXPECT_EQ(params.message, "RYRY Q0CAL 599");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --mode the message is sent in the RTTY 45 mode.
 */
TEST_F(PirttyParseArgsTest, DefaultsToTheRtty45Mode) {
    RttyParameters params;

    const ParseResult result{parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", "RYRY"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->name, "45");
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
     *        carries a unit, with an empty message, which would start a transmission of the framing alone, with a
     *        character the ITA2 alphabet does not have and with the baud rate of a mode, 45.45, in place of its name.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pirtty", "--message", "RYRY"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pirtty", "--freq", "14.08MHz", "--message", "RYRY"},
                                       .expectedDiagnostic = "--freq"},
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
                .expectedDiagnostic = "--mode"},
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
    RttyParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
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
            RttyModeTestCase{
                .name = "Rtty45", .modeValue = "45", .expectedBaudRate = 45.45, .expectedBitSamples = 1'056},
            RttyModeTestCase{.name = "Rtty50", .modeValue = "50", .expectedBaudRate = 50.0, .expectedBitSamples = 960},
            RttyModeTestCase{.name = "Rtty75", .modeValue = "75", .expectedBaudRate = 75.0, .expectedBitSamples = 640},
        };
    }
}  // namespace

class PirttyModeTest : public ::testing::TestWithParam<RttyModeTestCase> {};

/**
 * @brief Every --mode value selects the mode with its baud rate.
 */
TEST_P(PirttyModeTest, SelectsTheBaudRateOfTheMode) {
    const auto& testCase{GetParam()};
    RttyParameters params;

    const ParseResult result{parseCommandLine(
        {"pirtty", "--freq", "14.08e6", "--message", "RYRY", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.mode->baudRate, testCase.expectedBaudRate);
}

/**
 * @brief A bit of the mode lasts 1056, 960 or 640 samples of the 48 kHz DMA rate.
 */
TEST_P(PirttyModeTest, GivesABitItsNumberOfSamples) {
    const auto& testCase{GetParam()};

    const auto* const mode{std::ranges::find(RTTY_MODES, testCase.modeValue, &RttyMode::name)};
    ASSERT_NE(mode, RTTY_MODES.end());

    EXPECT_EQ(samplesPerBit(*mode), testCase.expectedBitSamples);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PirttyModeTest, ::testing::ValuesIn(makeRttyModeTestCases()),
                         [](const ::testing::TestParamInfo<RttyModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Tone of the start polarity (condition A of Recommendation ITU-T S.1) above the carrier in Hz.
     */
    constexpr float SPACE_HZ{1'000.0F};

    /**
     * @brief Tone of the stop polarity (condition Z) above the carrier in Hz: 170 Hz above the space, the shift
     *        of amateur RTTY with the mark as the higher tone.
     */
    constexpr float MARK_HZ{1'170.0F};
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

    appendCharacter(firstUnitOnly, bitSamples, samples);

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

    appendCharacter(noUnit, bitSamples, samples);

    EXPECT_EQ(samples.size(), 7'920U);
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
    constexpr float heldSample{0.0F};
    std::vector<float> expectedSamples{heldSample, SPACE_HZ, SPACE_HZ};
    expectedSamples.insert(expectedSamples.end(), 13, MARK_HZ);
    std::vector<float> samples{heldSample};

    appendCharacter(allUnits, bitSamples, samples);

    EXPECT_EQ(samples, expectedSamples);
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pirtty::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PirttyRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PirttyRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pirtty", "--help"})};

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
    const int status{runCommandLine({"pirtty"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
