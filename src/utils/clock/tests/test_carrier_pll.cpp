/**
 * @file test_carrier_pll.cpp
 * @brief Unit tests for the carrier PLL divider choice, the carrier step of its settings and the integer
 *        steps of the PLL multiplier.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "carrier_pll.h"
#include "fake_clock.h"

namespace {
    struct PllDividerChoiceTestCase {
        std::string_view name;
        bool pi4{};
        uint64_t frequency{};
        int guardBand{};
        int result{};
        std::string_view expectedError;  ///< The diagnostic; empty when the carrier is accepted.
    };

    /**
     * @brief Render a PllDividerChoiceTestCase as its name and carrier for gtest listings and
     *        failure messages.
     */
    void PrintTo(const PllDividerChoiceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {frequency=" << testCase.frequency << "}";
    }

    /**
     * @brief Carriers librpitx has a divider for on the two SoC families, and those without one: above
     *        the limit of any board, above the range of the board, and on either family below the
     *        carrier at which the largest divider reaches the minimum rate of the PLL.
     */
    std::vector<PllDividerChoiceTestCase> makePllDividerChoiceTestCases() {
        return {
            PllDividerChoiceTestCase{.name          = "AcceptedOnBcm2711",
                                     .pi4           = true,
                                     .frequency     = 434'000'000,
                                     .guardBand     = 0,
                                     .result        = 0,
                                     .expectedError = ""},
            PllDividerChoiceTestCase{.name          = "AcceptedOnBcm2835",
                                     .pi4           = false,
                                     .frequency     = 434'000'000,
                                     .guardBand     = 48'000,
                                     .result        = 0,
                                     .expectedError = ""},
            PllDividerChoiceTestCase{
                .name      = "RefusedAboveTheLimitOfAnyBoard",
                .pi4       = true,
                .frequency = 2'000'000'001,
                .guardBand = 0,
                .result    = 0,
                .expectedError =
                    "no PLL setting generates a 2000000001 Hz carrier on any board (the limit is 2000000000 Hz)"},
            PllDividerChoiceTestCase{.name          = "RefusedAboveTheRangeOfTheBoard",
                                     .pi4           = true,
                                     .frequency     = 1'296'000'000,
                                     .guardBand     = 10'000,
                                     .result        = -1,
                                     .expectedError = "no PLL setting generates a 1296000000 Hz carrier on this board"},
            PllDividerChoiceTestCase{
                .name      = "RefusedBelowTheMinimumRateOnBcm2711",
                .pi4       = true,
                .frequency = 50'000,
                .guardBand = 0,
                .result    = -1,
                .expectedError =
                    "no PLL setting generates a 50000 Hz carrier on this board (the PLL would run at 409500000 Hz, "
                    "below its 600000000 Hz minimum); use a higher carrier frequency"},
            PllDividerChoiceTestCase{
                .name      = "RefusedBelowTheMinimumRateOnBcm2835",
                .pi4       = false,
                .frequency = 100'000,
                .guardBand = 0,
                .result    = -1,
                .expectedError =
                    "no PLL setting generates a 100000 Hz carrier on this board (the PLL would run at 409500000 Hz, "
                    "below its 600000000 Hz minimum); use a higher carrier frequency"},
        };
    }
}  // namespace

class PllDividerChoiceTest : public ::testing::TestWithParam<PllDividerChoiceTestCase> {};

/**
 * @brief The divider choice accepts the carriers librpitx finds a divider for and refuses the others with
 *        their diagnostic.
 */
TEST_P(PllDividerChoiceTest, RefusesWithoutASetting) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .result = testCase.result};

    if (testCase.expectedError.empty()) {
        EXPECT_NO_THROW(rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand));
        return;
    }
    try {
        rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand);
        FAIL() << "the carrier was accepted";
    } catch (const std::runtime_error& error) {
        EXPECT_EQ(std::string_view{error.what()}, testCase.expectedError);
    }
}

/**
 * @brief ComputeBestLO gets the PLL frequency (twice the carrier on BCM2711) and the guard band unchanged.
 */
