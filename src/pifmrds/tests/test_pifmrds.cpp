/**
 * @file test_pifmrds.cpp
 * @brief Unit tests for the command line and the pre-emphasis presets of the wide-band FM with RDS transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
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
#include "command_line.h"
#include "pifmrds.h"

namespace {
    /**
     * @brief Drive parseArgs with the command line of a transmission of a file and one more option.
     */
    rpitx::cli::ParseResult parseWithOption(std::string_view option, std::string_view value,
                                            pifmrds::FmRdsParameters& params) {
        return parseCommandLine(
            pifmrds::parseArgs,
            {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", std::string{option}, std::string{value}},
            params);
    }
}  // namespace

class PifmrdsParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifmrds::parseArgs, {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 100'100'000U);
    EXPECT_EQ(params.audioPath, "music.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheCrystalError) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifmrds::parseArgs, {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --rds-pi, --rds-ps and --rds-rt the programme is identified as 1234 hex, named "rpitx-ui" and
 *        described by the text of the transmitter; without --pre-emphasis and --loop the audio is sent once with 50 us;
 *        without --ppm the crystal error stored for the board applies.
 */
TEST_F(PifmrdsParseArgsTest, DefaultsToTheProgrammeOfTheTransmitterSentOnceWithFiftyMicroseconds) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifmrds::parseArgs, {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.pi, 0x1234);
    EXPECT_EQ(params.ps, "rpitx-ui");
    EXPECT_EQ(params.rt, "rpitx-ui Broadcast WFM with RDS");
    EXPECT_EQ(params.preEmph, pifmrds::PreEmphasisMode::Eu50);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PifmrdsParseArgsTest, TakesTheAudioFromStdin) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifmrds::parseArgs, {"pifmrds", "--freq", "100.1e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifmrds::parseArgs, {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The name, of the eight characters its field holds, and the text of the programme are stored as given,
 *        the characters \ _ | $ of the RDS character set included.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheNameAndTheTextOfTheProgramme) {
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifmrds::parseArgs,
                                                          {"pifmrds",
                                                           "--freq",
                                                           "100.1e6",
                                                           "--audio",
                                                           "music.wav",
                                                           "--rds-ps",
                                                           "Q0CAL\\_|",
                                                           "--rds-rt",
                                                           "On the air: Q0CAL (5 W, $0)"},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.ps, "Q0CAL\\_|");
    EXPECT_EQ(params.rt, "On the air: Q0CAL (5 W, $0)");
}

/**
 * @brief A text of 64 characters fills its field and is stored whole.
 */
