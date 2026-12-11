/**
 * @file test_pifoxhunt.cpp
 * @brief Unit tests for the command line, the keying and the schedule of the fox hunting transmitter, against the
 *        IARU rules for championships in amateur radio direction finding (Part B).
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstddef>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pifoxhunt.h"

namespace {
    using pifoxhunt::codeSlot;
    using pifoxhunt::EMISSION_MODES;
    using pifoxhunt::EmissionMode;
    using pifoxhunt::FOX_TRANSMITTERS;
    using pifoxhunt::FoxhuntParameters;
    using pifoxhunt::FoxTransmitter;
    using pifoxhunt::isToneModulated;
    using pifoxhunt::MAX_CALLSIGN_LENGTH;
    using pifoxhunt::MIN_WPM;
    using pifoxhunt::operatingPeriodStart;
    using pifoxhunt::renderCode;
    using pifoxhunt::SAMPLE_RATE;
    using pifoxhunt::samplesPerSymbol;
    using rpitx::cli::ParseResult;
    using std::chrono::milliseconds;
    using std::chrono::seconds;
    using TimePoint = std::chrono::system_clock::time_point;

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
    ParseResult parseCommandLine(std::vector<std::string> arguments, FoxhuntParameters& params) {
        auto argv{toArgv(arguments)};
        return pifoxhunt::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
    }

    /**
     * @brief Transmitter of the transmitter table that sends code; throws when the table does not hold it.
     */
    const FoxTransmitter& transmitterOf(std::string_view code) {
        const auto* const entry{std::ranges::find(FOX_TRANSMITTERS, code, &FoxTransmitter::code)};
        if (entry == FOX_TRANSMITTERS.end()) {
            throw std::invalid_argument{"FOX_TRANSMITTERS has no entry " + std::string{code}};
        }
        return *entry;
    }

    /**
     * @brief Emission mode of the mode table with the given name; throws when the table does not hold it.
     */
    const EmissionMode& modeNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(EMISSION_MODES, name, &EmissionMode::name)};
        if (entry == EMISSION_MODES.end()) {
            throw std::invalid_argument{"EMISSION_MODES has no entry " + std::string{name}};
        }
        return *entry;
    }

}  // namespace

class PifoxhuntParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every option of a complete command line is stored as given, the callsign in upper case.
 */
