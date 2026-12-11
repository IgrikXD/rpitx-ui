/**
 * @file test_pifsq.cpp
 * @brief Unit tests for the command line, the modes and the tones of the FSQ transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pifsq.h"

namespace {
    using pifsq::FsqParameters;
    using pifsq::MessageType;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, FsqParameters& params) {
        auto argv{toArgv(arguments)};
        return pifsq::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PifsqParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every option of a complete command line is stored as given, the callsigns in the case they are written
 *        in.
 */
TEST_F(PifsqParseArgsTest, StoresEveryOptionAsGiven) {
    FsqParameters params;

    const ParseResult result{parseCommandLine({"pifsq",
                                               "--freq",
                                               "7.105e6",
                                               "--callsign",
                                               "q0cal",
                                               "--message",
                                               "Hello 73",
                                               "--mode",
                                               "4.5",
                                               "--to",
                                               "Q1RPI"},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 7'105'000U);
    EXPECT_EQ(params.callsign, "q0cal");
    EXPECT_EQ(params.message, "Hello 73");
    EXPECT_EQ(params.mode->name, "4.5");
    EXPECT_EQ(params.type, MessageType::Directed);
    EXPECT_EQ(params.destination, "Q1RPI");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without the optional options the message is a directed one for all stations in the FSQ 2 mode.
 */
TEST_F(PifsqParseArgsTest, DefaultsToADirectedMessageForAllStationsInFsq2) {
    FsqParameters params;

    const ParseResult result{
        parseCommandLine({"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->name, "2");
    EXPECT_EQ(params.type, MessageType::Directed);
    EXPECT_EQ(params.destination, "allcall");
}

/**
 * @brief --type undirected, in either case of its letters, selects the sentence without a destination.
 */
TEST_F(PifsqParseArgsTest, SelectsTheUndirectedSentence) {
    FsqParameters params;

    const ParseResult result{parseCommandLine(
        {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--type", "Undirected"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.type, MessageType::Undirected);
}

namespace {
    struct RefusedCommandLineTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view namedOption;
    };

    /**
     * @brief Render a RefusedCommandLineTestCase as its name and the option its diagnostic names for gtest
     *        listings and failure messages.
     */
    void PrintTo(const RefusedCommandLineTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {namedOption=" << testCase.namedOption << "}";
    }

    /**
     * @brief Command lines without a required option, with a frequency that carries a unit, with a sender or a
     *        destination that is no callsign, with a message the varicode cannot carry, with a destination for
     *        an undirected message and with a value outside the tables of --mode and --type.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name        = "NoFrequency",
                                       .arguments   = {"pifsq", "--callsign", "q0cal", "--message", "hello"},
                                       .namedOption = "--freq"},
            RefusedCommandLineTestCase{
                .name        = "FrequencyWithAUnit",
                .arguments   = {"pifsq", "--freq", "7.105MHz", "--callsign", "q0cal", "--message", "hello"},
                .namedOption = "--freq"},
            RefusedCommandLineTestCase{.name        = "NoCallsign",
                                       .arguments   = {"pifsq", "--freq", "7.105e6", "--message", "hello"},
                                       .namedOption = "--callsign"},
            RefusedCommandLineTestCase{.name        = "NoMessage",
                                       .arguments   = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal"},
                                       .namedOption = "--message"},
            RefusedCommandLineTestCase{
                .name        = "SenderWithASpace",
                .arguments   = {"pifsq", "--freq", "7.105e6", "--callsign", "q0 cal", "--message", "hello"},
                .namedOption = "--callsign"},
            RefusedCommandLineTestCase{
                .name        = "EmptyMessage",
                .arguments   = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", ""},
                .namedOption = "--message"},
            RefusedCommandLineTestCase{
                .name        = "MessageWithALineFeed",
                .arguments   = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "a\nb"},
                .namedOption = "--message"},
            RefusedCommandLineTestCase{
                .name = "DestinationWithAColon",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--to", "q1rpi:"},
                .namedOption = "--to"},
            RefusedCommandLineTestCase{.name        = "DestinationOfAnUndirectedMessage",
                                       .arguments   = {"pifsq",
                                                       "--freq",
                                                       "7.105e6",
                                                       "--callsign",
                                                       "q0cal",
                                                       "--message",
                                                       "hello",
                                                       "--type",
                                                       "undirected",
                                                       "--to",
                                                       "q1rpi"},
                                       .namedOption = "--to"},
            RefusedCommandLineTestCase{
                .name      = "ModeOutsideTheModeTable",
                .arguments = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--mode", "5"},
                .namedOption = "--mode"},
            RefusedCommandLineTestCase{
                .name = "UnknownType",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--type", "broadcast"},
                .namedOption = "--type"},
        };
    }
}  // namespace

class PifsqRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line that cannot be sent as written is refused with a diagnostic that names the option at
 *        fault.
 */
TEST_P(PifsqRefusedCommandLineTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    FsqParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.namedOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PifsqRefusedCommandLineTest, ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FsqModeTestCase {
        std::string_view name;
        std::string_view mode;
        std::size_t expectedSymbolSamples{};
    };

    /**
     * @brief Render an FsqModeTestCase as its name and the expected symbol length for gtest listings and failure
     *        messages.
     */
    void PrintTo(const FsqModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedSymbolSamples=" << testCase.expectedSymbolSamples << "}";
    }

    /**
     * @brief The four FSQ modes with the symbol lengths of fldigi and the FSQCall program at their 12 kHz sample
     *        rate: 6144, 4096, 3072 and 2048 samples.
     */
    std::vector<FsqModeTestCase> makeFsqModeTestCases() {
        return {
            FsqModeTestCase{.name = "Fsq2", .mode = "2", .expectedSymbolSamples = 6'144},
            FsqModeTestCase{.name = "Fsq3", .mode = "3", .expectedSymbolSamples = 4'096},
            FsqModeTestCase{.name = "Fsq4_5", .mode = "4.5", .expectedSymbolSamples = 3'072},
            FsqModeTestCase{.name = "Fsq6", .mode = "6", .expectedSymbolSamples = 2'048},
        };
    }
}  // namespace

class PifsqModeTest : public ::testing::TestWithParam<FsqModeTestCase> {};

/**
 * @brief Every --mode value selects the symbol length of its mode.
 */
TEST_P(PifsqModeTest, SelectsTheSymbolLengthOfTheMode) {
    const auto& testCase{GetParam()};
    FsqParameters params;

    const ParseResult result{parseCommandLine({"pifsq",
                                               "--freq",
                                               "7.105e6",
                                               "--callsign",
                                               "q0cal",
                                               "--message",
                                               "hello",
                                               "--mode",
                                               std::string{testCase.mode}},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->symbolSamples, testCase.expectedSymbolSamples);
}

INSTANTIATE_TEST_SUITE_P(ModeTable, PifsqModeTest, ::testing::ValuesIn(makeFsqModeTestCases()),
                         [](const ::testing::TestParamInfo<FsqModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The 33 tones are three bins of a 4096-sample transform at 12 kHz apart and lie 1350 - 1631.25 Hz above
 *        the carrier.
 *
 * The receivers tell the tones apart in a 4096-sample transform of their 12 kHz samples, whose bins are
 * 12000 / 4096 Hz wide. The FSQCall program sends its lowest tone at 1000 Hz plus a channel offset, 350 Hz in its
 * default setting ("1500 Hz"); the highest tone is 32 spacings above the lowest.
 */
TEST(PifsqToneTest, PlacesTheTonesWhereTheReceiversLookForThem) {
    EXPECT_EQ(pifsq::SAMPLE_RATE, 12'000U);
    EXPECT_FLOAT_EQ(pifsq::TONE_SPACING_HZ, 3.0F * 12'000.0F / 4'096.0F);
    EXPECT_FLOAT_EQ(pifsq::BASE_TONE_HZ, 1'000.0F + 350.0F);
    EXPECT_FLOAT_EQ(pifsq::HIGHEST_TONE_HZ, 1'350.0F + (32.0F * 3.0F * 12'000.0F / 4'096.0F));
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pifsq::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PifsqRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifsqRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pifsq", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PifsqRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pifsq"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
