/**
 * @file test_pifoxhunt.cpp
 * @brief Unit tests for the command line, the keying and the schedule of the amateur radio direction finding
 *        (fox hunting) transmitter, against Part B of the IARU rules for its championships.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <chrono>
#include <complex>
#include <cstddef>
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
#include "pifoxhunt.h"

namespace {
    /**
     * @brief Reading of the system clock.
     */
    using TimePoint = std::chrono::system_clock::time_point;
}  // namespace

class PifoxhuntParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief Every option of a complete command line is stored as given, without a diagnostic, the callsign in
 *        upper case.
 */
TEST_F(PifoxhuntParseArgsTest, StoresTheTransmitterAsGiven) {
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifoxhunt::parseArgs,
        {"pifoxhunt", "--freq", "144.5e6", "--code", "MOS", "--mode", "A2A", "--wpm", "12", "--callsign", "q0cal/p"},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 144'500'000U);
    EXPECT_EQ(params.transmitter, pifoxhunt::FoxTransmitter::MOS);
    EXPECT_EQ(params.mode, pifoxhunt::EmissionMode::A2A);
    EXPECT_FLOAT_EQ(params.wpm, 12.0F);
    EXPECT_EQ(params.callsign, "Q0CAL/P");
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PifoxhuntParseArgsTest, StoresTheCrystalError) {
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --code, --mode, --wpm and --callsign the transmitter is the finish beacon in the A1A mode at 8 WPM,
 *        without an identification; without --ppm the crystal error stored for the board applies.
 */
TEST_F(PifoxhuntParseArgsTest, DefaultsToTheFinishBeaconInA1aAtEightWpm) {
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmitter, pifoxhunt::FoxTransmitter::MO);
    EXPECT_EQ(params.mode, pifoxhunt::EmissionMode::A1A);
    EXPECT_FLOAT_EQ(params.wpm, 8.0F);
    EXPECT_TRUE(params.callsign.empty());
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief A callsign of the largest length, 15 letters, digits or slashes, is accepted.
 */
TEST_F(PifoxhuntParseArgsTest, StoresACallsignOfTheLargestLength) {
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0CAL/P/Q1A/Q1B"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.callsign, "Q0CAL/P/Q1A/Q1B");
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
     *        crystal error beyond 200 ppm or in hexadecimal, with a code or a mode outside the tables and with a
     *        callsign that is not 1 - 15 letters, digits or slashes.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pifoxhunt", "--code", "MOE"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55MHz", "--code", "MOE"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorBeyondTheCorrectedRange",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--ppm", "200.5"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "CrystalErrorInHexadecimal",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--ppm", "0x10"},
                                       .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "UnknownCode",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--code", "MOX"},
                                       .expectedDiagnostic = "--code: MOX not in {MO,MOE,MOI,MOS,MOH,MO5}"},
            RefusedCommandLineTestCase{.name               = "UnknownMode",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--mode", "F3E"},
                                       .expectedDiagnostic = "--mode: F3E not in {A1A,A2A}"},
            RefusedCommandLineTestCase{.name               = "EmptyCallsign",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--callsign", ""},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{.name               = "CallsignWithASpace",
                                       .arguments          = {"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0 CAL"},
                                       .expectedDiagnostic = "--callsign"},
            RefusedCommandLineTestCase{.name      = "CallsignOfSixteenCharacters",
                                       .arguments = {"pifoxhunt", "--freq", "3.55e6", "--callsign", "Q0CALQ0CALQ0CALQ"},
                                       .expectedDiagnostic = "--callsign"},
        };
    }
}  // namespace

