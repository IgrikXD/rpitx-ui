/**
 * @file test_pirtty.cpp
 * @brief Unit tests for the command line, the RTTY modes and the keying of a character of the radioteletype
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
 * @brief The carrier frequency, the message and the mode of a complete command line are stored as given.
 */
TEST_F(PirttyParseArgsTest, StoresFrequencyMessageAndMode) {
    RttyParameters params;

    const ParseResult result{
        parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", "RYRY Q0CAL 599", "--mode", "75"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'080'000U);
    EXPECT_EQ(params.message, "RYRY Q0CAL 599");
    EXPECT_EQ(params.mode->name, "75");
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

/**
 * @brief A mode the transmitter does not have is refused with a diagnostic that names --mode.
 *
 * 45.45 is the baud rate of the RTTY 45 mode, not its name.
 */
TEST_F(PirttyParseArgsTest, RefusesAModeOutsideTheModeTable) {
    RttyParameters params;

    const ParseResult result{
        parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", "RYRY", "--mode", "45.45"}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--mode"), std::string_view::npos);
}

/**
 * @brief An empty message is refused: it would start a transmission that sends nothing.
 */
TEST_F(PirttyParseArgsTest, RefusesAnEmptyMessage) {
    RttyParameters params;

    const ParseResult result{parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", ""}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--message"), std::string_view::npos);
}

/**
 * @brief A message with a character the ITA2 alphabet does not have is refused instead of sent without it.
 */
TEST_F(PirttyParseArgsTest, RefusesAMessageWithACharacterOutsideTheAlphabet) {
    RttyParameters params;

    const ParseResult result{parseCommandLine({"pirtty", "--freq", "14.08e6", "--message", "RYRY*"}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--message"), std::string_view::npos);
}

/**
 * @brief A frequency with a unit is refused with a diagnostic that names --freq: the option takes Hz.
 */
TEST_F(PirttyParseArgsTest, RefusesAFrequencyWithAUnit) {
    RttyParameters params;

    const ParseResult result{parseCommandLine({"pirtty", "--freq", "14.08MHz", "--message", "RYRY"}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--freq"), std::string_view::npos);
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
     * @brief A command line with each of the two required options left out in turn.
     */
    std::vector<MissingOptionTestCase> makeMissingOptionTestCases() {
        return {
            MissingOptionTestCase{
                .name = "Frequency", .arguments = {"pirtty", "--message", "RYRY"}, .missingOption = "--freq"},
            MissingOptionTestCase{
                .name = "Message", .arguments = {"pirtty", "--freq", "14.08e6"}, .missingOption = "--message"},
        };
    }
}  // namespace

class PirttyMissingOptionTest : public CapturedStreamsMixin<::testing::TestWithParam<MissingOptionTestCase>> {};

/**
 * @brief The frequency and the message are required: a command line without one is refused with a diagnostic
 *        that names it.
 */
TEST_P(PirttyMissingOptionTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    RttyParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.missingOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(RequiredOptions, PirttyMissingOptionTest, ::testing::ValuesIn(makeMissingOptionTestCases()),
                         [](const ::testing::TestParamInfo<MissingOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RttyModeTestCase {
        std::string_view name;
        std::string_view modeName;
        double expectedBaudRate{};
        std::size_t expectedBitSamples{};
        std::size_t expectedCharacterSamples{};
    };

    /**
     * @brief Render an RttyModeTestCase as its name and the expected timing for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RttyModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {baudRate=" << testCase.expectedBaudRate
            << ", bitSamples=" << testCase.expectedBitSamples
            << ", characterSamples=" << testCase.expectedCharacterSamples << "}";
    }

    /**
     * @brief The three RTTY modes with a bit of 22, 20 and 13.33 ms: 1056, 960 and 640 samples of the 48 kHz DMA
     *        rate, and a character of 7.5 bits (start bit, five units, 1.5 stop bits) of 165, 150 and 100 ms.
     */
    std::vector<RttyModeTestCase> makeRttyModeTestCases() {
        return {
            RttyModeTestCase{.name                     = "Rtty45",
                             .modeName                 = "45",
                             .expectedBaudRate         = 45.45,
                             .expectedBitSamples       = 1'056,
                             .expectedCharacterSamples = 7'920},
            RttyModeTestCase{.name                     = "Rtty50",
                             .modeName                 = "50",
                             .expectedBaudRate         = 50.0,
                             .expectedBitSamples       = 960,
                             .expectedCharacterSamples = 7'200},
            RttyModeTestCase{.name                     = "Rtty75",
                             .modeName                 = "75",
                             .expectedBaudRate         = 75.0,
                             .expectedBitSamples       = 640,
                             .expectedCharacterSamples = 4'800},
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
        {"pirtty", "--freq", "14.08e6", "--message", "RYRY", "--mode", std::string{testCase.modeName}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_DOUBLE_EQ(params.mode->baudRate, testCase.expectedBaudRate);
}

/**
 * @brief A bit of the mode lasts the whole number of samples nearest to its length.
 */
TEST_P(PirttyModeTest, GivesABitItsNumberOfSamples) {
    const auto& testCase{GetParam()};

    const auto* const mode{std::ranges::find(RTTY_MODES, testCase.modeName, &RttyMode::name)};
    ASSERT_NE(mode, RTTY_MODES.end());

    EXPECT_EQ(samplesPerBit(*mode), testCase.expectedBitSamples);
}

/**
 * @brief A character of the mode lasts 7.5 bits: the start bit, the five units and 1.5 stop bits.
 */
TEST_P(PirttyModeTest, GivesACharacterSevenAndAHalfBits) {
    const auto& testCase{GetParam()};
    constexpr uint8_t code{0};
    std::vector<float> samples;

    appendCharacter(code, testCase.expectedBitSamples, samples);

    EXPECT_EQ(samples.size(), testCase.expectedCharacterSamples);
}

INSTANTIATE_TEST_SUITE_P(ModeTable, PirttyModeTest, ::testing::ValuesIn(makeRttyModeTestCases()),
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
 * Recommendation ITU-T S.1 transmits code element 1 first and gives condition A the start and condition Z the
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
 * @brief The samples of a character go behind the ones the destination already holds.
 *
 * With one sample per bit a character of five units at the mark is one sample at the space for the start bit
 * and six at the mark: the five units and the one whole sample of the stop bit of one and a half bits.
 */
TEST(PirttyAppendCharacterTest, AppendsBehindTheSamplesTheDestinationHolds) {
    constexpr uint8_t allUnits{0b11111};
    constexpr std::size_t bitSamples{1};
    constexpr float heldSample{0.0F};
    const std::vector<float> expectedSamples{
        heldSample, SPACE_HZ, MARK_HZ, MARK_HZ, MARK_HZ, MARK_HZ, MARK_HZ, MARK_HZ};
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
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PirttyRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pirtty"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
