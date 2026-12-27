/**
 * @file test_pidvb.cpp
 * @brief Unit tests for the command line, the modes and the null packet of the digital television (DVB-S / DVB-S2)
 *        transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "active_transmitter.h"
#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "command_line.h"
#include "dvb_encoder.h"
#include "pidvb.h"

class PidvbParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the transport stream of a command line are stored as given,
 *        without a diagnostic: stdin is not read.
 */
TEST_F(PidvbParseArgsTest, StoresTheFrequencyAndTheTransportStreamPath) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 437'000'000U);
    EXPECT_EQ(params.tsPath, "video.ts");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PidvbParseArgsTest, StoresTheCrystalError) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode, --fec, --symbol-rate and --loop the stream is sent once as DVB-S with the code rate 1/2 at
 *        125000 symbols a second; without --ppm the crystal error stored for the board applies.
 */
TEST_F(PidvbParseArgsTest, DefaultsToDvbSWithTheCodeRateOneHalfAt125000Symbols) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pidvb::DvbMode::DvbS);
    EXPECT_EQ(params.fec, "1/2");
    EXPECT_EQ(params.symbolRate, 125'000);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the transport stream.
 */
TEST_F(PidvbParseArgsTest, TakesTheTransportStreamFromStdin) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the file to be sent again and again.
 */
TEST_F(PidvbParseArgsTest, StoresTheLoopRequest) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The symbol rate is read as a decimal number: a leading zero does not make it an octal one.
 *
 * 066000 as an octal number would be 27648, a symbol rate the transmitter has as well.
 */
TEST_F(PidvbParseArgsTest, ReadsTheSymbolRateAsADecimalNumber) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--symbol-rate", "066000"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.symbolRate, 66'000);
}

/**
 * @brief The --mode value is read in either case of its letters.
 */
