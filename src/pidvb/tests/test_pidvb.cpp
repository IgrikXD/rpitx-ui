/**
 * @file test_pidvb.cpp
 * @brief Unit tests for the command line, the modes and the null packet of the digital television transmitter.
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
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "dvb_encoder.h"
#include "pidvb.h"

namespace {
    using pidvb::DvbMode;
    using pidvb::DvbParameters;
    using pidvb::modeName;
    using pidvb::nullPacket;
    using pidvb::TsPacket;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, DvbParameters& params) {
        auto argv{toArgv(arguments)};
        return pidvb::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PidvbParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the transport stream of a command line are stored as given.
 */
TEST_F(PidvbParseArgsTest, StoresTheFrequencyAndTheTransportStreamPath) {
    DvbParameters params;

    const ParseResult result{parseCommandLine({"pidvb", "--freq", "437e6", "--ts", "video.ts"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 437'000'000U);
    EXPECT_EQ(params.tsPath, "video.ts");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without the other options the stream is sent once as DVB-S with the code rate 1/2 at 125000 symbols a
 *        second.
 */
TEST_F(PidvbParseArgsTest, DefaultsToDvbSWithTheCodeRateOneHalfAt125000Symbols) {
    DvbParameters params;

    const ParseResult result{parseCommandLine({"pidvb", "--freq", "437e6", "--ts", "video.ts"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, DvbMode::DvbS);
    EXPECT_EQ(params.fec, "1/2");
    EXPECT_EQ(params.symbolRate, 125'000);
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the path of the transport stream.
 */
TEST_F(PidvbParseArgsTest, TakesTheTransportStreamFromStdin) {
    DvbParameters params;

    const ParseResult result{parseCommandLine({"pidvb", "--freq", "437e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the file to be sent again and again, and the symbol rate is read as a decimal number:
 *        a leading zero does not make it an octal one.
 */
TEST_F(PidvbParseArgsTest, StoresTheLoopRequestAndTheSymbolRateAsADecimalNumber) {
    DvbParameters params;

    const ParseResult result{parseCommandLine(
        {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--symbol-rate", "066000", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.symbolRate, 66'000);
    EXPECT_TRUE(params.loop);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit,
     *        with no input or with both, with an input that is no file, with a loop over stdin and with a
     *        standard the transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name = "MissingFrequency", .arguments = {"pidvb", "--ts", "video.ts"}, .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pidvb", "--freq", "437MHz", "--ts", "video.ts"},
                                       .expectedDiagnostic = "--freq"},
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
            RefusedCommandLineTestCase{.name      = "StandardTheTransmitterDoesNotHave",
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
    DvbParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PidvbRefusedCommandLineTest, ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        DvbMode expectedMode{};
        std::string_view expectedModeName;
    };

    /**
     * @brief Render a ModeTestCase as its name, the --mode value and the expected name for gtest listings and
     *        failure messages.
     */
    void PrintTo(const ModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The two --mode values, and one of them in upper case.
     */
    std::vector<ModeTestCase> makeModeTestCases() {
        return {
            ModeTestCase{
                .name = "DvbS", .modeValue = "dvb-s", .expectedMode = DvbMode::DvbS, .expectedModeName = "dvb-s"},
            ModeTestCase{
                .name = "DvbS2", .modeValue = "dvb-s2", .expectedMode = DvbMode::DvbS2, .expectedModeName = "dvb-s2"},
            ModeTestCase{.name             = "UpperCase",
                         .modeValue        = "DVB-S2",
                         .expectedMode     = DvbMode::DvbS2,
                         .expectedModeName = "dvb-s2"},
        };
    }
}  // namespace

class PidvbModeTest : public ::testing::TestWithParam<ModeTestCase> {};

/**
 * @brief Every --mode value selects its standard, whatever the case of its letters.
 */
TEST_P(PidvbModeTest, SelectsTheStandardOfTheValue) {
    const auto& testCase{GetParam()};
    DvbParameters params;

    const ParseResult result{parseCommandLine(
        {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

/**
 * @brief A standard is named by its --mode value.
 */
TEST_P(PidvbModeTest, NamesTheStandardByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(modeName(testCase.expectedMode), testCase.expectedModeName);
}

INSTANTIATE_TEST_SUITE_P(Modes, PidvbModeTest, ::testing::ValuesIn(makeModeTestCases()),
                         [](const ::testing::TestParamInfo<ModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CodeRateTestCase {
        std::string_view name;
        std::string_view mode;
        std::string_view fec;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a CodeRateTestCase as its name, the standard, the code rate and the expected outcome for
     *        gtest listings and failure messages.
     */
    void PrintTo(const CodeRateTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {mode=" << testCase.mode << ", fec=" << testCase.fec
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief The code rates of the two standards, and rates that only the other standard or neither has.
     *
     * DVB-S has the five rates of table 2 of EN 300 421; DVB-S2 the ten rates of table 5b of EN 302 307-1 for
     * short frames, which leaves out its rate 9/10.
     */
    std::vector<CodeRateTestCase> makeCodeRateTestCases() {
        return {
            CodeRateTestCase{.name = "DvbS1of2", .mode = "dvb-s", .fec = "1/2", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS2of3", .mode = "dvb-s", .fec = "2/3", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS3of4", .mode = "dvb-s", .fec = "3/4", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS5of6", .mode = "dvb-s", .fec = "5/6", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS7of8", .mode = "dvb-s", .fec = "7/8", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS1of4", .mode = "dvb-s", .fec = "1/4", .expectedAccepted = false},
            CodeRateTestCase{.name = "DvbS8of9", .mode = "dvb-s", .fec = "8/9", .expectedAccepted = false},
            CodeRateTestCase{.name = "DvbS21of4", .mode = "dvb-s2", .fec = "1/4", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS21of3", .mode = "dvb-s2", .fec = "1/3", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS22of5", .mode = "dvb-s2", .fec = "2/5", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS21of2", .mode = "dvb-s2", .fec = "1/2", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS23of5", .mode = "dvb-s2", .fec = "3/5", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS22of3", .mode = "dvb-s2", .fec = "2/3", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS23of4", .mode = "dvb-s2", .fec = "3/4", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS24of5", .mode = "dvb-s2", .fec = "4/5", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS25of6", .mode = "dvb-s2", .fec = "5/6", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS28of9", .mode = "dvb-s2", .fec = "8/9", .expectedAccepted = true},
            CodeRateTestCase{.name = "DvbS27of8", .mode = "dvb-s2", .fec = "7/8", .expectedAccepted = false},
            CodeRateTestCase{.name = "DvbS29of10", .mode = "dvb-s2", .fec = "9/10", .expectedAccepted = false},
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
    DvbParameters params;

    const ParseResult result{parseCommandLine({"pidvb",
                                               "--freq",
                                               "437e6",
                                               "--ts",
                                               "video.ts",
                                               "--mode",
                                               std::string{testCase.mode},
                                               "--fec",
                                               std::string{testCase.fec}},
                                              params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--fec") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(CodeRates, PidvbCodeRateTest, ::testing::ValuesIn(makeCodeRateTestCases()),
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
     * @brief Both ends of the 10000 - 250000 symbols a second of the transmitter and the rates just outside
     *        them.
     */
    std::vector<SymbolRateTestCase> makeSymbolRateTestCases() {
        return {
            SymbolRateTestCase{.name = "Minimum", .symbolRate = "10000", .expectedAccepted = true},
            SymbolRateTestCase{.name = "Maximum", .symbolRate = "250000", .expectedAccepted = true},
            SymbolRateTestCase{.name = "BelowTheMinimum", .symbolRate = "9999", .expectedAccepted = false},
            SymbolRateTestCase{.name = "AboveTheMaximum", .symbolRate = "250001", .expectedAccepted = false},
        };
    }
}  // namespace

class PidvbSymbolRateTest : public CapturedStreamsMixin<::testing::TestWithParam<SymbolRateTestCase>> {};

/**
 * @brief A symbol rate of 10000 - 250000 symbols a second is accepted; one outside is refused with a diagnostic
 *        that names --symbol-rate.
 */
TEST_P(PidvbSymbolRateTest, AcceptsOnlyTheSymbolRateRangeOfTheTransmitter) {
    const auto& testCase{GetParam()};
    DvbParameters params;

    const ParseResult result{parseCommandLine(
        {"pidvb", "--freq", "437e6", "--ts", "video.ts", "--symbol-rate", std::string{testCase.symbolRate}}, params)};

    EXPECT_EQ(result == ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--symbol-rate") == std::string_view::npos,
              testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(SymbolRateRange, PidvbSymbolRateTest, ::testing::ValuesIn(makeSymbolRateTestCases()),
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
    const TsPacket packet{nullPacket()};

    const std::vector<uint8_t> header{packet.begin(), packet.begin() + 4};
    EXPECT_EQ(header, (std::vector<uint8_t>{0x47, 0x1F, 0xFF, 0x10}));
    EXPECT_TRUE(std::ranges::all_of(std::span{packet}.subspan(4), [](uint8_t byte) { return byte == 0xFF; }));
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pidvb::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PidvbRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PidvbRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pidvb", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PidvbRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pidvb"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
