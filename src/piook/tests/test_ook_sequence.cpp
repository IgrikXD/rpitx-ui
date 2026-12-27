/**
 * @file test_ook_sequence.cpp
 * @brief Unit tests for the two notations of an OOK message: a string of symbols and a list of timings.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ook_sequence.h"

namespace {
    /**
     * @brief Interval of a keying sequence in a comparable form: carrier on or off, duration in microseconds.
     */
    using Interval = std::pair<bool, double>;

    /**
     * @brief Carrier on for the duration.
     */
    constexpr bool PULSE{true};

    /**
     * @brief Carrier off for the duration.
     */
    constexpr bool GAP{false};

    /**
     * @brief Intervals of a parsed sequence in a comparable form; std::nullopt for a message that was refused.
     */
    std::optional<std::vector<Interval>> comparable(const std::optional<std::vector<piook::KeyingInterval>>& sequence) {
        if (sequence.has_value() == false) {
            return std::nullopt;
        }
        std::vector<Interval> intervals;
        intervals.reserve(sequence.value().size());
        for (const piook::KeyingInterval& interval: sequence.value()) {
            intervals.emplace_back(interval.carrierOn, interval.duration);
        }
        return intervals;
    }

    struct DurationTestCase {
        std::string_view name;
        std::string_view text;
        std::optional<double> expectedDuration;  ///< std::nullopt for a text that is no duration.
    };

    /**
     * @brief Render a DurationTestCase as its name and its text for gtest listings and failure messages.
     */
    void PrintTo(const DurationTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {text=\"" << testCase.text << "\"}";
    }

    /**
     * @brief Decimal numbers in the notations a duration may have - whole, fractional, scientific, negative for
     *        the gap of a timings message - and texts that are no single finite decimal number.
     */
    std::vector<DurationTestCase> makeDurationTestCases() {
        return {
            DurationTestCase{.name = "WholeNumber", .text = "500", .expectedDuration = 500.0},
            DurationTestCase{.name = "Fraction", .text = "127.105", .expectedDuration = 127.105},
            DurationTestCase{.name = "ScientificNotation", .text = "1e3", .expectedDuration = 1'000.0},
            DurationTestCase{.name = "Negative", .text = "-250", .expectedDuration = -250.0},
            DurationTestCase{.name = "Zero", .text = "0", .expectedDuration = 0.0},
            DurationTestCase{.name = "Empty", .text = "", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "Letters", .text = "long", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "NumberWithAUnit", .text = "500us", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "LeadingPlusSign", .text = "+500", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "LeadingSpace", .text = " 500", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "HexadecimalNumber", .text = "0x1F4", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "Infinity", .text = "inf", .expectedDuration = std::nullopt},
            DurationTestCase{.name = "NotANumber", .text = "nan", .expectedDuration = std::nullopt},
        };
    }
}  // namespace

class OokDurationTest : public ::testing::TestWithParam<DurationTestCase> {};

/**
 * @brief A duration is one finite number in decimal or scientific notation that takes the whole text.
 */
TEST_P(OokDurationTest, ReadsOneFiniteDecimalNumber) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(piook::parseDuration(testCase.text), testCase.expectedDuration);
}