TEST_F(PidvbParseArgsTest, ReadsTheModeInEitherCaseOfItsLetters) {
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pidvb::parseArgs, {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--mode", "DVB-S2"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pidvb::DvbMode::DvbS2);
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
     *        regular file, with a loop over stdin and with a standard the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name = "MissingFrequency", .arguments = {"pidvb", "--ts", "video.ts"}, .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pidvb", "--freq", "437MHz", "--ts", "video.ts"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name      = "CrystalErrorBeyondTheCorrectedRange",
                                       .arguments = {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--ppm", "200.5"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name      = "CrystalErrorInHexadecimal",
                                       .arguments = {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--ppm", "0x10"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "NoInput", .arguments = {"pidvb", "--freq", "437e6"}, .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "InputThatIsADevice",
                                       .arguments          = {"pidvb", "--freq", "437e6", "--ts", "/dev/null"},
                                       .expectedDiagnostic = "--ts"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pidvb", "--freq", "437e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{.name      = "UnknownMode",
                                       .arguments = {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--mode", "dvb-t"},
                                       .expectedDiagnostic = "--mode"},
        };
    }
}  // namespace

class PidvbRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PidvbRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pidvb::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PidvbRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct DvbModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pidvb::DvbMode expectedMode{};
        std::string_view expectedModeName;
    };

    /**
     * @brief Render a DvbModeTestCase as its name, the --mode value and the expected name for gtest listings and
     *        failure messages.
     */
    void PrintTo(const DvbModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The two --mode values.
     */
    std::vector<DvbModeTestCase> makeDvbModeTestCases() {
        return {
            DvbModeTestCase{.name             = "DvbS",
                            .modeValue        = "dvb-s",
                            .expectedMode     = pidvb::DvbMode::DvbS,
                            .expectedModeName = "dvb-s"},
            DvbModeTestCase{.name             = "DvbS2",
                            .modeValue        = "dvb-s2",
                            .expectedMode     = pidvb::DvbMode::DvbS2,
                            .expectedModeName = "dvb-s2"},
        };
    }
}  // namespace

class PidvbModeTest : public ::testing::TestWithParam<DvbModeTestCase> {};

/**
 * @brief Every --mode value selects its standard.
 */
TEST_P(PidvbModeTest, SelectsTheStandardOfTheValue) {
    const auto& testCase{GetParam()};
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pidvb::parseArgs,
                         {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--mode", std::string{testCase.modeValue}},
                         params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A standard is named by its --mode value.
 */
TEST_P(PidvbModeTest, NamesTheStandardByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(pidvb::modeName(testCase.expectedMode), testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PidvbModeTest, ::testing::ValuesIn(makeDvbModeTestCases()),
                         [](const ::testing::TestParamInfo<DvbModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CodeRateTestCase {
        std::string_view name;
        std::string_view modeValue;
        std::string_view fecValue;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a CodeRateTestCase as its name, the standard, the code rate and the expected outcome for
     *        gtest listings and failure messages.
     */
    void PrintTo(const CodeRateTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {modeValue=" << testCase.modeValue
            << ", fecValue=" << testCase.fecValue << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief A code rate each standard alone has, and rates that only the other standard or neither has.
     *
     * DVB-S has the five rates of table 2 of EN 300 421; DVB-S2 the ten rates of table 5b of EN 302 307-1 for
     * short frames, which leaves out its rate 9/10.
     */
    std::vector<CodeRateTestCase> makeCodeRateTestCases() {
        return {
            CodeRateTestCase{.name = "DvbSRate7of8", .modeValue = "dvb-s", .fecValue = "7/8", .expectedAccepted = true},
            CodeRateTestCase{
                .name = "DvbSRate1of4", .modeValue = "dvb-s", .fecValue = "1/4", .expectedAccepted = false},
            CodeRateTestCase{
                .name = "DvbSRate8of9", .modeValue = "dvb-s", .fecValue = "8/9", .expectedAccepted = false},
            CodeRateTestCase{
                .name = "DvbS2Rate1of4", .modeValue = "dvb-s2", .fecValue = "1/4", .expectedAccepted = true},
            CodeRateTestCase{
                .name = "DvbS2Rate7of8", .modeValue = "dvb-s2", .fecValue = "7/8", .expectedAccepted = false},
            CodeRateTestCase{
                .name = "DvbS2Rate9of10", .modeValue = "dvb-s2", .fecValue = "9/10", .expectedAccepted = false},
        };
    }
}  // namespace

class PidvbCodeRateTest : public CapturedStreamsMixin<::testing::TestWithParam<CodeRateTestCase>> {};

/**
 * @brief A code rate of the chosen standard is accepted; one it does not have is refused with a diagnostic that
 *        names --fec.
 */
TEST_P(PidvbCodeRateTest, AcceptsOnlyTheCodeRatesOfTheStandard) {
    const auto& testCase{GetParam()};
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pidvb::parseArgs,
                                                          {"pidvb",
                                                           "--freq",
                                                           "437e6",
                                                           "--ts",
                                                           "video.ts",
                                                           "--mode",
                                                           std::string{testCase.modeValue},
                                                           "--fec",
                                                           std::string{testCase.fecValue}},
                                                          params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--fec") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(FecValues, PidvbCodeRateTest, ::testing::ValuesIn(makeCodeRateTestCases()),
                         [](const ::testing::TestParamInfo<CodeRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SymbolRateTestCase {
        std::string_view name;
        std::string_view symbolRate;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a SymbolRateTestCase as its name, the symbol rate and the expected outcome for gtest
     *        listings and failure messages.
     */
    void PrintTo(const SymbolRateTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {symbolRate=" << testCase.symbolRate
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 10000 - 250000 symbols a second of the transmitter, the rates just outside them and
     *        one that is not a whole number.
     */
    std::vector<SymbolRateTestCase> makeSymbolRateTestCases() {
        return {
            SymbolRateTestCase{.name = "Minimum", .symbolRate = "10000", .expectedAccepted = true},
            SymbolRateTestCase{.name = "Maximum", .symbolRate = "250000", .expectedAccepted = true},
            SymbolRateTestCase{.name = "BelowTheMinimum", .symbolRate = "9999", .expectedAccepted = false},
            SymbolRateTestCase{.name = "AboveTheMaximum", .symbolRate = "250001", .expectedAccepted = false},
            SymbolRateTestCase{.name = "Fractional", .symbolRate = "125000.5", .expectedAccepted = false},
        };
    }
}  // namespace

class PidvbSymbolRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SymbolRateTestCase>> {};

/**
 * @brief A whole symbol rate of 10000 - 250000 symbols a second is accepted; any other is refused with a
 *        diagnostic that names --symbol-rate.
 */
TEST_P(PidvbSymbolRateTest, AcceptsOnlyTheSymbolRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    pidvb::DvbParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pidvb::parseArgs,
        {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--symbol-rate", std::string{testCase.symbolRate}},
        params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--symbol-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PidvbSymbolRateTest, ::testing::ValuesIn(makeSymbolRateTestCases()),
                         [](const ::testing::TestParamInfo<SymbolRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The null packet is the one of the MPEG transport stream: the sync byte, the packet identifier 8191
 *        with no flag set, a payload without adaptation field at the continuity count 0, and stuffing bytes.
 *
 * Bytes 2 and 3 hold three flags and the 13 bits of the identifier, 1FFF hex; byte 4 the scrambling control 00,
 * the adaptation field control 01 and the continuity counter 0000.
 */
TEST(PidvbNullPacketTest, IsTheNullPacketOfTheTransportStream) {
    const pidvb::TsPacket packet{pidvb::nullPacket()};

    const std::vector<uint8_t> header{packet.begin(), packet.begin() + 4};
    EXPECT_EQ(header, (std::vector<uint8_t>{0x47, 0x1F, 0xFF, 0x10}));
    EXPECT_TRUE(std::ranges::all_of(std::span{packet}.subspan(4), [](uint8_t byte) { return byte == 0xFF; }));
}

class PidvbRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PidvbRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pidvb::run, {"pidvb", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PidvbRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pidvb::run, {"pidvb"})};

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
TEST_F(PidvbRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pidvb::run, {"pidvb", "--freq", "1", "--ts", "video.ts"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