class PifoxhuntRefusedCommandLineTest
    : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PifoxhuntRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pifoxhunt::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PifoxhuntRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FoxTransmitterTestCase {
        std::string_view name;
        std::string_view codeValue;
        pifoxhunt::FoxTransmitter expectedTransmitter{};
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
            FoxTransmitterTestCase{.name                = "FinishBeacon",
                                   .codeValue           = "MO",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MO,
                                   .expectedMinute      = 0},
            FoxTransmitterTestCase{.name                = "TransmitterNo1",
                                   .codeValue           = "MOE",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MOE,
                                   .expectedMinute      = 1},
            FoxTransmitterTestCase{.name                = "TransmitterNo2",
                                   .codeValue           = "MOI",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MOI,
                                   .expectedMinute      = 2},
            FoxTransmitterTestCase{.name                = "TransmitterNo3",
                                   .codeValue           = "MOS",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MOS,
                                   .expectedMinute      = 3},
            FoxTransmitterTestCase{.name                = "TransmitterNo4",
                                   .codeValue           = "MOH",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MOH,
                                   .expectedMinute      = 4},
            FoxTransmitterTestCase{.name                = "TransmitterNo5",
                                   .codeValue           = "MO5",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MO5,
                                   .expectedMinute      = 5},
            FoxTransmitterTestCase{.name                = "LowerCase",
                                   .codeValue           = "moe",
                                   .expectedTransmitter = pifoxhunt::FoxTransmitter::MOE,
                                   .expectedMinute      = 1},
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
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6", "--code", std::string{testCase.codeValue}}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmitter, testCase.expectedTransmitter);
    EXPECT_EQ(rpitx::cli::rowOf(pifoxhunt::FOX_TRANSMITTERS, params.transmitter).minute, testCase.expectedMinute);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PifoxhuntTransmitterTest, ::testing::ValuesIn(makeFoxTransmitterTestCases()),
                         [](const ::testing::TestParamInfo<FoxTransmitterTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct EmissionModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pifoxhunt::EmissionMode expectedMode{};
        bool expectedToneModulated{};
    };

    /**
     * @brief Render an EmissionModeTestCase as its name, the --mode value and the expected modulation for gtest
     *        listings and failure messages.
     */
    void PrintTo(const EmissionModeTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedToneModulated=" << testCase.expectedToneModulated << "}";
    }

    /**
     * @brief The two emission modes, and one of them in lower case.
     *
     * T2.6 and T2.8 of the rules: "A1A (keyed unmodulated carrier)" for the 3.5 MHz transmitters, "A2A (keyed
     * carrier modulated by AF tone ...)" for the 144 MHz ones.
     */
    std::vector<EmissionModeTestCase> makeEmissionModeTestCases() {
        return {
            EmissionModeTestCase{.name                  = "A1A",
                                 .modeValue             = "A1A",
                                 .expectedMode          = pifoxhunt::EmissionMode::A1A,
                                 .expectedToneModulated = false},
            EmissionModeTestCase{.name                  = "A2A",
                                 .modeValue             = "A2A",
                                 .expectedMode          = pifoxhunt::EmissionMode::A2A,
                                 .expectedToneModulated = true},
            EmissionModeTestCase{.name                  = "LowerCase",
                                 .modeValue             = "a2a",
                                 .expectedMode          = pifoxhunt::EmissionMode::A2A,
                                 .expectedToneModulated = true},
        };
    }
}  // namespace

class PifoxhuntEmissionModeTest : public ::testing::TestWithParam<EmissionModeTestCase> {};

/**
 * @brief Every --mode value, in either case of its letters, selects a carrier with or without the AF tone, as the
 *        rules define its mode.
 */
