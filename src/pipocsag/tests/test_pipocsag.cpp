/**
 * @file test_pipocsag.cpp
 * @brief Unit tests for the command line and the frequency shift keying of the POCSAG pager transmitter.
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
#include "pipocsag.h"

namespace {
    using pipocsag::defaultFunction;
    using pipocsag::deviationOfOne;
    using pipocsag::Function;
    using pipocsag::MessageType;
    using pipocsag::modulateWord;
    using pipocsag::PocsagParameters;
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
    ParseResult parseCommandLine(std::vector<std::string> arguments, PocsagParameters& params) {
        auto argv{toArgv(arguments)};
        return pipocsag::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pipocsag::run(static_cast<int>(argv.size()), argv.data());
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, the help follows it.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }
}  // namespace

class PipocsagParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every option of a complete command line is stored as given.
 */
TEST_F(PipocsagParseArgsTest, StoresTheCallAsGiven) {
    PocsagParameters params;

    const ParseResult result{parseCommandLine({"pipocsag",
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

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 434'000'000U);
    EXPECT_EQ(params.address, 1'234'567U);
    EXPECT_EQ(params.message, "12-34");
    EXPECT_EQ(params.bitRate, 2'400U);
    EXPECT_EQ(params.type, MessageType::Numeric);
    EXPECT_EQ(params.function, Function::C);
    EXPECT_TRUE(params.invert);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without the optional options the call is an alphanumeric message for function D at 512 bit/s with the
 *        tones not swapped.
 */
TEST_F(PipocsagParseArgsTest, DefaultsToAnAlphanumericCallOfPocsag512) {
    PocsagParameters params;

    const ParseResult result{
        parseCommandLine({"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.bitRate, 512U);
    EXPECT_EQ(params.type, MessageType::Alphanumeric);
    EXPECT_EQ(params.function, Function::D);
    EXPECT_FALSE(params.invert);
}

/**
 * @brief An address with leading zeros is read as a decimal number, not as an octal one.
 *
 * Pager addresses are written with seven digits; 0704472 as an octal number would be 231 738.
 */
TEST_F(PipocsagParseArgsTest, ReadsAnAddressWithLeadingZerosAsDecimal) {
    PocsagParameters params;

    const ParseResult result{
        parseCommandLine({"pipocsag", "--freq", "434e6", "--address", "0704472", "--type", "tone-only"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.address, 704'472U);
}

namespace {
    struct RefusedCallTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view namedOption;
    };

    /**
     * @brief Render a RefusedCallTestCase as its name and the option its diagnostic names for gtest listings and
     *        failure messages.
     */
    void PrintTo(const RefusedCallTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {namedOption=" << testCase.namedOption << "}";
    }

    /**
     * @brief Command lines without a required option, with an address no pager can have or not written in decimal
     *        digits, with a value outside the tables of --mode, --type and --function, and with a message that
     *        does not fit the type.
     */
    std::vector<RefusedCallTestCase> makeRefusedCallTestCases() {
        return {
            RefusedCallTestCase{.name        = "NoFrequency",
                                .arguments   = {"pipocsag", "--address", "1234567", "--message", "Hello"},
                                .namedOption = "--freq"},
            RefusedCallTestCase{.name        = "NoAddress",
                                .arguments   = {"pipocsag", "--freq", "434e6", "--message", "Hello"},
                                .namedOption = "--address"},
            RefusedCallTestCase{
                .name        = "AddressBeyondTwentyOneBits",
                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "2097152", "--message", "Hello"},
                .namedOption = "--address"},
            RefusedCallTestCase{
                .name        = "AddressOfTheIdleCodeword",
                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "2007664", "--message", "Hello"},
                .namedOption = "--address"},
            RefusedCallTestCase{
                .name        = "AddressOfTheSynchronizationCodeword",
                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "2045056", "--message", "Hello"},
                .namedOption = "--address"},
            RefusedCallTestCase{
                .name        = "HexadecimalAddress",
                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "0x12D687", "--message", "Hello"},
                .namedOption = "--address"},
            RefusedCallTestCase{.name        = "EmptyAddress",
                                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "", "--message", "Hello"},
                                .namedOption = "--address"},
            RefusedCallTestCase{
                .name = "BitRateOutsideTheModeTable",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--mode", "600"},
                .namedOption = "--mode"},
            RefusedCallTestCase{
                .name = "EmptyMode",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--mode", ""},
                .namedOption = "--mode"},
            RefusedCallTestCase{
                .name = "UnknownType",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--type", "voice"},
                .namedOption = "--type"},
            RefusedCallTestCase{
                .name = "UnknownFunction",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "Hello", "--function", "e"},
                .namedOption = "--function"},
            RefusedCallTestCase{.name        = "MessageWithAToneOnlyCall",
                                .arguments   = {"pipocsag",
                                                "--freq",
                                                "434e6",
                                                "--address",
                                                "1234567",
                                                "--message",
                                                "Hello",
                                                "--type",
                                                "tone-only"},
                                .namedOption = "--message"},
            RefusedCallTestCase{.name        = "AlphanumericCallWithoutAMessage",
                                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "1234567"},
                                .namedOption = "--message"},
            RefusedCallTestCase{
                .name = "NumericCallWithAnEmptyMessage",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "", "--type", "numeric"},
                .namedOption = "--message"},
            RefusedCallTestCase{
                .name = "LetterInANumericMessage",
                .arguments =
                    {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "12A", "--type", "numeric"},
                .namedOption = "--message"},
            RefusedCallTestCase{
                .name        = "EightBitCharacterInAnAlphanumericMessage",
                .arguments   = {"pipocsag", "--freq", "434e6", "--address", "1234567", "--message", "caf\xE9"},
                .namedOption = "--message"},
        };
    }
}  // namespace

class PipocsagRefusedCallTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCallTestCase>> {};

/**
 * @brief A call that cannot be sent as written is refused with a diagnostic that names the option at fault.
 */
TEST_P(PipocsagRefusedCallTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    PocsagParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.namedOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PipocsagRefusedCallTest, ::testing::ValuesIn(makeRefusedCallTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCallTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct BitRateTestCase {
        std::string_view name;
        std::string_view mode;
        uint32_t expectedBitRate{};
    };

    /**
     * @brief Render a BitRateTestCase as its name and the expected bit rate for gtest listings and failure
     *        messages.
     */
    void PrintTo(const BitRateTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedBitRate=" << testCase.expectedBitRate << "}";
    }

    /**
     * @brief The three POCSAG modes: 512, 1200 and 2400 bit/s.
     */
    std::vector<BitRateTestCase> makeBitRateTestCases() {
        return {
            BitRateTestCase{.name = "Pocsag512", .mode = "512", .expectedBitRate = 512},
            BitRateTestCase{.name = "Pocsag1200", .mode = "1200", .expectedBitRate = 1'200},
            BitRateTestCase{.name = "Pocsag2400", .mode = "2400", .expectedBitRate = 2'400},
        };
    }
}  // namespace

class PipocsagBitRateTest : public ::testing::TestWithParam<BitRateTestCase> {};

/**
 * @brief Every --mode value selects its bit rate.
 */
TEST_P(PipocsagBitRateTest, SelectsTheBitRateOfTheMode) {
    const auto& testCase{GetParam()};
    PocsagParameters params;

    const ParseResult result{parseCommandLine({"pipocsag",
                                               "--freq",
                                               "434e6",
                                               "--address",
                                               "1234567",
                                               "--message",
                                               "Hello",
                                               "--mode",
                                               std::string{testCase.mode}},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.bitRate, testCase.expectedBitRate);
}

INSTANTIATE_TEST_SUITE_P(ModeTable, PipocsagBitRateTest, ::testing::ValuesIn(makeBitRateTestCases()),
                         [](const ::testing::TestParamInfo<BitRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct MessageTypeTestCase {
        std::string_view name;
        std::vector<std::string> typeArguments;  ///< --type with its value and, where the type has one, a message.
        MessageType expectedType{};
        Function expectedFunction{};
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
     * the address of an alphanumeric one the function bits 11 (2.2); a tone-only call uses the first address.
     */
    std::vector<MessageTypeTestCase> makeMessageTypeTestCases() {
        return {
            MessageTypeTestCase{.name             = "Alphanumeric",
                                .typeArguments    = {"--type", "alphanumeric", "--message", "Hello"},
                                .expectedType     = MessageType::Alphanumeric,
                                .expectedFunction = Function::D},
            MessageTypeTestCase{.name             = "Numeric",
                                .typeArguments    = {"--type", "numeric", "--message", "12-34"},
                                .expectedType     = MessageType::Numeric,
                                .expectedFunction = Function::A},
            MessageTypeTestCase{.name             = "NumericInUpperCase",
                                .typeArguments    = {"--type", "NUMERIC", "--message", "12-34"},
                                .expectedType     = MessageType::Numeric,
                                .expectedFunction = Function::A},
            MessageTypeTestCase{.name             = "ToneOnly",
                                .typeArguments    = {"--type", "tone-only"},
                                .expectedType     = MessageType::ToneOnly,
                                .expectedFunction = Function::A},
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
    PocsagParameters params;

    const ParseResult result{parseCommandLine(arguments, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.type, testCase.expectedType);
    EXPECT_EQ(params.function, testCase.expectedFunction);
}

INSTANTIATE_TEST_SUITE_P(TypeTable, PipocsagMessageTypeTest, ::testing::ValuesIn(makeMessageTypeTestCases()),
                         [](const ::testing::TestParamInfo<MessageTypeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FunctionOptionTestCase {
        std::string_view name;
        std::string_view function;
        Function expectedFunction{};
    };

    /**
     * @brief Render a FunctionOptionTestCase as its name and the --function value for gtest listings and failure
     *        messages.
     */
    void PrintTo(const FunctionOptionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {function=" << testCase.function << "}";
    }

    /**
     * @brief The four functions, one of them in upper case.
     */
    std::vector<FunctionOptionTestCase> makeFunctionOptionTestCases() {
        return {
            FunctionOptionTestCase{.name = "A", .function = "a", .expectedFunction = Function::A},
            FunctionOptionTestCase{.name = "B", .function = "b", .expectedFunction = Function::B},
            FunctionOptionTestCase{.name = "C", .function = "c", .expectedFunction = Function::C},
            FunctionOptionTestCase{.name = "D", .function = "d", .expectedFunction = Function::D},
            FunctionOptionTestCase{.name = "BInUpperCase", .function = "B", .expectedFunction = Function::B},
        };
    }
}  // namespace

class PipocsagFunctionOptionTest : public ::testing::TestWithParam<FunctionOptionTestCase> {};

/**
 * @brief Every --function value, in either case of its letter, replaces the function of the message type.
 */
TEST_P(PipocsagFunctionOptionTest, SelectsTheFunctionOfTheCall) {
    const auto& testCase{GetParam()};
    PocsagParameters params;

    const ParseResult result{parseCommandLine({"pipocsag",
                                               "--freq",
                                               "434e6",
                                               "--address",
                                               "1234567",
                                               "--message",
                                               "Hello",
                                               "--function",
                                               std::string{testCase.function}},
                                              params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.function, testCase.expectedFunction);
}

INSTANTIATE_TEST_SUITE_P(FunctionTable, PipocsagFunctionOptionTest, ::testing::ValuesIn(makeFunctionOptionTestCases()),
                         [](const ::testing::TestParamInfo<FunctionOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The numeric-only format belongs to function A and the alphanumeric format to function D.
 *
 * Recommendation ITU-R M.584-2, 2.1 and 2.2: the address that introduces a message has its function bits set to
 * 00 in the numeric-only format and to 11 in the alphanumeric one.
 */
TEST(PipocsagDefaultFunctionTest, FollowsTheMessageFormatsOfTheRecommendation) {
    EXPECT_EQ(defaultFunction(MessageType::Numeric), Function::A);
    EXPECT_EQ(defaultFunction(MessageType::Alphanumeric), Function::D);
}

namespace {
    /**
     * @brief Frequency deviation of the two tones from the carrier in Hz.
     */
    constexpr float TONE_DEVIATION_HZ{4'500.0F};
}  // namespace

/**
 * @brief A 1 is sent 4.5 kHz below the carrier, the polarity pagers and decoders take by default, and above it
 *        when the tones are swapped.
 */
TEST(PipocsagPolarityTest, SendsAOneBelowTheCarrierUnlessInverted) {
    EXPECT_FLOAT_EQ(deviationOfOne(false), -TONE_DEVIATION_HZ);
    EXPECT_FLOAT_EQ(deviationOfOne(true), TONE_DEVIATION_HZ);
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

    modulateWord(word, -TONE_DEVIATION_HZ, samples);

    EXPECT_EQ(samples, expectedSamples);
}

class PipocsagRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PipocsagRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pipocsag", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * The message and the start-up line are printed right before the transmission is set up, so an empty stdout
 * shows that the refusal ended run ahead of them.
 */
TEST_F(PipocsagRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pipocsag"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
}
