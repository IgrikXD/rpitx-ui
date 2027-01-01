/**
 * @file test_pifsq.cpp
 * @brief Unit tests for the command line, the modes and the tones of the FSQ (Fast Simple QSO) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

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
#include "cli_value_table.h"
#include "command_line.h"
#include "pifsq.h"

class PifsqParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The options of a directed message are stored as given, without a diagnostic, the callsigns in the case
 *        they are written in.
 */
TEST_F(PifsqParseArgsTest, StoresTheOptionsOfADirectedMessage) {
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifsq::parseArgs,
                                                          {"pifsq",
                                                           "--freq",
                                                           "7.105e6",
                                                           "--callsign",
                                                           "q0cal",
                                                           "--message",
                                                           "Hello 73",
                                                           "--type",
                                                           "directed",
                                                           "--mode",
                                                           "4.5",
                                                           "--to",
                                                           "Q1RPI"},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 7'105'000U);
    EXPECT_EQ(params.callsign, "q0cal");
    EXPECT_EQ(params.message, "Hello 73");
    EXPECT_EQ(params.type, pifsq::MessageType::Directed);
    EXPECT_EQ(params.mode, pifsq::FsqMode::Fsq4_5);
    EXPECT_EQ(params.destination, "Q1RPI");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PifsqParseArgsTest, StoresTheCrystalError) {
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifsq::parseArgs,
                         {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--ppm", "-12.5"},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode, --type and --to the message is a directed one for all stations in the FSQ 2 mode; without
 *        --ppm the crystal error stored for the board applies.
 */
TEST_F(PifsqParseArgsTest, DefaultsToADirectedMessageForAllStationsInFsq2) {
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifsq::parseArgs, {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pifsq::FsqMode::Fsq2);
    EXPECT_EQ(params.type, pifsq::MessageType::Directed);
    EXPECT_EQ(params.destination, "allcall");
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --type Undirected, written with a capital, selects the sentence without a destination.
 */
TEST_F(PifsqParseArgsTest, SelectsTheUndirectedSentence) {
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifsq::parseArgs,
        {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--type", "Undirected"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.type, pifsq::MessageType::Undirected);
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
     * @brief Command lines the transmitter cannot run: without the frequency, the callsign or the message, with a
     *        frequency that carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with a sender or a
     *        destination that is no callsign, with an empty message or one with a character outside printable ASCII,
     *        with a destination for an undirected message and with a value outside the tables of --mode and --type.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pifsq", "--callsign", "q0cal", "--message", "hello"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "FrequencyWithAUnit",
                .arguments          = {"pifsq", "--freq", "7.105MHz", "--callsign", "q0cal", "--message", "hello"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorBeyondTheCorrectedRange",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorInHexadecimal",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingCallsign",
                                       .arguments          = {"pifsq", "--freq", "7.105e6", "--message", "hello"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{.name               = "MissingMessage",
                                       .arguments          = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "SenderWithASpace",
                .arguments          = {"pifsq", "--freq", "7.105e6", "--callsign", "q0 cal", "--message", "hello"},
                .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{
                .name               = "EmptyMessage",
                .arguments          = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", ""},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "MessageWithALineFeed",
                .arguments          = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "a\nb"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name = "DestinationWithAColon",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--to", "q1rpi:"},
                .expectedDiagnostic = "--to"},
            RefusedCommandLineTestCase{.name               = "DestinationOfAnUndirectedMessage",
                                       .arguments          = {"pifsq",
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
                                       .expectedDiagnostic = "--to"},
            RefusedCommandLineTestCase{
                .name      = "UnknownMode",
                .arguments = {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--mode", "5"},
                .expectedDiagnostic = "--mode: 5 not in {2,3,4.5,6}"},
            RefusedCommandLineTestCase{
                .name = "UnknownType",
                .arguments =
                    {"pifsq", "--freq", "7.105e6", "--callsign", "q0cal", "--message", "hello", "--type", "broadcast"},
                .expectedDiagnostic = "--type: broadcast not in {directed,undirected}"},
        };
    }
}  // namespace

class PifsqRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PifsqRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifsq::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PifsqRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FsqModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pifsq::FsqMode expectedMode{};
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
            FsqModeTestCase{
                .name = "Fsq2", .modeValue = "2", .expectedMode = pifsq::FsqMode::Fsq2, .expectedSymbolSamples = 6'144},
            FsqModeTestCase{
                .name = "Fsq3", .modeValue = "3", .expectedMode = pifsq::FsqMode::Fsq3, .expectedSymbolSamples = 4'096},
            FsqModeTestCase{.name                  = "Fsq4_5",
                            .modeValue             = "4.5",
                            .expectedMode          = pifsq::FsqMode::Fsq4_5,
                            .expectedSymbolSamples = 3'072},
            FsqModeTestCase{
                .name = "Fsq6", .modeValue = "6", .expectedMode = pifsq::FsqMode::Fsq6, .expectedSymbolSamples = 2'048},
        };
    }
}  // namespace

class PifsqModeTest : public ::testing::TestWithParam<FsqModeTestCase> {};

/**
 * @brief Every --mode value selects the symbol length of its mode.
 */
TEST_P(PifsqModeTest, SelectsTheSymbolLengthOfTheMode) {
    const auto& testCase{GetParam()};
    pifsq::FsqParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifsq::parseArgs,
                                                          {"pifsq",
                                                           "--freq",
                                                           "7.105e6",
                                                           "--callsign",
                                                           "q0cal",
                                                           "--message",
                                                           "hello",
                                                           "--mode",
                                                           std::string{testCase.modeValue}},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
    EXPECT_EQ(rpitx::cli::rowOf(pifsq::FSQ_MODES, params.mode).symbolSamples, testCase.expectedSymbolSamples);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PifsqModeTest, ::testing::ValuesIn(makeFsqModeTestCases()),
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

class PifsqRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifsqRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pifsq::run, {"pifsq", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PifsqRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pifsq::run, {"pifsq"})};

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
TEST_F(PifsqRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pifsq::run, {"pifsq", "--freq", "1", "--callsign", "q0cal", "--message", "hello"}),
                 std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