TEST_P(PllDividerChoiceTest, PassesThePllFrequencyAndTheGuardBand) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .result = testCase.result};

    try {
        rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand);
    } catch (const std::runtime_error& error) {
        EXPECT_FALSE(testCase.expectedError.empty()) << error.what();
    }

    if (testCase.frequency > rpitx::clock::MAX_CARRIER_FREQUENCY_HZ) {
        EXPECT_EQ(fakeClock.requestedGuardBand, -1) << "ComputeBestLO must not run above the limit";
        return;
    }
    EXPECT_EQ(fakeClock.requestedFrequency, testCase.frequency * (testCase.pi4 ? 2U : 1U));
    EXPECT_EQ(fakeClock.requestedGuardBand, testCase.guardBand);
}

INSTANTIATE_TEST_SUITE_P(TransmitterCarriers, PllDividerChoiceTest,
                         ::testing::ValuesIn(makePllDividerChoiceTestCases()),
                         [](const ::testing::TestParamInfo<PllDividerChoiceTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CarrierStepTestCase {
        std::string_view name;
        bool pi4{};
        int divider{};
        double clockCorrectionPpm{};
        double expectedStepHz{};
    };

    /**
     * @brief Render a CarrierStepTestCase as its name, divider, clock correction and expected step for gtest
     *        listings and failure messages.
     */
    void PrintTo(const CarrierStepTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {divider=" << testCase.divider
            << ", clockCorrectionPpm=" << testCase.clockCorrectionPpm << ", expectedStepHz=" << testCase.expectedStepHz
            << "}";
    }

    /**
     * @brief The four ways clkgpio::GetMasterFrac turns a carrier into the PLL multiplier: with divider 1
     *        (the pre-divider of the earlier SoCs) and with a plain divider, on the 54 MHz crystal of
     *        BCM2711 and on the 19.2 MHz crystal of the earlier SoCs; and on a crystal frequency corrected
     *        by 200 ppm either way.
     */
    std::vector<CarrierStepTestCase> makeCarrierStepTestCases() {
        return {
            // 434 MHz on BCM2711: multiplier = 2 * carrier / crystal.
            CarrierStepTestCase{
                .name = "DividerOneOnBcm2711", .pi4 = true, .divider = 1, .expectedStepHz = 54.0e6 / 2.0 / 1'048'576.0},
            // 144.5 MHz on BCM2711: multiplier = 2 * 5 * carrier / crystal.
            CarrierStepTestCase{
                .name = "DividerOnBcm2711", .pi4 = true, .divider = 5, .expectedStepHz = 54.0e6 / 10.0 / 1'048'576.0},
            // 868 MHz on BCM2835: multiplier = carrier / (2 * crystal).
            CarrierStepTestCase{.name           = "PredividerOnBcm2835",
                                .pi4            = false,
                                .divider        = 1,
                                .expectedStepHz = 19.2e6 * 2.0 / 1'048'576.0},
            // 434 MHz on BCM2835: multiplier = 3 * carrier / crystal.
            CarrierStepTestCase{
                .name = "DividerOnBcm2835", .pi4 = false, .divider = 3, .expectedStepHz = 19.2e6 / 3.0 / 1'048'576.0},
            // A crystal that runs 200 ppm fast is given as a correction of -200 ppm: 54 010 800 Hz.
            CarrierStepTestCase{.name               = "FastCrystalOnBcm2711",
                                .pi4                = true,
                                .divider            = 1,
                                .clockCorrectionPpm = -200.0,
                                .expectedStepHz     = 54'010'800.0 / 2.0 / 1'048'576.0},
            // A crystal that runs 200 ppm slow: 19 196 160 Hz.
            CarrierStepTestCase{.name               = "SlowCrystalOnBcm2835",
                                .pi4                = false,
                                .divider            = 3,
                                .clockCorrectionPpm = 200.0,
                                .expectedStepHz     = 19'196'160.0 / 3.0 / 1'048'576.0},
        };
    }
}  // namespace

class CarrierStepTest : public ::testing::TestWithParam<CarrierStepTestCase> {};

/**
 * @brief The carrier step is the corrected crystal frequency over the multiplier scale and the 2^20 fraction
 *        units: 25.7 Hz and 5.1 Hz on BCM2711, 36.6 Hz and 6.1 Hz on BCM2835 for the settings without a
 *        correction.
 */
TEST_P(CarrierStepTest, FollowsTheMultiplierOfTheSetting) {
    const auto& testCase{GetParam()};
    const FakeClock fakeClock{.pi_is_2711         = testCase.pi4,
                              .PllFixDivider      = testCase.divider,
                              .clockCorrectionPpm = testCase.clockCorrectionPpm};

    EXPECT_DOUBLE_EQ(rpitx::clock::carrierStepHz(fakeClock), testCase.expectedStepHz);
}

INSTANTIATE_TEST_SUITE_P(PllSettings, CarrierStepTest, ::testing::ValuesIn(makeCarrierStepTestCases()),
                         [](const ::testing::TestParamInfo<CarrierStepTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct IntegerStepCrossingTestCase {
        std::string_view name;
        bool pi4{};
        int divider{};
        double carrier{};
        double clockCorrectionPpm{};
        double lowestDeviation{};
        double highestDeviation{};
        bool expectedCrossing{};
    };

    /**
     * @brief Render an IntegerStepCrossingTestCase as its name, carrier, clock correction, range and expected
     *        outcome for gtest listings and failure messages.
     */
    void PrintTo(const IntegerStepCrossingTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {carrier=" << testCase.carrier
            << ", clockCorrectionPpm=" << testCase.clockCorrectionPpm << ", range=[" << testCase.lowestDeviation << ", "
            << testCase.highestDeviation << "], expectedCrossing=" << testCase.expectedCrossing << "}";
    }

    /**
     * @brief Ranges around the integer step at 432 MHz of BCM2711 with divider 1, whose steps lie
     *        27 MHz apart; ranges as wide as that distance, less than one unit of the fraction narrower
     *        and a little narrower; ranges a little wider and a little narrower than the distance a
     *        clock correction of 100 ppm leaves of it and a little wider than twice that; and ranges as
     *        wide as and a little narrower than the 9.6 MHz of divider 2 on BCM2835.
     */
    std::vector<IntegerStepCrossingTestCase> makeIntegerStepCrossingTestCases() {
        return {
            IntegerStepCrossingTestCase{.name             = "BandBelowTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 431'994'000.0,
                                        .lowestDeviation  = -5'000.0,
                                        .highestDeviation = 5'000.0,
                                        .expectedCrossing = false},
            IntegerStepCrossingTestCase{.name             = "BandAcrossTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 431'996'000.0,
                                        .lowestDeviation  = -5'000.0,
                                        .highestDeviation = 5'000.0,
                                        .expectedCrossing = true},
            IntegerStepCrossingTestCase{.name             = "BandAboveTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 432'006'000.0,
                                        .lowestDeviation  = -5'000.0,
                                        .highestDeviation = 5'000.0,
                                        .expectedCrossing = false},
            IntegerStepCrossingTestCase{.name             = "CarrierOnTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 432'000'000.0,
                                        .lowestDeviation  = -5'000.0,
                                        .highestDeviation = 5'000.0,
                                        .expectedCrossing = true},
            // The sample on the step itself belongs to the next integer.
            IntegerStepCrossingTestCase{.name             = "HighestDeviationOnTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 431'995'000.0,
                                        .lowestDeviation  = -5'000.0,
                                        .highestDeviation = 5'000.0,
                                        .expectedCrossing = true},
            IntegerStepCrossingTestCase{.name             = "RangeUpFromTheStep",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 432'000'000.0,
                                        .lowestDeviation  = 0.0,
                                        .highestDeviation = 2'300.0,
                                        .expectedCrossing = false},
            // An unmodulated carrier crosses no step, not even the one it sits on.
            IntegerStepCrossingTestCase{.name             = "RangeOfNoWidth",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 432'000'000.0,
                                        .lowestDeviation  = 0.0,
                                        .highestDeviation = 0.0,
                                        .expectedCrossing = false},
            // From one integer step to the next: the fraction wraps at the upper end to its value at the lower one.
            IntegerStepCrossingTestCase{.name             = "RangeAsWideAsTheStepsOnBcm2711",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 445'500'000.0,
                                        .lowestDeviation  = -13'500'000.0,
                                        .highestDeviation = 13'500'000.0,
                                        .expectedCrossing = true},
            // 10 Hz narrower, less than the 25.7 Hz of one unit of the fraction: both ends have the same fraction.
            IntegerStepCrossingTestCase{.name             = "RangeTenHertzNarrowerThanTheStepsOnBcm2711",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 445'500'010.0,
                                        .lowestDeviation  = -13'499'995.0,
                                        .highestDeviation = 13'499'995.0,
                                        .expectedCrossing = true},
            IntegerStepCrossingTestCase{.name             = "RangeNarrowerThanTheStepsOnBcm2711",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 445'500'000.0,
                                        .lowestDeviation  = -13'400'000.0,
                                        .highestDeviation = 13'400'000.0,
                                        .expectedCrossing = false},
            // At a clock correction of 100 ppm the steps lie 26'997'300 Hz apart: these ranges are 700 Hz wider.
            IntegerStepCrossingTestCase{.name               = "CorrectedStepInTheUpperHalfOnBcm2711",
                                        .pi4                = true,
                                        .divider            = 1,
                                        .carrier            = 445'500'000.0,
                                        .clockCorrectionPpm = 100.0,
                                        .lowestDeviation    = -13'499'000.0,
                                        .highestDeviation   = 13'499'000.0,
                                        .expectedCrossing   = true},
            IntegerStepCrossingTestCase{.name               = "CorrectedStepInTheLowerHalfOnBcm2711",
                                        .pi4                = true,
                                        .divider            = 1,
                                        .carrier            = 445'410'000.0,
                                        .clockCorrectionPpm = 100.0,
                                        .lowestDeviation    = -13'499'000.0,
                                        .highestDeviation   = 13'499'000.0,
                                        .expectedCrossing   = true},
            // 1300 Hz narrower than that distance: both ends stay 650 Hz clear of a step.
            IntegerStepCrossingTestCase{.name               = "RangeNarrowerThanTheCorrectedStepsOnBcm2711",
                                        .pi4                = true,
                                        .divider            = 1,
                                        .carrier            = 445'455'450.0,
                                        .clockCorrectionPpm = 100.0,
                                        .lowestDeviation    = -13'498'000.0,
                                        .highestDeviation   = 13'498'000.0,
                                        .expectedCrossing   = false},
            // Twice that distance and 1400 Hz more: the fraction rises from end to middle to end.
            IntegerStepCrossingTestCase{.name               = "CorrectedStepsInBothHalvesOnBcm2711",
                                        .pi4                = true,
                                        .divider            = 1,
                                        .carrier            = 458'999'000.0,
                                        .clockCorrectionPpm = 100.0,
                                        .lowestDeviation    = -26'998'000.0,
                                        .highestDeviation   = 26'998'000.0,
                                        .expectedCrossing   = true},
            IntegerStepCrossingTestCase{.name             = "RangeAsWideAsTheStepsOnBcm2835",
                                        .pi4              = false,
                                        .divider          = 2,
                                        .carrier          = 312'000'000.0,
                                        .lowestDeviation  = -4'800'000.0,
                                        .highestDeviation = 4'800'000.0,
                                        .expectedCrossing = true},
            IntegerStepCrossingTestCase{.name             = "RangeNarrowerThanTheStepsOnBcm2835",
                                        .pi4              = false,
                                        .divider          = 2,
                                        .carrier          = 312'000'000.0,
                                        .lowestDeviation  = -4'700'000.0,
                                        .highestDeviation = 4'700'000.0,
                                        .expectedCrossing = false},
        };
    }
}  // namespace

class IntegerStepCrossingTest : public ::testing::TestWithParam<IntegerStepCrossingTestCase> {};

/**
 * @brief A range of deviations crosses an integer step when the step lies inside it or when the range
 *        is as wide as the distance between two steps.
 */
TEST_P(IntegerStepCrossingTest, FindsTheStepInsideTheRange) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.pi_is_2711         = testCase.pi4,
                        .PllFixDivider      = testCase.divider,
                        .carrier            = testCase.carrier,
                        .clockCorrectionPpm = testCase.clockCorrectionPpm};

    EXPECT_EQ(rpitx::clock::crossesIntegerStep(fakeClock, testCase.lowestDeviation, testCase.highestDeviation),
              testCase.expectedCrossing);
}

INSTANTIATE_TEST_SUITE_P(DeviationRanges, IntegerStepCrossingTest,
                         ::testing::ValuesIn(makeIntegerStepCrossingTestCases()),
                         [](const ::testing::TestParamInfo<IntegerStepCrossingTestCase>& info) {
                             return std::string{info.param.name};
                         });
