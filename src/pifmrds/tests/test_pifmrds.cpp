/**
 * @file test_pifmrds.cpp
 * @brief Unit tests for the command line and the pre-emphasis presets of the FM broadcast transmitter with RDS.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pifmrds.h"

namespace {
    using pifmrds::FmRdsParameters;
    using pifmrds::PreEmphasisMode;
    using pifmrds::preEmphasisName;
    using pifmrds::preEmphasisTauFor;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, FmRdsParameters& params) {
        auto argv{toArgv(arguments)};
        return pifmrds::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Drive parseArgs with the command line of a transmission of a file and one more option.
     */
    ParseResult parseWithOption(std::string_view option, std::string_view value, FmRdsParameters& params) {
        return parseCommandLine(
            {"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", std::string{option}, std::string{value}}, params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PifmrdsParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the path of the audio file of a command line are stored as given.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheFrequencyAndTheAudioPath) {
    FmRdsParameters params;

    const ParseResult result{parseCommandLine({"pifmrds", "--freq", "100.1e6", "--audio", "music.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 100'100'000U);
    EXPECT_EQ(params.audioPath, "music.wav");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without the RDS options the programme is identified as 1234 hex, named "rpitx-ui" and described by the
 *        text of the transmitter; without --pre-emphasis and --loop the audio is sent once with 50 us.
 */
TEST_F(PifmrdsParseArgsTest, DefaultsToTheProgrammeOfTheTransmitterSentOnceWithFiftyMicroseconds) {
    FmRdsParameters params;

    const ParseResult result{parseCommandLine({"pifmrds", "--freq", "100.1e6", "--audio", "music.wav"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.pi, 0x1234);
    EXPECT_EQ(params.ps, "rpitx-ui");
    EXPECT_EQ(params.rt, "rpitx-ui Broadcast WFM with RDS");
    EXPECT_EQ(params.preEmph, PreEmphasisMode::Eu50);
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the path of the audio file.
 */
TEST_F(PifmrdsParseArgsTest, TakesTheAudioFromStdin) {
    FmRdsParameters params;

    const ParseResult result{parseCommandLine({"pifmrds", "--freq", "100.1e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the audio file to be sent again and again.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheLoopRequestForAnAudioFile) {
    FmRdsParameters params;

    const ParseResult result{
        parseCommandLine({"pifmrds", "--freq", "100.1e6", "--audio", "music.wav", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The name and the text of the programme are stored as given, the characters \ _ | of the RDS character
 *        set included.
 */
TEST_F(PifmrdsParseArgsTest, StoresTheNameAndTheTextOfTheProgramme) {
    FmRdsParameters params;

    const ParseResult result{parseCommandLine({"pifmrds",
                                               "--freq",
                                               "100.1e6",
                                               "--audio",
                                               "music.wav",
                                               "--rds-ps",
                                               "Q0CAL\\_|",
                                               "--rds-rt",
                                               "On the air: Q0CAL (5 W)"},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.ps, "Q0CAL\\_|");
    EXPECT_EQ(params.rt, "On the air: Q0CAL (5 W)");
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that is no number of
     *        hertz, with no audio source or with both, with audio that is no file, with a loop over stdin and
     *        with a pre-emphasis FM broadcasting does not use.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pifmrds", "--audio", "music.wav"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pifmrds", "--freq", "100.1MHz", "--audio", "music.wav"},
                                       .expectedDiagnostic = "--freq"},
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
                .name               = "PreEmphasisOfAnotherTimeConstant",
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
    FmRdsParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PifmrdsRefusedCommandLineTest,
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
    FmRdsParameters params;

    const ParseResult result{parseWithOption("--rds-pi", testCase.piValue, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.pi, testCase.expectedPi);
}

INSTANTIATE_TEST_SUITE_P(PiCodes, PifmrdsPiCodeTest, ::testing::ValuesIn(makePiCodeTestCases()),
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
     * A PI code is 16 bits: at most four hexadecimal digits. The name has eight characters and the text 64
     * (EN 50067:1998 3.1.5.1, 3.1.5.3); both are sent in the character set of figure E.1, where $ ^ ` ~ are
     * other characters than in ASCII and [ ] { } do not exist, and which a character beyond ASCII would not
     * reach in one byte.
     */
    std::vector<RefusedRdsOptionTestCase> makeRefusedRdsOptionTestCases() {
        return {
            RefusedRdsOptionTestCase{.name = "PiOfFiveDigits", .option = "--rds-pi", .value = "12345"},
            RefusedRdsOptionTestCase{.name = "PiOfFiveDigitsWithPrefix", .option = "--rds-pi", .value = "0x12345"},
            RefusedRdsOptionTestCase{.name = "PiOfThePrefixAlone", .option = "--rds-pi", .value = "0x"},
            RefusedRdsOptionTestCase{.name = "PiWithALetterBeyondF", .option = "--rds-pi", .value = "G123"},
            RefusedRdsOptionTestCase{.name = "PiWithASign", .option = "--rds-pi", .value = "+123"},
            RefusedRdsOptionTestCase{.name = "EmptyName", .option = "--rds-ps", .value = ""},
            RefusedRdsOptionTestCase{.name = "NameOfNineCharacters", .option = "--rds-ps", .value = "RADIO Q0C"},
            RefusedRdsOptionTestCase{.name = "NameWithADollarSign", .option = "--rds-ps", .value = "A$B"},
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
    FmRdsParameters params;

    const ParseResult result{parseWithOption(testCase.option, testCase.value, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.option), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(RdsOptions, PifmrdsRefusedRdsOptionTest, ::testing::ValuesIn(makeRefusedRdsOptionTestCases()),
                         [](const ::testing::TestParamInfo<RefusedRdsOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A name of eight characters and a text of 64 fill their fields and are stored whole.
 */
TEST_F(PifmrdsParseArgsTest, StoresANameAndATextOfTheLargestLength) {
    constexpr std::string_view longestText{"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-"};
    FmRdsParameters params;

    const ParseResult result{parseCommandLine({"pifmrds",
                                               "--freq",
                                               "100.1e6",
                                               "--audio",
                                               "music.wav",
                                               "--rds-ps",
                                               "RADIO Q0",
                                               "--rds-rt",
                                               std::string{longestText}},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.ps, "RADIO Q0");
    EXPECT_EQ(params.rt, longestText);
}

namespace {
    struct PreEmphasisTestCase {
        std::string_view name;
        std::string_view preEmphasisValue;
        PreEmphasisMode expectedMode{};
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
     *        world, 75 in the Americas.
     */
    std::vector<PreEmphasisTestCase> makePreEmphasisTestCases() {
        return {
            PreEmphasisTestCase{.name             = "FiftyMicroseconds",
                                .preEmphasisValue = "50",
                                .expectedMode     = PreEmphasisMode::Eu50,
                                .expectedTau      = 50e-6F},
            PreEmphasisTestCase{.name             = "SeventyFiveMicroseconds",
                                .preEmphasisValue = "75",
                                .expectedMode     = PreEmphasisMode::Us75,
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
    FmRdsParameters params;

    const ParseResult result{parseWithOption("--pre-emphasis", testCase.preEmphasisValue, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.preEmph, testCase.expectedMode);
}

/**
 * @brief A preset stands for its time constant in seconds.
 */
TEST_P(PifmrdsPreEmphasisTest, GivesThePresetItsTimeConstant) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(preEmphasisTauFor(testCase.expectedMode), testCase.expectedTau);
}

/**
 * @brief A preset is named by its --pre-emphasis value.
 */
TEST_P(PifmrdsPreEmphasisTest, NamesThePresetByItsValue) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(std::string_view{preEmphasisName(testCase.expectedMode)}, testCase.preEmphasisValue);
}

INSTANTIATE_TEST_SUITE_P(TimeConstants, PifmrdsPreEmphasisTest, ::testing::ValuesIn(makePreEmphasisTestCases()),
                         [](const ::testing::TestParamInfo<PreEmphasisTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pifmrds::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PifmrdsRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifmrdsRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pifmrds", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PifmrdsRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pifmrds"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