INSTANTIATE_TEST_SUITE_P(Notations, OokDurationTest, ::testing::ValuesIn(makeDurationTestCases()),
                         [](const ::testing::TestParamInfo<DurationTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SequenceTestCase {
        std::string_view name;
        std::string_view message;
        std::optional<std::vector<Interval>> expectedSequence;  ///< std::nullopt for a message that is refused.
    };

    /**
     * @brief Render a SequenceTestCase as its name and its message for gtest listings and failure messages.
     */
    void PrintTo(const SequenceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\"}";
    }

    /**
     * @brief Symbol time of the messages of symbols in microseconds.
     */
    constexpr double SYMBOL_TIME_US{350.0};

    /**
     * @brief Messages of symbols: a 1 is a pulse and a 0 a gap of one symbol time each, white space between the
     *        symbols counts for nothing, and any other character makes the message invalid.
     */
    std::vector<SequenceTestCase> makeSymbolsTestCases() {
        return {
            SequenceTestCase{.name             = "OnesAndZeros",
                             .message          = "1011",
                             .expectedSequence = std::vector<Interval>{{PULSE, SYMBOL_TIME_US},
                                                                       {GAP, SYMBOL_TIME_US},
                                                                       {PULSE, SYMBOL_TIME_US},
                                                                       {PULSE, SYMBOL_TIME_US}}},
            SequenceTestCase{.name             = "WhiteSpaceBetweenTheSymbols",
                             .message          = "10 1\t1\n",
                             .expectedSequence = std::vector<Interval>{{PULSE, SYMBOL_TIME_US},
                                                                       {GAP, SYMBOL_TIME_US},
                                                                       {PULSE, SYMBOL_TIME_US},
                                                                       {PULSE, SYMBOL_TIME_US}}},
            SequenceTestCase{.name = "NoSymbol", .message = "", .expectedSequence = std::vector<Interval>{}},
            SequenceTestCase{.name = "OtherDigit", .message = "1021", .expectedSequence = std::nullopt},
            SequenceTestCase{.name = "Separator", .message = "10,11", .expectedSequence = std::nullopt},
        };
    }

    /**
     * @brief Messages of timings: pulses and gaps in turn from a pulse on when no duration is negative, a pulse
     *        for a positive and a gap for a negative duration otherwise; white space and commas separate them.
     */
    std::vector<SequenceTestCase> makeTimingsTestCases() {
        return {
            SequenceTestCase{.name             = "PulsesAndGapsInTurn",
                             .message          = "350 1050 350",
                             .expectedSequence = std::vector<Interval>{{PULSE, 350.0}, {GAP, 1'050.0}, {PULSE, 350.0}}},
            SequenceTestCase{.name             = "CommasAndLineBreaks",
                             .message          = "350,1050,\n350",
                             .expectedSequence = std::vector<Interval>{{PULSE, 350.0}, {GAP, 1'050.0}, {PULSE, 350.0}}},
            SequenceTestCase{.name    = "SignedDurations",
                             .message = "350 -1050 350 350",
                             .expectedSequence =
                                 std::vector<Interval>{{PULSE, 350.0}, {GAP, 1'050.0}, {PULSE, 350.0}, {PULSE, 350.0}}},
            SequenceTestCase{.name             = "SignedDurationsStartingWithAGap",
                             .message          = "-1050 350",
                             .expectedSequence = std::vector<Interval>{{GAP, 1'050.0}, {PULSE, 350.0}}},
            SequenceTestCase{.name             = "FractionalDurations",
                             .message          = "562.5 562.5",
                             .expectedSequence = std::vector<Interval>{{PULSE, 562.5}, {GAP, 562.5}}},
            SequenceTestCase{.name = "NoDuration", .message = "", .expectedSequence = std::vector<Interval>{}},
            SequenceTestCase{.name = "Letters", .message = "350 long 350", .expectedSequence = std::nullopt},
        };
    }
}  // namespace

class OokSymbolsTest : public ::testing::TestWithParam<SequenceTestCase> {};

/**
 * @brief A message of symbols becomes one interval per symbol, each as long as the symbol time.
 */
TEST_P(OokSymbolsTest, TurnsEverySymbolIntoAnIntervalOfTheSymbolTime) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(comparable(piook::parseSymbols(testCase.message, SYMBOL_TIME_US)), testCase.expectedSequence);
}

INSTANTIATE_TEST_SUITE_P(Messages, OokSymbolsTest, ::testing::ValuesIn(makeSymbolsTestCases()),
                         [](const ::testing::TestParamInfo<SequenceTestCase>& info) {
                             return std::string{info.param.name};
                         });

class OokTimingsTest : public ::testing::TestWithParam<SequenceTestCase> {};

/**
 * @brief A message of timings becomes one interval per duration, a pulse or a gap by its sign or by its place.
 */
TEST_P(OokTimingsTest, TurnsEveryDurationIntoAPulseOrAGap) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(comparable(piook::parseTimings(testCase.message)), testCase.expectedSequence);
}

INSTANTIATE_TEST_SUITE_P(Messages, OokTimingsTest, ::testing::ValuesIn(makeTimingsTestCases()),
                         [](const ::testing::TestParamInfo<SequenceTestCase>& info) {
                             return std::string{info.param.name};
                         });