TEST_F(PifoxhuntParseArgsTest, StoresTheTransmitterAsGiven) {
    FoxhuntParameters params;

    const ParseResult result{parseCommandLine(
        {"pifoxhunt", "--freq", "144.5e6", "--code", "MOS", "--mode", "A2A", "--wpm", "12", "--callsign", "q0cal/p"},
        params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 144'500'000U);
    EXPECT_EQ(params.transmitter->code, "MOS");
    EXPECT_EQ(params.mode->name, "A2A");
    EXPECT_FLOAT_EQ(params.wpm, 12.0F);
    EXPECT_EQ(params.callsign, "Q0CAL/P");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without the optional options the transmitter is the finish beacon in the A1A mode at 8 WPM, without an
 *        identification.
 */
TEST_F(PifoxhuntParseArgsTest, DefaultsToTheFinishBeaconInA1aAtEightWpm) {
    FoxhuntParameters params;

    const ParseResult result{parseCommandLine({"pifoxhunt", "--freq", "3.55e6"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmitter->code, "MO");
    EXPECT_EQ(params.mode->name, "A1A");
    EXPECT_FLOAT_EQ(params.wpm, 8.0F);
    EXPECT_TRUE(params.callsign.empty());
}

/**
 * @brief A callsign of the largest length, 15 letters, digits or slashes, is accepted.
 */
TEST_F(PifoxhuntParseArgsTest, StoresACallsignOfTheLargestLength) {
    FoxhuntParameters params;

    const ParseResult result{
        parseCommandLine({"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0CAL/P/Q1A/Q1B"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.callsign, "Q0CAL/P/Q1A/Q1B");
}

/**
 * @brief The A1A mode keys an unmodulated carrier and the A2A mode a carrier modulated by the AF tone, each named
 *        in either case of its letters.
 *
 * T2.6 and T2.8 of the rules: "A1A (keyed unmodulated carrier)" for the 3.5 MHz transmitters, "A2A (keyed
 * carrier modulated by AF tone ...)" for the 144 MHz ones.
 */
TEST_F(PifoxhuntParseArgsTest, SelectsTheEmissionMode) {
    FoxhuntParameters unmodulated;
    FoxhuntParameters modulated;

    const ParseResult unmodulatedResult{
        parseCommandLine({"pifoxhunt", "--freq", "3.55e6", "--mode", "a1a"}, unmodulated)};
    const ParseResult modulatedResult{parseCommandLine({"pifoxhunt", "--freq", "144.5e6", "--mode", "a2a"}, modulated)};

    EXPECT_EQ(unmodulatedResult, ParseResult::Ok);
    EXPECT_EQ(modulatedResult, ParseResult::Ok);
    EXPECT_FALSE(isToneModulated(*unmodulated.mode));
    EXPECT_TRUE(isToneModulated(*modulated.mode));
}

namespace {
    struct RefusedCommandLineTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view namedOption;
    };

    /**
     * @brief Render a RefusedCommandLineTestCase as its name and the option its diagnostic names for gtest
     *        listings and failure messages.
     */
    void PrintTo(const RefusedCommandLineTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {namedOption=" << testCase.namedOption << "}";
    }

    /**
     * @brief Command lines without the frequency or with one that carries a unit, with a code or a mode outside
     *        the tables, with a keying speed just outside the 8 - 15 WPM of the rules and with a callsign that
     *        is not 1 - 15 letters, digits or slashes.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{
                .name = "NoFrequency", .arguments = {"pifoxhunt", "--code", "MOE"}, .namedOption = "--freq"},
            RefusedCommandLineTestCase{.name        = "FrequencyWithAUnit",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55MHz", "--code", "MOE"},
                                       .namedOption = "--freq"},
            RefusedCommandLineTestCase{.name        = "CodeOutsideTheTransmitterTable",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--code", "MOX"},
                                       .namedOption = "--code"},
            RefusedCommandLineTestCase{.name        = "ModeOutsideTheModeTable",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--mode", "F3E"},
                                       .namedOption = "--mode"},
            RefusedCommandLineTestCase{.name        = "SpeedBelowTheRules",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--wpm", "7.9"},
                                       .namedOption = "--wpm"},
            RefusedCommandLineTestCase{.name        = "SpeedAboveTheRules",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--wpm", "15.1"},
                                       .namedOption = "--wpm"},
            RefusedCommandLineTestCase{.name        = "EmptyCallsign",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--callsign", ""},
                                       .namedOption = "--callsign"},
            RefusedCommandLineTestCase{.name        = "CallsignWithASpace",
                                       .arguments   = {"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0 CAL"},
                                       .namedOption = "--callsign"},
            RefusedCommandLineTestCase{.name      = "CallsignOfSixteenCharacters",
                                       .arguments = {"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0CALQ0CALQ0CALQ"},
                                       .namedOption = "--callsign"},
        };
    }
}  // namespace

class PifoxhuntRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line that cannot be sent as written is refused with a diagnostic that names the option at
 *        fault.
 */
TEST_P(PifoxhuntRefusedCommandLineTest, RefusesTheCommandLine) {
    const auto& testCase{GetParam()};
    FoxhuntParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.namedOption), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PifoxhuntRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FoxTransmitterTestCase {
        std::string_view name;
        std::string_view code;
        int expectedMinute{};  ///< Minute of the 5-minute cycle, 0 for the finish beacon.
    };

    /**
     * @brief Render a FoxTransmitterTestCase as its name and its minute for gtest listings and failure messages.
     */
    void PrintTo(const FoxTransmitterTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedMinute=" << testCase.expectedMinute << "}";
    }

    /**
     * @brief The transmitters of 28.2 of the rules: the finish beacon sends MO continuously, transmitters No. 1 -
     *        5 send MOE, MOI, MOS, MOH and MO5 in the first to the fifth minute of the 5-minute cycle. A code
     *        written in lower case names the same transmitter.
     */
    std::vector<FoxTransmitterTestCase> makeFoxTransmitterTestCases() {
        return {
            FoxTransmitterTestCase{.name = "FinishBeacon", .code = "MO", .expectedMinute = 0},
            FoxTransmitterTestCase{.name = "TransmitterNo1", .code = "MOE", .expectedMinute = 1},
            FoxTransmitterTestCase{.name = "TransmitterNo2", .code = "MOI", .expectedMinute = 2},
            FoxTransmitterTestCase{.name = "TransmitterNo3", .code = "MOS", .expectedMinute = 3},
            FoxTransmitterTestCase{.name = "TransmitterNo4", .code = "MOH", .expectedMinute = 4},
            FoxTransmitterTestCase{.name = "TransmitterNo5", .code = "MO5", .expectedMinute = 5},
            FoxTransmitterTestCase{.name = "TransmitterNo1InLowerCase", .code = "moe", .expectedMinute = 1},
        };
    }
}  // namespace

class PifoxhuntTransmitterTest : public ::testing::TestWithParam<FoxTransmitterTestCase> {};

/**
 * @brief Every --code value, in either case of its letters, selects the transmitter that operates in the minute
 *        the rules give its code.
 */
TEST_P(PifoxhuntTransmitterTest, SelectsTheOperatingMinuteOfTheCode) {
    const auto& testCase{GetParam()};
    FoxhuntParameters params;

    const ParseResult result{
        parseCommandLine({"pifoxhunt", "--freq", "3.55e6", "--code", std::string{testCase.code}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmitter->minute, testCase.expectedMinute);
}

INSTANTIATE_TEST_SUITE_P(TransmitterTable, PifoxhuntTransmitterTest, ::testing::ValuesIn(makeFoxTransmitterTestCases()),
                         [](const ::testing::TestParamInfo<FoxTransmitterTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct KeyingSpeedTestCase {
        std::string_view name;
        std::string_view wpm;
        std::size_t expectedSymbolSamples{};
    };

    /**
     * @brief Render a KeyingSpeedTestCase as its name and the expected symbol length for gtest listings and
     *        failure messages.
     */
    void PrintTo(const KeyingSpeedTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {wpm=" << testCase.wpm << ", expectedSymbolSamples=" << testCase.expectedSymbolSamples
            << "}";
    }

    /**
     * @brief Both ends of the 8 - 15 WPM of T2.6 and T2.8 of the rules and speeds between them.
     *
     * A symbol lasts 1.2 s divided by the speed in WPM, the PARIS convention: 150, 120, 92.31 and 80 ms, which
     * are 300, 240, 185 (184.6) and 160 samples of the 2 kHz DMA rate.
     */
    std::vector<KeyingSpeedTestCase> makeKeyingSpeedTestCases() {
        return {
            KeyingSpeedTestCase{.name = "SlowestOfTheRules", .wpm = "8", .expectedSymbolSamples = 300},
            KeyingSpeedTestCase{.name = "TenWpm", .wpm = "10", .expectedSymbolSamples = 240},
            KeyingSpeedTestCase{.name = "ThirteenWpm", .wpm = "13", .expectedSymbolSamples = 185},
            KeyingSpeedTestCase{.name = "FastestOfTheRules", .wpm = "15", .expectedSymbolSamples = 160},
        };
    }
}  // namespace

class PifoxhuntKeyingSpeedTest : public ::testing::TestWithParam<KeyingSpeedTestCase> {};

/**
 * @brief A keying speed within the range of the rules is accepted and gives a symbol the whole number of samples
 *        nearest to its length.
 */
TEST_P(PifoxhuntKeyingSpeedTest, GivesASymbolItsNumberOfSamples) {
    const auto& testCase{GetParam()};
    FoxhuntParameters params;

    const ParseResult result{
        parseCommandLine({"pifoxhunt", "--freq", "3.55e6", "--wpm", std::string{testCase.wpm}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(samplesPerSymbol(params.wpm), testCase.expectedSymbolSamples);
}

INSTANTIATE_TEST_SUITE_P(KeyingSpeeds, PifoxhuntKeyingSpeedTest, ::testing::ValuesIn(makeKeyingSpeedTestCases()),
                         [](const ::testing::TestParamInfo<KeyingSpeedTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Keying of rendered samples as a string: 1 for a sample with the carrier on, 0 for one with it off.
     */
    std::string keyingOf(const std::vector<std::complex<float>>& samples) {
        std::string keying;
        keying.reserve(samples.size());
        for (const std::complex<float>& sample: samples) {
            keying += sample.imag() != 0.0F ? '1' : '0';
        }
        return keying;
    }

    /**
     * @brief Pad drive levels of rendered samples, the imaginary parts: 0 for the carrier off.
     */
    std::vector<float> levelsOf(const std::vector<std::complex<float>>& samples) {
        std::vector<float> levels;
        levels.reserve(samples.size());
        for (const std::complex<float>& sample: samples) {
            levels.push_back(sample.imag());
        }
        return levels;
    }
}  // namespace

/**
 * @brief The code is keyed after its Morse code: a dash three symbols long, a symbol between the signals of a
 *        character, three between two characters and seven behind the code.
 *
 * M is two dashes and O three, so MO with one sample per symbol is 1110111000, 11101110111000 and the four
 * symbols that make the gap behind the O a word space.
 */
TEST(PifoxhuntRenderCodeTest, KeysTheMorseCodeOfTheText) {
    constexpr std::size_t oneSamplePerSymbol{1};

    const auto samples{renderCode("MO", modeNamed("A1A"), oneSamplePerSymbol)};

    EXPECT_EQ(keyingOf(samples),
              "1110111000"
              "11101110111000"
              "0000");
}

/**
 * @brief Every symbol is held for the samples of a symbol.
 *
 * E is one dot: with five samples per symbol, five samples with the carrier on and the 35 of the seven silent
 * symbols behind it.
 */
TEST(PifoxhuntRenderCodeTest, HoldsEverySymbolForItsSamples) {
    constexpr std::size_t symbolSamples{5};

    const auto samples{renderCode("E", modeNamed("A1A"), symbolSamples)};

    EXPECT_EQ(keyingOf(samples), std::string(5, '1') + std::string(35, '0'));
}

/**
 * @brief A key-down symbol of the A1A mode drives the carrier at one level without a frequency offset.
 *
 * T is one dash: three symbols of four samples, twelve samples at that level.
 */
TEST(PifoxhuntRenderCodeTest, KeysAnUnmodulatedCarrierInA1a) {
    constexpr std::size_t symbolSamples{4};

    const auto samples{renderCode("T", modeNamed("A1A"), symbolSamples)};
    const std::complex<float> firstKeyDownSample{samples.front()};

    EXPECT_GT(firstKeyDownSample.imag(), 0.0F);
    EXPECT_FLOAT_EQ(firstKeyDownSample.real(), 0.0F);
    EXPECT_TRUE(std::all_of(samples.begin(), samples.begin() + 12, [firstKeyDownSample](std::complex<float> sample) {
        return sample == firstKeyDownSample;
    }));
}

/**
 * @brief A key-down symbol of a tone-modulated mode alternates between the two levels of the mode with every half
 *        period of the 1000 Hz tone, one sample of the 2 kHz DMA rate, and the tone starts anew with every signal.
 *
 * I is two dots. With three samples per symbol each dot is the levels 5, 2, 5: a tone that paused in the gap
 * would give the second dot 2, 5, 2.
 */
TEST(PifoxhuntRenderCodeTest, ModulatesAKeyDownSymbolWithTheToneFromItsStart) {
    constexpr EmissionMode toneModulatedMode{.name = "tone", .firstHalfLevel = 5, .secondHalfLevel = 2};
    constexpr std::size_t symbolSamples{3};
    const std::vector<float> expectedStart{5.0F, 2.0F, 5.0F, 0.0F, 0.0F, 0.0F, 5.0F, 2.0F, 5.0F, 0.0F};

    auto levels{levelsOf(renderCode("I", toneModulatedMode, symbolSamples))};
    levels.resize(expectedStart.size());

    EXPECT_EQ(levels, expectedStart);
}

/**
 * @brief The longest code and the identification of the longest callsign fit into a minute at the lowest speed.
 *
 * MO5 with its word space is 40 symbols. DE, a word space, fifteen times the 0 - five dashes, the longest
 * character of a callsign - and a word space are 10 + 4 + 4 + 15 * 22 + 4 = 352 symbols. Together they take
 * 392 symbols of 150 ms at 8 WPM, 58.8 s.
 */
TEST(PifoxhuntRenderCodeTest, FitsTheLongestCodeAndIdentificationIntoAMinute) {
    constexpr std::size_t minuteSamples{60 * static_cast<std::size_t>(SAMPLE_RATE)};
    const std::size_t symbolSamples{samplesPerSymbol(MIN_WPM)};
    const std::string identification{"DE " + std::string(MAX_CALLSIGN_LENGTH, '0')};

    const auto codeSamples{renderCode("MO5", modeNamed("A1A"), symbolSamples)};
    const auto identificationSamples{renderCode(identification, modeNamed("A1A"), symbolSamples)};

    EXPECT_EQ(codeSamples.size(), 40 * symbolSamples);
    EXPECT_EQ(identificationSamples.size(), 352 * symbolSamples);
    EXPECT_LE(codeSamples.size() + identificationSamples.size(), minuteSamples);
}

namespace {
    /**
     * @brief Start of a 5-minute cycle of the system clock: 12:35:00 UTC of a day.
     *
     * A day has a whole number of cycles, so every cycle starts a multiple of 5 minutes after 0:00.
     */
    constexpr TimePoint CYCLE_START{std::chrono::sys_days{std::chrono::year{2026} / std::chrono::December / 11} +
                                    std::chrono::hours{12} + std::chrono::minutes{35}};

    struct OperatingPeriodTestCase {
        std::string_view name;
        std::string_view code;
        milliseconds nowInCycle{};       ///< Time of the reading behind the start of the cycle.
        seconds expectedStartInCycle{};  ///< Start of the operating period behind the start of the cycle.
    };

    /**
     * @brief Render an OperatingPeriodTestCase as its name, the time of the reading and the expected start for
     *        gtest listings and failure messages.
     */
    void PrintTo(const OperatingPeriodTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {code=" << testCase.code << ", nowInCycle=" << testCase.nowInCycle.count()
            << " ms, expectedStartInCycle=" << testCase.expectedStartInCycle.count() << " s}";
    }

    /**
     * @brief Readings of the clock before, at both ends of, inside and behind the minute of a transmitter, and
     *        readings for the finish beacon.
     *
     * 28.2 of the rules: transmitter No. n operates in the n-th minute of the 5-minute cycle, the finish beacon
     * continuously. Transmitter No. 3 operates from 120 s to 180 s of the cycle and next from 420 s on;
     * transmitter No. 1 from 0 s and next from 300 s on, No. 5 from 240 s.
     */
    std::vector<OperatingPeriodTestCase> makeOperatingPeriodTestCases() {
        return {
            OperatingPeriodTestCase{.name                 = "BeforeItsMinute",
                                    .code                 = "MOS",
                                    .nowInCycle           = seconds{30},
                                    .expectedStartInCycle = seconds{120}},
            OperatingPeriodTestCase{.name                 = "AtTheStartOfItsMinute",
                                    .code                 = "MOS",
                                    .nowInCycle           = seconds{120},
                                    .expectedStartInCycle = seconds{120}},
            OperatingPeriodTestCase{.name                 = "InsideItsMinute",
                                    .code                 = "MOS",
                                    .nowInCycle           = milliseconds{159'999},
                                    .expectedStartInCycle = seconds{120}},
            OperatingPeriodTestCase{.name                 = "AtTheEndOfItsMinute",
                                    .code                 = "MOS",
                                    .nowInCycle           = seconds{180},
                                    .expectedStartInCycle = seconds{420}},
            OperatingPeriodTestCase{.name                 = "BehindItsMinute",
                                    .code                 = "MOS",
                                    .nowInCycle           = seconds{250},
                                    .expectedStartInCycle = seconds{420}},
            OperatingPeriodTestCase{.name                 = "FirstTransmitterAtTheStartOfTheCycle",
                                    .code                 = "MOE",
                                    .nowInCycle           = seconds{0},
                                    .expectedStartInCycle = seconds{0}},
            OperatingPeriodTestCase{.name                 = "FirstTransmitterBehindItsMinute",
                                    .code                 = "MOE",
                                    .nowInCycle           = seconds{60},
                                    .expectedStartInCycle = seconds{300}},
            OperatingPeriodTestCase{.name                 = "LastTransmitterInTheLastMillisecondOfTheCycle",
                                    .code                 = "MO5",
                                    .nowInCycle           = milliseconds{299'999},
                                    .expectedStartInCycle = seconds{240}},
            OperatingPeriodTestCase{.name                 = "FinishBeaconInsideAMinute",
                                    .code                 = "MO",
                                    .nowInCycle           = milliseconds{83'500},
                                    .expectedStartInCycle = seconds{60}},
            OperatingPeriodTestCase{.name                 = "FinishBeaconAtTheStartOfAMinute",
                                    .code                 = "MO",
                                    .nowInCycle           = seconds{240},
                                    .expectedStartInCycle = seconds{240}},
        };
    }
}  // namespace

class PifoxhuntOperatingPeriodTest : public ::testing::TestWithParam<OperatingPeriodTestCase> {};

/**
 * @brief The operating period that holds a reading of the clock, or the next one behind it, starts with the
 *        minute of the transmitter in the 5-minute cycle of the clock, with every minute for the finish beacon.
 */
TEST_P(PifoxhuntOperatingPeriodTest, StartsWithTheMinuteOfTheTransmitter) {
    const auto& testCase{GetParam()};

    const TimePoint periodStart{operatingPeriodStart(transmitterOf(testCase.code), CYCLE_START + testCase.nowInCycle)};

    EXPECT_EQ(periodStart, CYCLE_START + testCase.expectedStartInCycle);
}

INSTANTIATE_TEST_SUITE_P(ClockReadings, PifoxhuntOperatingPeriodTest,
                         ::testing::ValuesIn(makeOperatingPeriodTestCases()),
                         [](const ::testing::TestParamInfo<OperatingPeriodTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CodeSlotTestCase {
        std::string_view name;
        std::string_view code;
        milliseconds nowInCycle{};  ///< Time the code would start behind the start of the cycle.
        milliseconds codeDuration{};
        milliseconds idDuration{};  ///< Zero for a transmitter without an identification.
        bool expectedFits{};
        bool expectedLast{};
        std::optional<seconds> expectedNextPeriodInCycle;  ///< Start of the next period for a code that does not fit.
    };

    /**
     * @brief Render a CodeSlotTestCase as its name and the expected answers for gtest listings and failure
     *        messages.
     */
    void PrintTo(const CodeSlotTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {expectedFits=" << testCase.expectedFits
            << ", expectedLast=" << testCase.expectedLast << "}";
    }

    /**
     * @brief Codes of 4.8 s (MOE at 8 WPM: 32 symbols of 150 ms) in the minute of transmitter No. 1, 0 - 60 s of
     *        the cycle, without and with an identification of 10 s, a code of transmitter No. 3 ahead of its
     *        minute and codes of the finish beacon.
     *
     * T2.4 of the rules: "When not scheduled to be transmitting, neither the transmitter nor its antenna may
     * radiate any RF energy", and 27.6: an identification "can only be transmitted during the active minute". So a
     * code is sent only when it ends, with the identification behind the last one, inside the minute; the finish
     * beacon with an identification keeps to the minutes of the clock in the same way. A code is the last one
     * unless another code and the identification fit behind it with 32 ms to spare, the time of two blocks of the
     * DMA engine.
     */
    std::vector<CodeSlotTestCase> makeCodeSlotTestCases() {
        return {
            CodeSlotTestCase{.name                      = "BeforeTheMinuteOfTheTransmitter",
                             .code                      = "MOS",
                             .nowInCycle                = seconds{30},
                             .codeDuration              = milliseconds{5'400},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = seconds{120}},
            CodeSlotTestCase{.name                      = "FirstCodeOfTheMinute",
                             .code                      = "MOE",
                             .nowInCycle                = seconds{0},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeThatEndsWithTheMinute",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{55'200},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeThatWouldEndBehindTheMinute",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{55'201},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = seconds{300}},
            CodeSlotTestCase{.name                      = "NextCodeFitsWithTheSpareTime",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{50'368},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "NextCodeFitsWithoutTheSpareTime",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{50'369},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "LastCodeLeavesTheTimeOfTheIdentification",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{43'200},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{10'000},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeAheadOfTheLastOneBeforeTheIdentification",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{38'400},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{10'000},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "NoTimeForACodeAndTheIdentification",
                             .code                      = "MOE",
                             .nowInCycle                = milliseconds{48'000},
                             .codeDuration              = milliseconds{4'800},
                             .idDuration                = milliseconds{10'000},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = seconds{300}},
            CodeSlotTestCase{.name                      = "FinishBeaconWithAnIdentificationWaitsForTheNextMinute",
                             .code                      = "MO",
                             .nowInCycle                = seconds{57},
                             .codeDuration              = milliseconds{4'200},
                             .idDuration                = milliseconds{10'000},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = seconds{60}},
        };
    }
}  // namespace

class PifoxhuntCodeSlotTest : public ::testing::TestWithParam<CodeSlotTestCase> {};

/**
 * @brief A code is sent only when it and the identification end inside the operating period, and it is the last
 *        one of the period when no further code fits behind it.
 */
TEST_P(PifoxhuntCodeSlotTest, PlacesTheCodeInTheOperatingPeriod) {
    const auto& testCase{GetParam()};

    const auto slot{codeSlot(
        transmitterOf(testCase.code), CYCLE_START + testCase.nowInCycle, testCase.codeDuration, testCase.idDuration)};

    EXPECT_EQ(slot.fits, testCase.expectedFits);
    EXPECT_EQ(slot.last, testCase.expectedLast);
    if (testCase.expectedNextPeriodInCycle.has_value()) {
        EXPECT_EQ(slot.nextPeriod, CYCLE_START + testCase.expectedNextPeriodInCycle.value());
    }
}

INSTANTIATE_TEST_SUITE_P(CodeStarts, PifoxhuntCodeSlotTest, ::testing::ValuesIn(makeCodeSlotTestCases()),
                         [](const ::testing::TestParamInfo<CodeSlotTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pifoxhunt::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PifoxhuntRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifoxhuntRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pifoxhunt", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PifoxhuntRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pifoxhunt"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