TEST_F(PifmrdsParseArgsTest, StoresATextOfTheLargestLength) {
    constexpr std::string_view longestText{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-"};
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseWithOption("--rds-rt", longestText, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.rt, longestText);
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
     *        crystal error beyond 200 ppm or in hexadecimal, with no audio source or with both, with audio that is no
     *        regular file, with a loop over stdin and with a pre-emphasis FM broadcasting does not use.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pifmrds", "--audio", "music.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pifmrds", "--freq", "100.1MHz", "--audio", "music.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "NoAudioSource",
                                       .arguments          = {"pifmrds", "--freq", "100.1e6"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name      = "FileAndStdin",
                                       .arguments = {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--stdin"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "AudioThatIsADevice",
                                       .arguments          = {"pifmrds", "--freq", "100.1e6", "--audio", "/dev/null"},
                                       .expectedDiagnostic = "--audio"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pifmrds", "--freq", "100.1e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{
                .name               = "UnknownPreEmphasis",
                .arguments          = {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--pre-emphasis", "25"},
                .expectedDiagnostic = "--pre-emphasis"},
        };
    }
}  // namespace

class PifmrdsRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PifmrdsRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifmrds::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PifmrdsRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct PiCodeTestCase {
        std::string_view name;
        std::string_view piValue;
        uint16_t expectedPi{};
    };

    /**
     * @brief Render a PiCodeTestCase as its name, the --rds-pi value and the expected code for gtest listings and
     *        failure messages.
     */
    void PrintTo(const PiCodeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {piValue=" << testCase.piValue << ", expectedPi=" << testCase.expectedPi << "}";
    }

    /**
     * @brief PI codes of one to four hexadecimal digits in either letter case, with and without the 0x prefix.
     */
    std::vector<PiCodeTestCase> makePiCodeTestCases() {
        return {
            PiCodeTestCase{.name = "FourDigits", .piValue = "D3C5", .expectedPi = 0xD3C5},
            PiCodeTestCase{.name = "OneDigit", .piValue = "7", .expectedPi = 0x0007},
            PiCodeTestCase{.name = "LowerCaseWithPrefix", .piValue = "0x12ab", .expectedPi = 0x12AB},
            PiCodeTestCase{.name = "UpperCasePrefix", .piValue = "0XFFFF", .expectedPi = 0xFFFF},
            PiCodeTestCase{.name = "Zero", .piValue = "0", .expectedPi = 0x0000},
        };
    }
}  // namespace

class PifmrdsPiCodeTest : public ::testing::TestWithParam<PiCodeTestCase> {};

/**
 * @brief A PI code of one to four hexadecimal digits is stored as the 16-bit code it writes.
 */
TEST_P(PifmrdsPiCodeTest, StoresThePiCodeOfItsHexadecimalDigits) {
    const auto& testCase{GetParam()};
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseWithOption("--rds-pi", testCase.piValue, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.pi, testCase.expectedPi);
}

INSTANTIATE_TEST_SUITE_P(Spellings, PifmrdsPiCodeTest, ::testing::ValuesIn(makePiCodeTestCases()),
                         [](const ::testing::TestParamInfo<PiCodeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RefusedRdsOptionTestCase {
        std::string_view name;
        std::string_view option;
        std::string_view value;
    };

    /**
     * @brief Render a RefusedRdsOptionTestCase as its name, the option and its value for gtest listings and
     *        failure messages.
     */
    void PrintTo(const RefusedRdsOptionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {option=" << testCase.option << ", value=" << testCase.value << "}";
    }

    /**
     * @brief RDS options the transmitter refuses.
     *
     * A PI code is 16 bits: one to four hexadecimal digits, also when a fifth is a leading zero. The name has
     * eight characters and the text 64 (EN 50067:1998 3.1.5.1, 3.1.5.3); both are sent in the character set of
     * figure E.1, where ^ ` ~ are other characters than in ASCII and [ ] { } do not exist; control characters
     * and characters beyond ASCII have no place in it either.
     */
    std::vector<RefusedRdsOptionTestCase> makeRefusedRdsOptionTestCases() {
        return {
            RefusedRdsOptionTestCase{.name = "EmptyPi", .option = "--rds-pi", .value = ""},
            RefusedRdsOptionTestCase{.name = "PiOfFiveDigits", .option = "--rds-pi", .value = "01234"},
            RefusedRdsOptionTestCase{.name = "PiOfFiveDigitsWithPrefix", .option = "--rds-pi", .value = "0x01234"},
            RefusedRdsOptionTestCase{.name = "PiOfThePrefixAlone", .option = "--rds-pi", .value = "0x"},
            RefusedRdsOptionTestCase{.name = "PiWithALetterBeyondF", .option = "--rds-pi", .value = "G123"},
            RefusedRdsOptionTestCase{.name = "PiWithASign", .option = "--rds-pi", .value = "+123"},
            RefusedRdsOptionTestCase{.name = "EmptyName", .option = "--rds-ps", .value = ""},
            RefusedRdsOptionTestCase{.name = "NameOfNineCharacters", .option = "--rds-ps", .value = "RADIO Q0C"},
            RefusedRdsOptionTestCase{.name = "NameWithAnOpeningBracket", .option = "--rds-ps", .value = "A[B"},
            RefusedRdsOptionTestCase{.name = "NameWithAClosingBracket", .option = "--rds-ps", .value = "A]B"},
            RefusedRdsOptionTestCase{.name = "NameWithACaret", .option = "--rds-ps", .value = "A^B"},
            RefusedRdsOptionTestCase{.name = "NameWithAGraveAccent", .option = "--rds-ps", .value = "A`B"},
            RefusedRdsOptionTestCase{.name = "NameWithAnOpeningBrace", .option = "--rds-ps", .value = "A{B"},
            RefusedRdsOptionTestCase{.name = "NameWithAClosingBrace", .option = "--rds-ps", .value = "A}B"},
            RefusedRdsOptionTestCase{.name = "NameWithATilde", .option = "--rds-ps", .value = "A~B"},
            RefusedRdsOptionTestCase{
                .name = "NameWithALetterBeyondAscii", .option = "--rds-ps", .value = "caf\xC3\xA9"},
            RefusedRdsOptionTestCase{.name = "NameWithATabulator", .option = "--rds-ps", .value = "A\tB"},
            RefusedRdsOptionTestCase{.name = "EmptyText", .option = "--rds-rt", .value = ""},
            RefusedRdsOptionTestCase{.name   = "TextOfSixtyFiveCharacters",
                                     .option = "--rds-rt",
                                     .value  = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-*"},
            RefusedRdsOptionTestCase{.name = "TextWithATilde", .option = "--rds-rt", .value = "about ~5 W"},
        };
    }
}  // namespace

class PifmrdsRefusedRdsOptionTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedRdsOptionTestCase>> {};

/**
 * @brief An RDS option whose value the standard has no place for is refused with a diagnostic that names it.
 */
TEST_P(PifmrdsRefusedRdsOptionTest, NamesTheRdsOptionAtFault) {
    const auto& testCase{GetParam()};
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseWithOption(testCase.option, testCase.value, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.option), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PifmrdsRefusedRdsOptionTest,
                         ::testing::ValuesIn(makeRefusedRdsOptionTestCases()),
                         [](const ::testing::TestParamInfo<RefusedRdsOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct PreEmphasisTestCase {
        std::string_view name;
        std::string_view preEmphasisValue;
        pifmrds::PreEmphasisMode expectedMode{};
        float expectedTau{};
    };

    /**
     * @brief Render a PreEmphasisTestCase as its name, the --pre-emphasis value and the expected time constant
     *        for gtest listings and failure messages.
     */
    void PrintTo(const PreEmphasisTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {preEmphasisValue=" << testCase.preEmphasisValue
            << ", expectedTau=" << testCase.expectedTau << "}";
    }

    /**
     * @brief The two pre-emphasis time constants of FM broadcasting in microseconds: 50 in Europe and most of the
     *        world, 75 in most of the Americas and in some countries of Africa and Asia.
     */
    std::vector<PreEmphasisTestCase> makePreEmphasisTestCases() {
        return {
            PreEmphasisTestCase{.name             = "FiftyMicroseconds",
                                .preEmphasisValue = "50",
                                .expectedMode     = pifmrds::PreEmphasisMode::Eu50,
                                .expectedTau      = 50e-6F},
            PreEmphasisTestCase{.name             = "SeventyFiveMicroseconds",
                                .preEmphasisValue = "75",
                                .expectedMode     = pifmrds::PreEmphasisMode::Us75,
                                .expectedTau      = 75e-6F},
        };
    }
}  // namespace

class PifmrdsPreEmphasisTest : public ::testing::TestWithParam<PreEmphasisTestCase> {};

/**
 * @brief Every --pre-emphasis value selects its preset.
 */
TEST_P(PifmrdsPreEmphasisTest, SelectsThePresetOfTheValue) {
    const auto& testCase{GetParam()};
    pifmrds::FmRdsParameters params;

    const rpitx::cli::ParseResult result{parseWithOption("--pre-emphasis", testCase.preEmphasisValue, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.preEmph, testCase.expectedMode);
}

/**
 * @brief A preset stands for its time constant in seconds.
 */
TEST_P(PifmrdsPreEmphasisTest, GivesThePresetItsTimeConstant) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(pifmrds::preEmphasisTauFor(testCase.expectedMode), testCase.expectedTau);
}

/**
 * @brief A preset is named by its --pre-emphasis value.
 */
TEST_P(PifmrdsPreEmphasisTest, NamesThePresetByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{pifmrds::preEmphasisName(testCase.expectedMode)}, testCase.preEmphasisValue);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PifmrdsPreEmphasisTest, ::testing::ValuesIn(makePreEmphasisTestCases()),
                         [](const ::testing::TestParamInfo<PreEmphasisTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PifmrdsRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifmrdsRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pifmrds::run, {"pifmrds", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PifmrdsRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pifmrds::run, {"pifmrds"})};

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
TEST_F(PifmrdsRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pifmrds::run, {"pifmrds", "--freq", "1", "--audio", "music.wav"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
