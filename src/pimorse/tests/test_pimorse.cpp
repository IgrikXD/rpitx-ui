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
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pimorse.h"

namespace {
    using pimorse::encodeMessage;
    using pimorse::OOK_UPSAMPLE;
    using pimorse::PimorseParameters;
    using pimorse::renderCharacter;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, PimorseParameters& params) {
        auto argv{toArgv(arguments)};
        return pimorse::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PimorseParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency, the speed and the message of a complete command line are stored as given.
 */
TEST_F(PimorseParseArgsTest, StoresFrequencySpeedAndMessage) {
    PimorseParameters params;

    const ParseResult result{
        parseCommandLine({"pimorse", "--freq", "434e6", "--wpm", "20", "--message", "CQ DE Q0CAL"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_FLOAT_EQ(params.wpm, 20.0F);
    EXPECT_EQ(params.message, "CQ DE Q0CAL");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief An empty message is refused: it would start a transmission that sends nothing.
 */
TEST_F(PimorseParseArgsTest, RefusesAnEmptyMessage) {
    PimorseParameters params;

    const ParseResult result{parseCommandLine({"pimorse", "--freq", "434e6", "--wpm", "20", "--message", ""}, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find("--message"), std::string_view::npos);
}

/**
 * @brief A frequency with a unit is refused with a diagnostic that names --freq: the option takes Hz.
 */
TEST_F(PimorseParseArgsTest, RefusesAFrequencyWithAUnit) {
    PimorseParameters params;

    const ParseResult result{
        parseCommandLine({"pimorse", "--freq", "434MHz", "--wpm", "20", "--message", "CQ"}, params)};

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
     * @brief A complete command line with each of its three options left out in turn.
     */
    std::vector<MissingOptionTestCase> makeMissingOptionTestCases() {
        return {
            MissingOptionTestCase{.name          = "Frequency",
                                  .arguments     = {"pimorse", "--wpm", "20", "--message", "CQ"},
                                  .missingOption = "--freq"},
            MissingOptionTestCase{.name          = "Speed",
                                  .arguments     = {"pimorse", "--freq", "434e6", "--message", "CQ"},
                                  .missingOption = "--wpm"},
            MissingOptionTestCase{.name          = "Message",
                                  .arguments     = {"pimorse", "--freq", "434e6", "--wpm", "20"},
                                  .missingOption = "--message"},
        };
    }
}  // namespace

class PimorseMissingOptionTest : public CapturedStreamsMixin<::testing::TestWithParam<MissingOptionTestCase>> {};

/**
 * @brief Every option is required: a command line without one is refused with a diagnostic that names it.
 */
TEST_P(PimorseMissingOptionTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    PimorseParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.missingOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(RequiredOptions, PimorseMissingOptionTest, ::testing::ValuesIn(makeMissingOptionTestCases()),
                         [](const ::testing::TestParamInfo<MissingOptionTestCase>& info) {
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
    PimorseParameters params;

    const ParseResult result{parseCommandLine(
        {"pimorse", "--freq", "434e6", "--wpm", std::string{testCase.wpm}, "--message", "CQ"}, params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--wpm") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(SpeedRange, PimorseSpeedTest, ::testing::ValuesIn(makeSpeedTestCases()),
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

    EXPECT_EQ(encodeMessage("SOS"), expectedCharacters);
}

/**
 * @brief The space between two words is seven dots long, as Recommendation ITU-R M.1677-1 gives it.
 *
 * The three silent symbols that end the E and the four of the word space add up to the seven.
 */
TEST_F(PimorseEncodeMessageTest, SeparatesWordsBySevenSilentSymbols) {
    const std::vector<std::string> expectedCharacters{"1000", "0000", "111000"};

    EXPECT_EQ(encodeMessage("E T"), expectedCharacters);
}

/**
 * @brief A character without a Morse code is left out of the transmission and reported on stdout with its place
 *        in the message.
 */
TEST_F(PimorseEncodeMessageTest, SkipsACharacterWithoutAMorseCode) {
    const std::vector<std::string> expectedCharacters{"1000", "111000"};

    EXPECT_EQ(encodeMessage("E#T"), expectedCharacters);
    EXPECT_NE(capturedStdout().find(R"(message[01]="#", skipped)"), std::string::npos);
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
 * @brief Every symbol of a character that ends the message takes OOK_UPSAMPLE samples, a 1 keyed and a 0 not.
 */
TEST(PimorseRenderCharacterTest, KeysEverySymbolForTheUpsampleFactor) {
    const auto symbolSamples{static_cast<std::ptrdiff_t>(OOK_UPSAMPLE)};
    std::vector<unsigned char> samples;

    renderCharacter("10", false, samples);

    ASSERT_EQ(samples.size(), 2 * OOK_UPSAMPLE);
    EXPECT_EQ(std::count(samples.begin(), samples.begin() + symbolSamples, 1), symbolSamples);
    EXPECT_EQ(std::count(samples.begin() + symbolSamples, samples.end(), 0), symbolSamples);
}

/**
 * @brief A character that another one follows loses the late start of the next DMA chain at its silent end.
 *
 * The chain of the next character starts CHAIN_START_SAMPLES behind the end of this one, so the gap of three
 * symbols comes out exact only when this one ends as many samples early; the keyed symbol keeps its length.
 */
TEST(PimorseRenderCharacterTest, ShortensTheSilentEndOfAFollowedCharacter) {
    const auto symbolSamples{static_cast<std::ptrdiff_t>(OOK_UPSAMPLE)};
    std::vector<unsigned char> samples;

    renderCharacter("1000", true, samples);

    ASSERT_EQ(samples.size(), (4 * OOK_UPSAMPLE) - CHAIN_START_SAMPLES);
    EXPECT_EQ(std::count(samples.begin(), samples.begin() + symbolSamples, 1), symbolSamples);
    EXPECT_EQ(std::count(samples.begin() + symbolSamples, samples.end(), 1), 0);
}

/**
 * @brief The samples of the character rendered before are replaced, not kept in front of the new ones.
 */
TEST(PimorseRenderCharacterTest, ReplacesTheSamplesOfTheCharacterBefore) {
    std::vector<unsigned char> samples;
    renderCharacter("11101000", false, samples);

    renderCharacter("0", false, samples);

    EXPECT_EQ(samples, std::vector<unsigned char>(OOK_UPSAMPLE, 0));
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pimorse::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PimorseRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PimorseRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pimorse", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PimorseRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pimorse"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