TEST_P(PifoxhuntEmissionModeTest, SelectsTheModulationOfTheMode) {
    const auto& testCase{GetParam()};
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
    EXPECT_EQ(pifoxhunt::isToneModulated(rpitx::cli::rowOf(pifoxhunt::EMISSION_MODES, params.mode)),
              testCase.expectedToneModulated);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PifoxhuntEmissionModeTest, ::testing::ValuesIn(makeEmissionModeTestCases()),
                         [](const ::testing::TestParamInfo<EmissionModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SpeedTestCase {
        std::string_view name;
        std::string_view wpm;
        bool expectedAccepted{};
    };

    /**
     * @brief Render a SpeedTestCase as its name, the speed and the expected outcome for gtest listings and failure
     *        messages.
     */
    void PrintTo(const SpeedTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {wpm=" << testCase.wpm
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Both ends of the 8 - 15 WPM of T2.6 and T2.8 of the rules and the speeds just outside them.
     */
    std::vector<SpeedTestCase> makeSpeedTestCases() {
        return {
            SpeedTestCase{.name = "Minimum", .wpm = "8", .expectedAccepted = true},
            SpeedTestCase{.name = "Maximum", .wpm = "15", .expectedAccepted = true},
            SpeedTestCase{.name = "BelowTheMinimum", .wpm = "7.9", .expectedAccepted = false},
            SpeedTestCase{.name = "AboveTheMaximum", .wpm = "15.1", .expectedAccepted = false},
        };
    }
}  // namespace

class PifoxhuntSpeedTest : public CapturedStreamsMixin<::testing::TestWithParam<SpeedTestCase>> {};

/**
 * @brief A keying speed of 8 - 15 WPM is accepted; one outside is refused with a diagnostic that names --wpm.
 */
TEST_P(PifoxhuntSpeedTest, AcceptsOnlyTheSpeedRangeOfTheRules) {
    const auto& testCase{GetParam()};
    pifoxhunt::FoxhuntParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pifoxhunt::parseArgs, {"pifoxhunt", "--freq", "3.55e6", "--wpm", std::string{testCase.wpm}}, params)};

    EXPECT_EQ(result == rpitx::cli::ParseResult::Ok, testCase.expectedAccepted);
    EXPECT_EQ(diagnosticOf(capturedStderr()).find("--wpm") == std::string_view::npos, testCase.expectedAccepted);
}

INSTANTIATE_TEST_SUITE_P(Boundaries, PifoxhuntSpeedTest, ::testing::ValuesIn(makeSpeedTestCases()),
                         [](const ::testing::TestParamInfo<SpeedTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SymbolLengthTestCase {
        std::string_view name;
        float wpm{};
        std::size_t expectedSymbolSamples{};
    };

    /**
     * @brief Render a SymbolLengthTestCase as its name, the speed and the expected symbol length for gtest
     *        listings and failure messages.
     */
    void PrintTo(const SymbolLengthTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {wpm=" << testCase.wpm << ", expectedSymbolSamples=" << testCase.expectedSymbolSamples
            << "}";
    }

    /**
     * @brief Both ends of the 8 - 15 WPM of the rules and a speed between them whose symbol is no whole number of
     *        samples.
     *
     * A symbol lasts 1.2 s divided by the speed in WPM, the PARIS convention: 150, 92.31 and 80 ms, which are
     * 300, 185 (184.6) and 160 samples of the 2 kHz DMA rate.
     */
    std::vector<SymbolLengthTestCase> makeSymbolLengthTestCases() {
        return {
            SymbolLengthTestCase{.name = "SlowestOfTheRules", .wpm = 8.0F, .expectedSymbolSamples = 300},
            SymbolLengthTestCase{.name = "ThirteenWpm", .wpm = 13.0F, .expectedSymbolSamples = 185},
            SymbolLengthTestCase{.name = "FastestOfTheRules", .wpm = 15.0F, .expectedSymbolSamples = 160},
        };
    }
}  // namespace

class PifoxhuntSymbolLengthTest : public ::testing::TestWithParam<SymbolLengthTestCase> {};

/**
 * @brief A symbol lasts the whole number of samples nearest to its length at the keying speed.
 */
TEST_P(PifoxhuntSymbolLengthTest, GivesASymbolItsNumberOfSamples) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(pifoxhunt::samplesPerSymbol(testCase.wpm), testCase.expectedSymbolSamples);
}

INSTANTIATE_TEST_SUITE_P(KeyingSpeeds, PifoxhuntSymbolLengthTest, ::testing::ValuesIn(makeSymbolLengthTestCases()),
                         [](const ::testing::TestParamInfo<SymbolLengthTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Keyed carrier without the AF tone.
     */
    constexpr pifoxhunt::EmissionModeSpec A1A_MODE{
        rpitx::cli::rowOf(pifoxhunt::EMISSION_MODES, pifoxhunt::EmissionMode::A1A)};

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

    const auto samples{pifoxhunt::renderCode("MO", A1A_MODE, oneSamplePerSymbol)};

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

    const auto samples{pifoxhunt::renderCode("E", A1A_MODE, symbolSamples)};

    EXPECT_EQ(keyingOf(samples), std::string(5, '1') + std::string(35, '0'));
}

/**
 * @brief A key-down symbol of a tone-modulated mode alternates between the two levels of the mode with every half
 *        period of the 1000 Hz tone, one sample of the 2 kHz DMA rate, and the tone starts anew with every signal.
 *
 * I is two dots. With three samples per symbol each dot is the levels 5, 2, 5: a tone that paused in the gap
 * would give the second dot 2, 5, 2. A sample is its level without a frequency offset: the level is its imaginary
 * part, and its real part stays 0.
 */
TEST(PifoxhuntRenderCodeTest, ModulatesAKeyDownSymbolWithTheToneFromItsStart) {
    constexpr pifoxhunt::EmissionModeSpec toneModulatedMode{
        .name = "A2A", .value = pifoxhunt::EmissionMode::A2A, .firstHalfLevel = 5, .secondHalfLevel = 2, .help = ""};
    constexpr std::size_t symbolSamples{3};
    const std::vector<std::complex<float>> expectedStart{{0.0F, 5.0F},
                                                         {0.0F, 2.0F},
                                                         {0.0F, 5.0F},
                                                         {0.0F, 0.0F},
                                                         {0.0F, 0.0F},
                                                         {0.0F, 0.0F},
                                                         {0.0F, 5.0F},
                                                         {0.0F, 2.0F},
                                                         {0.0F, 5.0F},
                                                         {0.0F, 0.0F}};

    auto samples{pifoxhunt::renderCode("I", toneModulatedMode, symbolSamples)};
    samples.resize(expectedStart.size());

    EXPECT_EQ(samples, expectedStart);
}

/**
 * @brief The longest code and the identification of the longest callsign fit into a minute at the lowest speed.
 *
 * MO5 with its word space is 40 symbols. DE, a word space, fifteen times the 0 - five dashes, the longest
 * character of a callsign - and a word space are 10 + 4 + 4 + 15 * 22 + 4 = 352 symbols. Together they take
 * 392 symbols of 150 ms at 8 WPM, 58.8 s.
 */
TEST(PifoxhuntRenderCodeTest, FitsTheLongestCodeAndIdentificationIntoAMinute) {
    constexpr std::size_t minuteSamples{60 * static_cast<std::size_t>(pifoxhunt::SAMPLE_RATE)};
    const std::size_t symbolSamples{pifoxhunt::samplesPerSymbol(pifoxhunt::MIN_WPM)};
    const std::string identification{"DE " + std::string(pifoxhunt::MAX_CALLSIGN_LENGTH, '0')};

    const auto codeSamples{pifoxhunt::renderCode("MO5", A1A_MODE, symbolSamples)};
    const auto identificationSamples{pifoxhunt::renderCode(identification, A1A_MODE, symbolSamples)};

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
        pifoxhunt::FoxTransmitter transmitter{};
        std::chrono::milliseconds nowInCycle{};       ///< Time of the reading behind the start of the cycle.
        std::chrono::seconds expectedStartInCycle{};  ///< Start of the operating period behind the start of the cycle.
    };

    /**
     * @brief Render an OperatingPeriodTestCase as its name, the time of the reading and the expected start for
     *        gtest listings and failure messages.
     */
    void PrintTo(const OperatingPeriodTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {nowInCycle=" << testCase.nowInCycle.count()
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
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOS,
                                    .nowInCycle           = std::chrono::seconds{30},
                                    .expectedStartInCycle = std::chrono::seconds{120}},
            OperatingPeriodTestCase{.name                 = "AtTheStartOfItsMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOS,
                                    .nowInCycle           = std::chrono::seconds{120},
                                    .expectedStartInCycle = std::chrono::seconds{120}},
            OperatingPeriodTestCase{.name                 = "InsideItsMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOS,
                                    .nowInCycle           = std::chrono::milliseconds{159'999},
                                    .expectedStartInCycle = std::chrono::seconds{120}},
            OperatingPeriodTestCase{.name                 = "AtTheEndOfItsMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOS,
                                    .nowInCycle           = std::chrono::seconds{180},
                                    .expectedStartInCycle = std::chrono::seconds{420}},
            OperatingPeriodTestCase{.name                 = "BehindItsMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOS,
                                    .nowInCycle           = std::chrono::seconds{250},
                                    .expectedStartInCycle = std::chrono::seconds{420}},
            OperatingPeriodTestCase{.name                 = "FirstTransmitterAtTheStartOfTheCycle",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MOE,
                                    .nowInCycle           = std::chrono::seconds{0},
                                    .expectedStartInCycle = std::chrono::seconds{0}},
            OperatingPeriodTestCase{.name                 = "LastTransmitterInTheLastMillisecondOfTheCycle",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MO5,
                                    .nowInCycle           = std::chrono::milliseconds{299'999},
                                    .expectedStartInCycle = std::chrono::seconds{240}},
            OperatingPeriodTestCase{.name                 = "FinishBeaconInsideAMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MO,
                                    .nowInCycle           = std::chrono::milliseconds{83'500},
                                    .expectedStartInCycle = std::chrono::seconds{60}},
            OperatingPeriodTestCase{.name                 = "FinishBeaconAtTheStartOfAMinute",
                                    .transmitter          = pifoxhunt::FoxTransmitter::MO,
                                    .nowInCycle           = std::chrono::seconds{240},
                                    .expectedStartInCycle = std::chrono::seconds{240}},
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

    const TimePoint periodStart{pifoxhunt::operatingPeriodStart(
        rpitx::cli::rowOf(pifoxhunt::FOX_TRANSMITTERS, testCase.transmitter), CYCLE_START + testCase.nowInCycle)};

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
        pifoxhunt::FoxTransmitter transmitter{};
        std::chrono::milliseconds nowInCycle{};  ///< Time the code would start behind the start of the cycle.
        std::chrono::milliseconds codeDuration{};
        std::chrono::milliseconds idDuration{};  ///< Zero for a transmitter without an identification.
        bool expectedFits{};
        bool expectedLast{};
        std::optional<std::chrono::seconds>
            expectedNextPeriodInCycle;  ///< Start of the next period for a code that does not fit.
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
     *        minute and a code of the finish beacon.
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
                             .transmitter               = pifoxhunt::FoxTransmitter::MOS,
                             .nowInCycle                = std::chrono::seconds{30},
                             .codeDuration              = std::chrono::milliseconds{5'400},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::chrono::seconds{120}},
            CodeSlotTestCase{.name                      = "FirstCodeOfTheMinute",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::seconds{0},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeThatEndsWithTheMinute",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{55'200},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeThatWouldEndBehindTheMinute",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{55'201},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::chrono::seconds{300}},
            CodeSlotTestCase{.name                      = "NextCodeFitsWithTheSpareTime",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{50'368},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "NextCodeFitsWithoutTheSpareTime",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{50'369},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{0},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "LastCodeLeavesTheTimeOfTheIdentification",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{43'200},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{10'000},
                             .expectedFits              = true,
                             .expectedLast              = true,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "CodeAheadOfTheLastOneBeforeTheIdentification",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{38'400},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{10'000},
                             .expectedFits              = true,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::nullopt},
            CodeSlotTestCase{.name                      = "NoTimeForACodeAndTheIdentification",
                             .transmitter               = pifoxhunt::FoxTransmitter::MOE,
                             .nowInCycle                = std::chrono::milliseconds{48'000},
                             .codeDuration              = std::chrono::milliseconds{4'800},
                             .idDuration                = std::chrono::milliseconds{10'000},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::chrono::seconds{300}},
            CodeSlotTestCase{.name                      = "FinishBeaconWithAnIdentificationWaitsForTheNextMinute",
                             .transmitter               = pifoxhunt::FoxTransmitter::MO,
                             .nowInCycle                = std::chrono::seconds{57},
                             .codeDuration              = std::chrono::milliseconds{4'200},
                             .idDuration                = std::chrono::milliseconds{10'000},
                             .expectedFits              = false,
                             .expectedLast              = false,
                             .expectedNextPeriodInCycle = std::chrono::seconds{60}},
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

    const auto slot{pifoxhunt::codeSlot(rpitx::cli::rowOf(pifoxhunt::FOX_TRANSMITTERS, testCase.transmitter),
                                        CYCLE_START + testCase.nowInCycle,
                                        testCase.codeDuration,
                                        testCase.idDuration)};

    EXPECT_EQ(slot.fits, testCase.expectedFits);
    EXPECT_EQ(slot.last, testCase.expectedLast);
    if (testCase.expectedNextPeriodInCycle.has_value()) {
        EXPECT_EQ(slot.nextPeriod, CYCLE_START + testCase.expectedNextPeriodInCycle.value());
    }
}

INSTANTIATE_TEST_SUITE_P(StartTimes, PifoxhuntCodeSlotTest, ::testing::ValuesIn(makeCodeSlotTestCases()),
                         [](const ::testing::TestParamInfo<CodeSlotTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PifoxhuntRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PifoxhuntRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pifoxhunt::run, {"pifoxhunt", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PifoxhuntRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pifoxhunt::run, {"pifoxhunt"})};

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
TEST_F(PifoxhuntRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pifoxhunt::run, {"pifoxhunt", "--freq", "1"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
