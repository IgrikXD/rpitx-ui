/**
 * @file test_pift8.cpp
 * @brief Unit tests for the command line and the transmission periods of the FT8 transmitter.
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
#include <chrono>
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
#include "ft8_message.h"
#include "pift8.h"

namespace {
    /**
     * @brief Time slot of the slot table with the given --slot value; throws when the table does not hold it.
     */
    const pift8::TimeSlot& slotNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(pift8::TIME_SLOTS, name, &pift8::TimeSlot::name)};
        if (entry == pift8::TIME_SLOTS.end()) {
            throw std::invalid_argument{"TIME_SLOTS has no entry " + std::string{name}};
        }
        return *entry;
    }
}  // namespace

class Pift8ParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The dial frequency of a command line is stored as given, and its message in the form FT8 programs work
 *        with and packed as a message of its kind, without a diagnostic.
 */
TEST_F(Pift8ParseArgsTest, StoresTheFrequencyAndTheNormalizedMessage) {
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pift8::parseArgs, {"pift8", "--freq", "14.074e6", "--message", "cq  q0cal jo01"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'074'000U);
    EXPECT_EQ(params.message, "CQ Q0CAL JO01");
    EXPECT_EQ(params.packed.type, pift8::MessageType::Standard);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(Pift8ParseArgsTest, StoresTheCrystalError) {
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pift8::parseArgs, {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --offset, --slot and --loop the message is sent once, 1500 Hz above the dial frequency in the next
 *        even period; without --ppm the crystal error stored for the board applies.
 */
TEST_F(Pift8ParseArgsTest, DefaultsToASingleTransmissionAt1500HzInAnEvenPeriod) {
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pift8::parseArgs, {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.offset, 1'500U);
    EXPECT_EQ(params.slot->name, "even");
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --loop asks for the message in every period of the slot.
 */
TEST_F(Pift8ParseArgsTest, StoresTheLoopRequest) {
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pift8::parseArgs, {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

/**
 * @brief The offset is read as a decimal number: a leading zero does not make it an octal one.
 *
 * 01000 as an octal number would be 512, an offset the transmitter has as well.
 */
TEST_F(Pift8ParseArgsTest, ReadsTheOffsetAsADecimalNumber) {
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pift8::parseArgs, {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--offset", "01000"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.offset, 1'000U);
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
     * @brief Command lines the transmitter cannot run: without the frequency or the message, with a frequency that
     *        carries a unit, with a crystal error beyond 200 ppm or in hexadecimal, with a message of spaces, with a
     *        message of which receivers print nothing, with a text or a telemetry value receivers would print cut to
     *        13 characters, with a text receivers would print with a blank in place of its comma, and with a slot the
     *        transmitter does not have.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pift8", "--message", "CQ Q0CAL JO01"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name      = "FrequencyWithAUnit",
                                       .arguments = {"pift8", "--freq", "14.074MHz", "--message", "CQ Q0CAL JO01"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "MissingMessage",
                                       .arguments          = {"pift8", "--freq", "14.074e6"},
                                       .expectedDiagnostic = "--message"},
            RefusedCommandLineTestCase{.name               = "MessageOfSpaces",
                                       .arguments          = {"pift8", "--freq", "14.074e6", "--message", "   "},
                                       .expectedDiagnostic = "--message must not be empty"},
            RefusedCommandLineTestCase{.name      = "CqWithAnRInFrontOfTheGrid",
                                       .arguments = {"pift8", "--freq", "14.074e6", "--message", "CQ Q1RPI R JO01"},
                                       .expectedDiagnostic = "--message is not a message FT8 receivers can print"},
            RefusedCommandLineTestCase{.name      = "TelemetryBeyondSeventyOneBits",
                                       .arguments = {"pift8", "--freq", "14.074e6", "--message", "800000000000000000"},
                                       .expectedDiagnostic = R"(--message would be received as "8000000000000"!)"},
            RefusedCommandLineTestCase{.name      = "TextLongerThanFreeText",
                                       .arguments = {"pift8", "--freq", "14.074e6", "--message", "THE QUICK BROWN FOX"},
                                       .expectedDiagnostic = R"(--message would be received as "THE QUICK BRO"!)"},
            RefusedCommandLineTestCase{.name      = "TextWithACharacterFreeTextDoesNotHave",
                                       .arguments = {"pift8", "--freq", "14.074e6", "--message", "HELLO, WORLD"},
                                       .expectedDiagnostic = R"(--message would be received as "HELLO  WORLD"!)"},
            RefusedCommandLineTestCase{
                .name               = "UnknownSlot",
                .arguments          = {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--slot", "third"},
                .expectedDiagnostic = "--slot"},
        };
    }
}  // namespace

class Pift8RefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 *
 * The diagnostic of a message says what is wrong with it as well: it is empty, receivers cannot print it, or
 * they would print another text, which it quotes.
 */
TEST_P(Pift8RefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pift8::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, Pift8RefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct OffsetTestCase {
        std::string_view name;
        std::string_view offset;
        bool expectedAccepted{};
    };

    /**
     * @brief Render an OffsetTestCase as its name, the offset and the expected outcome for gtest listings and
     *        failure messages.
     */
    void PrintTo(const OffsetTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {offset=" << testCase.offset
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 200 - 3000 Hz a receiver in USB mode passes and FT8 decoders search, the offsets just
     *        outside them and one that is not a whole number of hertz.
     */
    std::vector<OffsetTestCase> makeOffsetTestCases() {
        return {
            OffsetTestCase{.name = "Minimum", .offset = "200", .expectedAccepted = true},
            OffsetTestCase{.name = "Maximum", .offset = "3000", .expectedAccepted = true},
            OffsetTestCase{.name = "BelowTheMinimum", .offset = "199", .expectedAccepted = false},
            OffsetTestCase{.name = "AboveTheMaximum", .offset = "3001", .expectedAccepted = false},
            OffsetTestCase{.name = "Fractional", .offset = "1500.5", .expectedAccepted = false},
        };
    }
}  // namespace

class Pift8OffsetTest : public CapturedStreamsMixin<::testing::TestWithParam<OffsetTestCase>> {};

/**
 * @brief A whole offset of 200 - 3000 Hz is accepted; any other is refused with a diagnostic that names --offset.
 */
TEST_P(Pift8OffsetTest, AcceptsOnlyTheOffsetsAReceiverPasses) {
    const auto& testCase{GetParam()};
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pift8::parseArgs,
        {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--offset", std::string{testCase.offset}},
        params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--offset") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, Pift8OffsetTest, ::testing::ValuesIn(makeOffsetTestCases()),
                         [](const ::testing::TestParamInfo<OffsetTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct TimeSlotTestCase {
        std::string_view name;
        std::string_view slotValue;
        std::string_view expectedSlotName;
    };

    /**
     * @brief Render a TimeSlotTestCase as its name, the --slot value and the expected slot for gtest listings
     *        and failure messages.
     */
    void PrintTo(const TimeSlotTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {slotValue=" << testCase.slotValue
            << ", expectedSlotName=" << testCase.expectedSlotName << "}";
    }

    /**
     * @brief The three --slot values, and one of them in upper case.
     */
    std::vector<TimeSlotTestCase> makeTimeSlotTestCases() {
        return {
            TimeSlotTestCase{.name = "Even", .slotValue = "even", .expectedSlotName = "even"},
            TimeSlotTestCase{.name = "Odd", .slotValue = "odd", .expectedSlotName = "odd"},
            TimeSlotTestCase{.name = "Any", .slotValue = "any", .expectedSlotName = "any"},
            TimeSlotTestCase{.name = "UpperCase", .slotValue = "ODD", .expectedSlotName = "odd"},
        };
    }
}  // namespace

class Pift8SlotTest : public ::testing::TestWithParam<TimeSlotTestCase> {};

/**
 * @brief Every --slot value selects its slot of the slot table, whatever the case of its letters.
 */
TEST_P(Pift8SlotTest, SelectsTheSlotOfTheValue) {
    const auto& testCase{GetParam()};
    pift8::Ft8Parameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pift8::parseArgs,
        {"pift8", "--freq", "14.074e6", "--message", "CQ Q0CAL JO01", "--slot", std::string{testCase.slotValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.slot, &slotNamed(testCase.expectedSlotName));
}

INSTANTIATE_TEST_SUITE_P(TableEntries, Pift8SlotTest, ::testing::ValuesIn(makeTimeSlotTestCases()),
                         [](const ::testing::TestParamInfo<TimeSlotTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Start of a minute of the system clock: 12:00:00 UTC of a day.
     */
    constexpr std::chrono::system_clock::time_point MINUTE_START{
        std::chrono::sys_days{std::chrono::year{2026} / std::chrono::December / 11} + std::chrono::hours{12}};

    struct NextStartTestCase {
        std::string_view name;
        std::string_view slotName;
        std::chrono::milliseconds earliest{};       ///< From the start of the minute.
        std::chrono::milliseconds expectedStart{};  ///< From the start of the minute.
    };

    /**
     * @brief Render a NextStartTestCase as its name, the slot and both times for gtest listings and failure
     *        messages.
     */
    void PrintTo(const NextStartTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {slot=" << testCase.slotName << ", earliestMs=" << testCase.earliest.count()
            << ", expectedStartMs=" << testCase.expectedStart.count() << "}";
    }

    /**
     * @brief Times of a minute with the start of the transmission that follows them.
     *
     * A minute has four periods of 15 s, and a transmission starts half a second into its period: 0.5, 15.5,
     * 30.5 and 45.5 s into the minute. The even slot takes the first and the third period, the odd one the
     * second and the fourth, and "any" all four. A start that has just passed moves the transmission to the
     * next period of the slot, into the next minute behind the last one.
     */
    std::vector<NextStartTestCase> makeNextStartTestCases() {
        return {
            NextStartTestCase{.name          = "EvenAtTheStartOfTheMinute",
                              .slotName      = "even",
                              .earliest      = std::chrono::milliseconds{0},
                              .expectedStart = std::chrono::milliseconds{500}},
            NextStartTestCase{.name          = "EvenAtTheStartOfATransmission",
                              .slotName      = "even",
                              .earliest      = std::chrono::milliseconds{500},
                              .expectedStart = std::chrono::milliseconds{500}},
            NextStartTestCase{.name          = "EvenBehindTheStartOfATransmission",
                              .slotName      = "even",
                              .earliest      = std::chrono::milliseconds{501},
                              .expectedStart = std::chrono::milliseconds{30'500}},
            NextStartTestCase{.name          = "EvenInAnOddPeriod",
                              .slotName      = "even",
                              .earliest      = std::chrono::milliseconds{20'000},
                              .expectedStart = std::chrono::milliseconds{30'500}},
            NextStartTestCase{.name          = "EvenBehindTheLastEvenStartOfTheMinute",
                              .slotName      = "even",
                              .earliest      = std::chrono::milliseconds{31'000},
                              .expectedStart = std::chrono::milliseconds{60'500}},
            NextStartTestCase{.name          = "OddAtTheStartOfTheMinute",
                              .slotName      = "odd",
                              .earliest      = std::chrono::milliseconds{0},
                              .expectedStart = std::chrono::milliseconds{15'500}},
            NextStartTestCase{.name          = "OddBehindTheStartOfATransmission",
                              .slotName      = "odd",
                              .earliest      = std::chrono::milliseconds{16'000},
                              .expectedStart = std::chrono::milliseconds{45'500}},
            NextStartTestCase{.name          = "OddBehindTheLastOddStartOfTheMinute",
                              .slotName      = "odd",
                              .earliest      = std::chrono::milliseconds{46'000},
                              .expectedStart = std::chrono::milliseconds{75'500}},
            NextStartTestCase{.name          = "AnyBehindTheStartOfATransmission",
                              .slotName      = "any",
                              .earliest      = std::chrono::milliseconds{600},
                              .expectedStart = std::chrono::milliseconds{15'500}},
            NextStartTestCase{.name          = "AnyInTheLastPeriodOfTheMinute",
                              .slotName      = "any",
                              .earliest      = std::chrono::milliseconds{59'900},
                              .expectedStart = std::chrono::milliseconds{60'500}},
        };
    }
}  // namespace

class Pift8NextStartTest : public ::testing::TestWithParam<NextStartTestCase> {};

/**
 * @brief A transmission starts half a second into the first period of its slot that has not started its
 *        transmission yet.
 */
TEST_P(Pift8NextStartTest, StartsHalfASecondIntoTheNextPeriodOfTheSlot) {
    const auto& testCase{GetParam()};

    const auto start{pift8::nextStart(slotNamed(testCase.slotName), MINUTE_START + testCase.earliest)};

    EXPECT_EQ(std::chrono::duration_cast<std::chrono::milliseconds>(start - MINUTE_START).count(),
              testCase.expectedStart.count());
}

INSTANTIATE_TEST_SUITE_P(ClockReadings, Pift8NextStartTest, ::testing::ValuesIn(makeNextStartTestCases()),
                         [](const ::testing::TestParamInfo<NextStartTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct TypeNameTestCase {
        std::string_view name;
        pift8::MessageType type{};
        std::string_view expectedTypeName;
    };

    /**
     * @brief Render a TypeNameTestCase as its name and the expected type name for gtest listings and failure
     *        messages.
     */
    void PrintTo(const TypeNameTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedTypeName=" << testCase.expectedTypeName << "}";
    }

    /**
     * @brief The four kinds of message with their names in the start-up line.
     */
    std::vector<TypeNameTestCase> makeTypeNameTestCases() {
        return {
            TypeNameTestCase{.name = "Standard", .type = pift8::MessageType::Standard, .expectedTypeName = "standard"},
            TypeNameTestCase{
                .name = "Nonstandard", .type = pift8::MessageType::Nonstandard, .expectedTypeName = "nonstandard"},
            TypeNameTestCase{
                .name = "Telemetry", .type = pift8::MessageType::Telemetry, .expectedTypeName = "telemetry"},
            TypeNameTestCase{.name = "FreeText", .type = pift8::MessageType::FreeText, .expectedTypeName = "free text"},
        };
    }
}  // namespace

class Pift8TypeNameTest : public ::testing::TestWithParam<TypeNameTestCase> {};

/**
 * @brief Every kind of message has its own name.
 */
TEST_P(Pift8TypeNameTest, NamesTheKindOfTheMessage) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(pift8::typeName(testCase.type), testCase.expectedTypeName);
}

INSTANTIATE_TEST_SUITE_P(AllFour, Pift8TypeNameTest, ::testing::ValuesIn(makeTypeNameTestCases()),
                         [](const ::testing::TestParamInfo<TypeNameTestCase>& info) {
                             return std::string{info.param.name};
                         });

class Pift8RunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(Pift8RunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pift8::run, {"pift8", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(Pift8RunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pift8::run, {"pift8"})};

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
TEST_F(Pift8RunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pift8::run, {"pift8", "--freq", "1", "--message", "CQ Q0CAL JO01"}),
                 std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
