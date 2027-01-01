/**
 * @file test_piopera.cpp
 * @brief Unit tests for the command line and the modes of the Opera beacon transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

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
#include "piopera.h"

class PioperaParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the callsign of a command line are stored as given, without a diagnostic.
 */
TEST_F(PioperaParseArgsTest, StoresTheFrequencyAndTheCallsign) {
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piopera::parseArgs, {"piopera", "--freq", "434e6", "--callsign", "QA1ABC"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.callsign, "QA1ABC");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PioperaParseArgsTest, StoresTheCrystalError) {
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        piopera::parseArgs, {"piopera", "--freq", "434e6", "--callsign", "QA1ABC", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode the callsign is sent in the Op05 mode; without --ppm the crystal error stored for the board
 *        applies.
 */
TEST_F(PioperaParseArgsTest, DefaultsToTheOp05Mode) {
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piopera::parseArgs, {"piopera", "--freq", "434e6", "--callsign", "Q0CAL"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, piopera::OperaMode::Op05);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief The letters of the callsign are stored in upper case, the case they are sent in.
 */
TEST_F(PioperaParseArgsTest, StoresTheCallsignInUpperCase) {
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(piopera::parseArgs, {"piopera", "--freq", "434e6", "--callsign", "q0cal"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.callsign, "Q0CAL");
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
     * @brief Command lines the transmitter cannot run: without the frequency or the callsign, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with a callsign the code cannot
     *        carry and with a mode the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"piopera", "--callsign", "Q0CAL"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"piopera", "--freq", "434MHz", "--callsign", "Q0CAL"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"piopera", "--freq", "434e6", "--callsign", "QA1ABC", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"piopera", "--freq", "434e6", "--callsign", "QA1ABC", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingCallsign",
                                       .arguments          = {"piopera", "--freq", "434e6"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{.name               = "CallsignTheCodeCannotCarry",
                                       .arguments          = {"piopera", "--freq", "434e6", "--callsign", "Q0CALL"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", "op3"},
                .expectedDiagnostic = "--mode: op3 not in {op05,op1,op2,op4,op8,op16,op32}"},
        };
    }
}  // namespace

class PioperaRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PioperaRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(piopera::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PioperaRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct OperaModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        piopera::OperaMode expectedMode{};
        uint32_t expectedSymbolMs{};
    };

    /**
     * @brief Render an OperaModeTestCase as its name and the expected symbol duration for gtest listings and
     *        failure messages.
     */
    void PrintTo(const OperaModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedSymbolMs=" << testCase.expectedSymbolMs << "}";
    }

    /**
     * @brief The seven Opera modes and op4 in upper case: a symbol lasts 256 ms times the number of the mode
     *        (0.5 for Op05).
     */
    std::vector<OperaModeTestCase> makeOperaModeTestCases() {
        return {
            OperaModeTestCase{
                .name = "Op05", .modeValue = "op05", .expectedMode = piopera::OperaMode::Op05, .expectedSymbolMs = 128},
            OperaModeTestCase{
                .name = "Op1", .modeValue = "op1", .expectedMode = piopera::OperaMode::Op1, .expectedSymbolMs = 256},
            OperaModeTestCase{
                .name = "Op2", .modeValue = "op2", .expectedMode = piopera::OperaMode::Op2, .expectedSymbolMs = 512},
            OperaModeTestCase{
                .name = "Op4", .modeValue = "op4", .expectedMode = piopera::OperaMode::Op4, .expectedSymbolMs = 1'024},
            OperaModeTestCase{
                .name = "Op8", .modeValue = "op8", .expectedMode = piopera::OperaMode::Op8, .expectedSymbolMs = 2'048},
            OperaModeTestCase{.name             = "Op16",
                              .modeValue        = "op16",
                              .expectedMode     = piopera::OperaMode::Op16,
                              .expectedSymbolMs = 4'096},
            OperaModeTestCase{.name             = "Op32",
                              .modeValue        = "op32",
                              .expectedMode     = piopera::OperaMode::Op32,
                              .expectedSymbolMs = 8'192},
            OperaModeTestCase{.name             = "UpperCase",
                              .modeValue        = "OP4",
                              .expectedMode     = piopera::OperaMode::Op4,
                              .expectedSymbolMs = 1'024},
        };
    }
}  // namespace

class PioperaModeTest : public ::testing::TestWithParam<OperaModeTestCase> {};

/**
 * @brief Every --mode value, in either case of its letters, selects the symbol duration of its mode.
 */
TEST_P(PioperaModeTest, SelectsTheSymbolDurationOfTheMode) {
    const auto& testCase{GetParam()};
    piopera::OperaParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        piopera::parseArgs,
        {"piopera", "--freq", "434e6", "--callsign", "Q0CAL", "--mode", std::string{testCase.modeValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
    EXPECT_EQ(rpitx::cli::rowOf(piopera::OPERA_MODES, params.mode).symbolMs, testCase.expectedSymbolMs);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PioperaModeTest, ::testing::ValuesIn(makeOperaModeTestCases()),
                         [](const ::testing::TestParamInfo<OperaModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A symbol lasts as many samples of the 1 kHz DMA rate as it has milliseconds.
 */
TEST(PioperaSamplesPerSymbolTest, GivesASymbolASampleForEveryMillisecond) {
    constexpr piopera::OperaModeSpec mode{.name = "op2", .value = piopera::OperaMode::Op2, .symbolMs = 512};

    EXPECT_EQ(piopera::samplesPerSymbol(mode), 512U);
}

class PioperaRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PioperaRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(piopera::run, {"piopera", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PioperaRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(piopera::run, {"piopera"})};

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
TEST_F(PioperaRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(piopera::run, {"piopera", "--freq", "1", "--callsign", "Q0CAL"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
