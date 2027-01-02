/**
 * @file test_pipocsag.cpp
 * @brief Unit tests for the command line and the frequency shift keying of the POCSAG pager transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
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
#include "pipocsag.h"

class PipocsagParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every option of a complete command line is stored as given, without a diagnostic.
 */
TEST_F(PipocsagParseArgsTest, StoresTheCallAsGiven) {
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pipocsag::parseArgs,
                                                          {"pipocsag",
                                                           "--freq",
                                                           "434e6",
                                                           "--address",
                                                           "1234567",
                                                           "--message",
                                                           "12-34",
                                                           "--mode",
                                                           "2400",
                                                           "--type",
                                                           "numeric",
                                                           "--function",
                                                           "c",
                                                           "--invert"},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.address, 1'234'567U);
    EXPECT_EQ(params.message, "12-34");
    EXPECT_EQ(params.mode, pipocsag::PocsagMode::Pocsag2400);
    EXPECT_EQ(params.type, pipocsag::MessageType::Numeric);
    EXPECT_EQ(params.function, pipocsag::Function::C);
    EXPECT_TRUE(params.invert);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PipocsagParseArgsTest, StoresTheCrystalError) {
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pipocsag::parseArgs,
        {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--ppm", "-12.5"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode, --type, --function and --invert the call is an alphanumeric message for function D at
 *        512 bit/s with the tones not swapped; without --ppm the crystal error stored for the board applies.
 */
TEST_F(PipocsagParseArgsTest, DefaultsToAnAlphanumericCallOfPocsag512) {
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pipocsag::parseArgs, {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pipocsag::PocsagMode::Pocsag512);
    EXPECT_EQ(params.type, pipocsag::MessageType::Alphanumeric);
    EXPECT_EQ(params.function, pipocsag::Function::D);
    EXPECT_FALSE(params.invert);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief An address with leading zeros is read as a decimal number, not as an octal one.
 *
 * Pager addresses are written with seven digits; 0704472 as an octal number would be 231 738.
 */
TEST_F(PipocsagParseArgsTest, ReadsAnAddressWithLeadingZerosAsDecimal) {
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pipocsag::parseArgs, {"pipocsag", "--freq", "434e6", "--address", "0704472", "--type", "tone-only"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.address, 704'472U);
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
     * @brief Command lines the transmitter cannot run: without the frequency or the address, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with an address no pager can have
     *        or not written in decimal digits, with a value outside the tables of --mode, --type and --function, and
     *        with a message that does not fit the type.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pipocsag", "--address", "1234567", "--message", "Hello"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "FrequencyWithAUnit",
                .arguments          = {"pipocsag", "--freq", "434MHz", "--address", "1234567", "--message", "Hello"},
                .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorBeyondTheCorrectedRange",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name = "CrystalErrorInHexadecimal",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingAddress",
                                       .arguments          = {"pipocsag", "--freq", "434e6", "--message", "Hello"},
                                       .expectedDiagnostic = "--address"},
            RefusedCommandLineTestCase{
                .name               = "AddressOfTheIdleCodeword",
                .arguments          = {"pipocsag", "--freq", "434e6", "--address", "2007664", "--message", "Hello"},
                .expectedDiagnostic = "--address"},
            RefusedCommandLineTestCase{
                .name               = "HexadecimalAddress",
                .arguments          = {"pipocsag", "--freq", "434e6", "--address", "0x12D687", "--message", "Hello"},
                .expectedDiagnostic = "--address"},
            RefusedCommandLineTestCase{
                .name               = "EmptyAddress",
                .arguments          = {"pipocsag", "--freq", "434e6", "--address", "", "--message", "Hello"},
                .expectedDiagnostic = "--address"},
            RefusedCommandLineTestCase{
                .name = "UnknownMode",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--mode", "600"},
                .expectedDiagnostic = "--mode: 600 not in {512,1200,2400}"},
            RefusedCommandLineTestCase{
                .name = "UnknownType",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--type", "voice"},
                .expectedDiagnostic = "--type: voice not in {alphanumeric,numeric,tone-only}"},
            RefusedCommandLineTestCase{
                .name = "UnknownFunction",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--function", "e"},
                .expectedDiagnostic = "--function: e not in {a,b,c,d}"},
            RefusedCommandLineTestCase{.name               = "MessageWithAToneOnlyCall",
                                       .arguments          = {"pipocsag",
                                                              "--freq",
                                                              "434e6",
                                                              "--address",
                                                              "1234567",
                                                              "--message",
                                                              "Hello",
                                                              "--type",
                                                              "tone-only"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name               = "AlphanumericCallWithoutAMessage",
                                       .arguments          = {"pipocsag", "--freq", "434e6", "--address", "1234567"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name = "NumericCallWithAnEmptyMessage",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "", "--type", "numeric"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name = "LetterInANumericMessage",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "12A", "--type", "numeric"},
                .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{
                .name               = "EightBitCharacterInAnAlphanumericMessage",
                .arguments          = {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "caf\xE9"},
                .expectedDiagnostic = "--message"},
        };
    }
}  // namespace

class PipocsagRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PipocsagRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pipocsag::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PipocsagRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct PocsagModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pipocsag::PocsagMode expectedMode{};
        uint32_t expectedBitRate{};
    };

    /**
     * @brief Render a PocsagModeTestCase as its name and the expected bit rate for gtest listings and failure
     *        messages.
     */
    void PrintTo(const PocsagModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedBitRate=" << testCase.expectedBitRate << "}";
    }

    /**
     * @brief The three POCSAG modes: 512, 1200 and 2400 bit/s.
     */
    std::vector<PocsagModeTestCase> makePocsagModeTestCases() {
        return {
            PocsagModeTestCase{.name            = "Pocsag512",
                               .modeValue       = "512",
                               .expectedMode    = pipocsag::PocsagMode::Pocsag512,
                               .expectedBitRate = 512},
            PocsagModeTestCase{.name            = "Pocsag1200",
                               .modeValue       = "1200",
                               .expectedMode    = pipocsag::PocsagMode::Pocsag1200,
                               .expectedBitRate = 1'200},
            PocsagModeTestCase{.name            = "Pocsag2400",
                               .modeValue       = "2400",
                               .expectedMode    = pipocsag::PocsagMode::Pocsag2400,
                               .expectedBitRate = 2'400},
        };
    }
}  // namespace

class PipocsagModeTest : public ::testing::TestWithParam<PocsagModeTestCase> {};

/**
 * @brief Every --mode value selects its bit rate.
 */
TEST_P(PipocsagModeTest, SelectsTheBitRateOfTheMode) {
    const auto& testCase{GetParam()};
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pipocsag::parseArgs,
                                                          {"pipocsag",
                                                           "--freq",
                                                           "434e6",
                                                           "--address",
                                                           "1234567",
                                                           "--message",
                                                           "Hello",
                                                           "--mode",
                                                           std::string{testCase.modeValue}},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
    EXPECT_EQ(rpitx::cli::rowOf(pipocsag::POCSAG_MODES, params.mode).bitRate, testCase.expectedBitRate);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PipocsagModeTest, ::testing::ValuesIn(makePocsagModeTestCases()),
                         [](const ::testing::TestParamInfo<PocsagModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct MessageTypeTestCase {
        std::string_view name;
        std::vector<std::string> typeArguments;  ///< --type with its value and, where the type has one, a message.
        pipocsag::MessageType expectedType{};
        pipocsag::Function expectedFunction{};
    };

    /**
     * @brief Render a MessageTypeTestCase as its name for gtest listings and failure messages.
     */
    void PrintTo(const MessageTypeTestCase& testCase, std::ostream* os) {
        *os << testCase.name;
    }

    /**
     * @brief The three message types, one of them in upper case, each with the function it gets without --function.
     *
     * Recommendation ITU-R M.584-2 gives the address of a numeric-only message the function bits 00 (2.1) and
     * the address of an alphanumeric one the function bits 11 (2.2); the transmitter gives a tone-only call
     * function A.
     */
    std::vector<MessageTypeTestCase> makeMessageTypeTestCases() {
        return {
            MessageTypeTestCase{.name             = "Alphanumeric",
                                .typeArguments    = {"--type", "alphanumeric", "--message", "Hello"},
                                .expectedType     = pipocsag::MessageType::Alphanumeric,
                                .expectedFunction = pipocsag::Function::D},
            MessageTypeTestCase{.name             = "Numeric",
                                .typeArguments    = {"--type", "numeric", "--message", "12-34"},
                                .expectedType     = pipocsag::MessageType::Numeric,
                                .expectedFunction = pipocsag::Function::A},
            MessageTypeTestCase{.name             = "UpperCase",
                                .typeArguments    = {"--type", "NUMERIC", "--message", "12-34"},
                                .expectedType     = pipocsag::MessageType::Numeric,
                                .expectedFunction = pipocsag::Function::A},
            MessageTypeTestCase{.name             = "ToneOnly",
                                .typeArguments    = {"--type", "tone-only"},
                                .expectedType     = pipocsag::MessageType::ToneOnly,
                                .expectedFunction = pipocsag::Function::A},
        };
    }
}  // namespace

class PipocsagMessageTypeTest : public ::testing::TestWithParam<MessageTypeTestCase> {};

/**
 * @brief Every --type value, in either case of its letters, selects its type and the function of that type.
 */
TEST_P(PipocsagMessageTypeTest, SelectsTheTypeAndItsFunction) {
    const auto& testCase{GetParam()};
    std::vector<std::string> arguments{"pipocsag", "--freq", "434e6", "--address", "1234567"};
    arguments.insert(arguments.end(), testCase.typeArguments.begin(), testCase.typeArguments.end());
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pipocsag::parseArgs, arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.type, testCase.expectedType);
    EXPECT_EQ(params.function, testCase.expectedFunction);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PipocsagMessageTypeTest, ::testing::ValuesIn(makeMessageTypeTestCases()),
                         [](const ::testing::TestParamInfo<MessageTypeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FunctionTestCase {
        std::string_view name;
        std::string_view functionValue;
        pipocsag::Function expectedFunction{};
    };

    /**
     * @brief Render a FunctionTestCase as its name and the --function value for gtest listings and failure
     *        messages.
     */
    void PrintTo(const FunctionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {functionValue=" << testCase.functionValue << "}";
    }

    /**
     * @brief The four functions, one of them in upper case.
     */
    std::vector<FunctionTestCase> makeFunctionTestCases() {
        return {
            FunctionTestCase{.name = "A", .functionValue = "a", .expectedFunction = pipocsag::Function::A},
            FunctionTestCase{.name = "B", .functionValue = "b", .expectedFunction = pipocsag::Function::B},
            FunctionTestCase{.name = "C", .functionValue = "c", .expectedFunction = pipocsag::Function::C},
            FunctionTestCase{.name = "D", .functionValue = "d", .expectedFunction = pipocsag::Function::D},
            FunctionTestCase{.name = "UpperCase", .functionValue = "B", .expectedFunction = pipocsag::Function::B},
        };
    }
}  // namespace

class PipocsagFunctionTest : public ::testing::TestWithParam<FunctionTestCase> {};

/**
 * @brief Every --function value, in either case of its letter, replaces the function of the message type.
 */
TEST_P(PipocsagFunctionTest, SelectsTheFunctionOfTheCall) {
    const auto& testCase{GetParam()};
    pipocsag::PocsagParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pipocsag::parseArgs,
                                                          {"pipocsag",
                                                           "--freq",
                                                           "434e6",
                                                           "--address",
                                                           "1234567",
                                                           "--message",
                                                           "Hello",
                                                           "--function",
                                                           std::string{testCase.functionValue}},
                                                          params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.function, testCase.expectedFunction);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PipocsagFunctionTest, ::testing::ValuesIn(makeFunctionTestCases()),
                         [](const ::testing::TestParamInfo<FunctionTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Frequency deviation of the two tones from the carrier in Hz.
     */
    constexpr float TONE_DEVIATION_HZ{4'500.0F};
}  // namespace

/**
 * @brief A 1 is sent 4.5 kHz below the carrier, the polarity the transmitter documents, and above it when the
 *        tones are swapped.
 */
TEST(PipocsagPolarityTest, SendsAOneBelowTheCarrierUnlessInverted) {
    EXPECT_FLOAT_EQ(pipocsag::deviationOfOne(false), -TONE_DEVIATION_HZ);
    EXPECT_FLOAT_EQ(pipocsag::deviationOfOne(true), TONE_DEVIATION_HZ);
}

/**
 * @brief The bits of a word are sent from the most significant one on, a 1 at the tone given and a 0 at the
 *        opposite one, each for an equal share of the samples.
 *
 * 1.3 of Recommendation ITU-R M.584-2: codewords "are transmitted with the most significant bit first". Only
 * the two highest bits and the lowest bit of the word are ones, so a keying from the least significant bit
 * on would start with one bit at the tone of a 1 instead of two. With 96 samples a bit has three.
 */
TEST(PipocsagModulateWordTest, KeysTheBitsFromTheMostSignificantOneOn) {
    constexpr uint32_t word{0xC000'0001};
    constexpr std::size_t bitSamples{3};
    std::vector<float> expectedSamples(32 * bitSamples, TONE_DEVIATION_HZ);
    std::fill_n(expectedSamples.begin(), 2 * bitSamples, -TONE_DEVIATION_HZ);
    std::fill_n(expectedSamples.rbegin(), bitSamples, -TONE_DEVIATION_HZ);
    std::vector<float> samples(32 * bitSamples);

    pipocsag::modulateWord(word, -TONE_DEVIATION_HZ, samples);

    EXPECT_EQ(samples, expectedSamples);
}

class PipocsagRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PipocsagRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pipocsag::run, {"pipocsag", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief The help lists the values of --mode, --type and --function with the ones they take by default.
 *
 * Every run of white space of the help counts as one space: every value has a line of its own, and CLI11 wraps long
 * lines from 2.5 on.
 */
TEST_F(PipocsagRunTest, ListsTheValuesOfTheChoiceOptionsWithTheirDefaults) {
    const int status{runCommandLine(pipocsag::run, {"pipocsag", "--help"})};

    std::string help;
    for (const char character: capturedStdout()) {
        const bool whiteSpace{std::isspace(static_cast<unsigned char>(character)) != 0};
        if (whiteSpace == false) {
            help += character;
        } else if (help.empty() == false && help.back() != ' ') {
            help += ' ';
        }
    }
    EXPECT_EQ(status, 0);
    EXPECT_NE(help.find(": 512 (default) 1200 2400"), std::string::npos);
    EXPECT_NE(help.find(": alphanumeric (default) numeric tone-only"), std::string::npos);
    EXPECT_NE(help.find(": a (default with --type numeric or tone-only) b c d (default with --type alphanumeric)"),
              std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PipocsagRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pipocsag::run, {"pipocsag"})};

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
TEST_F(PipocsagRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(
        runCommandLine(pipocsag::run, {"pipocsag", "--freq", "1", "--address", "1234567", "--message", "Hello"}),
        std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
