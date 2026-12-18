/**
 * @file test_carrier_pll.cpp
 * @brief Unit tests for the carrier PLL divider choice, the PLL rate and the carrier step of its settings,
 *        and the integer steps of the PLL multiplier.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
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
        int divider{};
        std::string_view expectedError;  ///< Part of the diagnostic; empty when the setting is accepted.
    };

    /**
     * @brief Render a PllDividerChoiceTestCase as its name and carrier for gtest listings and
     *        failure messages.
     */
    void PrintTo(const PllDividerChoiceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {frequency=" << testCase.frequency << ", divider=" << testCase.divider << "}";
    }

    /**
     * @brief The carriers of the transmitters as librpitx resolves them on the two SoC families.
     *
     * A PLL rate below the minimum is refused for one of two causes. The dividers that keep the PLL
     * at or above its minimum rate start at 120 for a 2.5 MHz carrier on BCM2711, where two integer
     * steps of the multiplier lie 450 kHz of the PLL frequency apart: a guard band of +-225 kHz fills
     * that distance wherever the carrier lies, one of +-224.999 kHz only at some carriers. At
     * 2.51046 MHz they start at 120 as well: +-226 kHz is wider than the steps of divider 120 and fits
     * only between those of a smaller divider, which runs the PLL below its minimum. At 7 MHz on
     * BCM2835 they start at 86 with steps 223 kHz apart, less than a guard band of +-200 kHz.
     */
    std::vector<PllDividerChoiceTestCase> makePllDividerChoiceTestCases() {
        return {
            PllDividerChoiceTestCase{.name          = "AcceptedWithDividerOneOnBcm2711",
                                     .pi4           = true,
                                     .frequency     = 700'000'000,
                                     .guardBand     = 0,
                                     .result        = 0,
                                     .divider       = 1,
                                     .expectedError = ""},
            PllDividerChoiceTestCase{.name          = "AcceptedWithADividerOnBcm2835",
                                     .pi4           = false,
                                     .frequency     = 434'000'000,
                                     .guardBand     = 48'000,
                                     .result        = 0,
                                     .divider       = 3,
                                     .expectedError = ""},
            PllDividerChoiceTestCase{.name          = "AcceptedAtTheMinimumRate",
                                     .pi4           = true,
                                     .frequency     = 100'000,
                                     .guardBand     = 0,
                                     .result        = 0,
                                     .divider       = 3000,
                                     .expectedError = ""},
            PllDividerChoiceTestCase{
                .name          = "RefusedAboveTheLimitOfAnyBoard",
                .pi4           = true,
                .frequency     = 2'000'000'001,
                .guardBand     = 0,
                .result        = 0,
                .divider       = 1,
                .expectedError = "generates a 2000000001 Hz carrier on any board (the limit is 2000000000 Hz)"},
            PllDividerChoiceTestCase{.name          = "RefusedWithoutASetting",
                                     .pi4           = true,
                                     .frequency     = 1'296'000'000,
                                     .guardBand     = 10'000,
                                     .result        = -1,
                                     .divider       = 8,
                                     .expectedError = "generates a 1296000000 Hz carrier on this board"},
            PllDividerChoiceTestCase{
                .name          = "RefusedBelowTheMinimumRate",
                .pi4           = true,
                .frequency     = 50'000,
                .guardBand     = 0,
                .result        = 0,
                .divider       = 4095,
                .expectedError = "the PLL would run at 409500000 Hz, below its 600000000 Hz minimum"},
            PllDividerChoiceTestCase{
                .name          = "RefusedWithAGuardBandAsWideAsTheSteps",
                .pi4           = true,
                .frequency     = 2'500'000,
                .guardBand     = 225'000,
                .result        = 0,
                .divider       = 103,
                .expectedError = "the PLL would run at 515000000 Hz, below its 600000000 Hz minimum"},
            PllDividerChoiceTestCase{
                .name          = "RefusedWithAGuardBandThatFitsBelowTheMinimumRateOnly",
                .pi4           = true,
                .frequency     = 2'510'460,
                .guardBand     = 226'000,
                .result        = 0,
                .divider       = 103,
                .expectedError = "the PLL would run at 517154760 Hz, below its 600000000 Hz minimum"},
            PllDividerChoiceTestCase{
                .name          = "RefusedWithAGuardBandWiderThanTheStepsOnBcm2835",
                .pi4           = false,
                .frequency     = 7'000'000,
                .guardBand     = 200'000,
                .result        = 0,
                .divider       = 37,
                .expectedError = "the PLL would run at 259000000 Hz, below its 600000000 Hz minimum"},
            PllDividerChoiceTestCase{.name      = "RefusedWithAGuardBandNarrowerThanTheSteps",
                                     .pi4       = true,
                                     .frequency = 2'500'000,
                                     .guardBand = 224'999,
                                     .result    = 0,
                                     .divider   = 103,
                                     .expectedError =
                                         "the carrier lies next to an integer step of the PLL multiplier for every "
                                         "divider that runs the PLL at 600000000 Hz or above); use another carrier "
                                         "frequency"},
        };
    }
}  // namespace

class PllDividerChoiceTest : public ::testing::TestWithParam<PllDividerChoiceTestCase> {};

/**
 * @brief The divider choice accepts the runnable settings and refuses the others with the diagnostic.
 */
TEST_P(PllDividerChoiceTest, RefusesTheSettingsTheBoardCannotRun) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .result = testCase.result, .divider = testCase.divider};

    if (testCase.expectedError.empty()) {
        EXPECT_NO_THROW(
            rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand, "subject", ""));
        return;
    }
    try {
        rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand, "subject", "");
        FAIL() << "the setting was accepted";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string{error.what()}.find(testCase.expectedError), std::string::npos) << error.what();
    }
}

/**
 * @brief ComputeBestLO gets the PLL frequency (twice the carrier on BCM2711) and the guard band unchanged.
 */
TEST_P(PllDividerChoiceTest, PassesThePllFrequencyAndTheGuardBand) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .result = testCase.result, .divider = testCase.divider};

    try {
        rpitx::clock::choosePllDivider(fakeClock, testCase.frequency, testCase.guardBand, "subject", "");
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

/**
 * @brief The diagnostic of a refused rate names the setting and the advice the caller passed.
 */
TEST(PllDividerChoiceMessageTest, NamesTheSubjectAndTheAdvice) {
    FakeClock fakeClock{.pi_is_2711 = true, .divider = 103};

    try {
        rpitx::clock::choosePllDivider(
            fakeClock, 2'500'000, 228'000, "sweeps a 456000 Hz band at 2500000 Hz", " or a smaller band");
        FAIL() << "the setting was accepted";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(),
                     "no PLL setting sweeps a 456000 Hz band at 2500000 Hz on this board (the PLL would run at "
                     "515000000 Hz, below its 600000000 Hz minimum); use a higher carrier frequency or a smaller band");
    }
}

namespace {
    struct PllRateTestCase {
        std::string_view name;
        bool pi4{};
        uint64_t pllFrequency{};
        int divider{};
        uint64_t expectedRateHz{};
    };

    /**
     * @brief Render a PllRateTestCase as its name, PLL frequency and divider for gtest listings and
     *        failure messages.
     */
    void PrintTo(const PllRateTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {pllFrequency=" << testCase.pllFrequency << ", divider=" << testCase.divider << "}";
    }

    /**
     * @brief The PLL settings librpitx chooses for the carriers of the transmitters.
     */
    std::vector<PllRateTestCase> makePllRateTestCases() {
        return {
            // 868 MHz on BCM2835: the pre-divider doubles the rate of the PLL.
            PllRateTestCase{.name           = "PredividerDoublesTheRate",
                            .pi4            = false,
                            .pllFrequency   = 868'000'000,
                            .divider        = 1,
                            .expectedRateHz = 1'736'000'000},
            // 700 MHz on BCM2711, which has no pre-divider: the PLL runs at twice the carrier.
            PllRateTestCase{.name           = "NoPredividerOnBcm2711",
                            .pi4            = true,
                            .pllFrequency   = 1'400'000'000,
                            .divider        = 1,
                            .expectedRateHz = 1'400'000'000},
            // 434 MHz on BCM2835: the PLL runs at the carrier times the divider.
            PllRateTestCase{.name           = "DividerMultipliesTheCarrier",
                            .pi4            = false,
                            .pllFrequency   = 434'000'000,
                            .divider        = 3,
                            .expectedRateHz = 1'302'000'000},
            // 100 kHz on BCM2711: the largest divider still keeps the PLL above its minimum.
            PllRateTestCase{.name           = "LargestDividerAtLowCarrier",
                            .pi4            = true,
                            .pllFrequency   = 200'000,
                            .divider        = 4095,
                            .expectedRateHz = 819'000'000},
            // 50 kHz on BCM2711: even the largest divider runs the PLL below its minimum.
            PllRateTestCase{.name           = "BelowMinimumAtLowCarrier",
                            .pi4            = true,
                            .pllFrequency   = 100'000,
                            .divider        = 4095,
                            .expectedRateHz = 409'500'000},
        };
    }
}  // namespace

class PllRateTest : public ::testing::TestWithParam<PllRateTestCase> {};

/**
 * @brief The PLL rate follows the divider, with divider 1 standing for the pre-divider of the earlier SoCs.
 */
TEST_P(PllRateTest, FollowsTheDivider) {
    const auto& testCase{GetParam()};
    const FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .PllFixDivider = testCase.divider};

    EXPECT_EQ(rpitx::clock::pllRateHz(fakeClock, testCase.pllFrequency), testCase.expectedRateHz);
}

INSTANTIATE_TEST_SUITE_P(CarrierSettings, PllRateTest, ::testing::ValuesIn(makePllRateTestCases()),
                         [](const ::testing::TestParamInfo<PllRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CarrierStepTestCase {
        std::string_view name;
        bool pi4{};
        int divider{};
        double expectedStepHz{};
    };

    /**
     * @brief Render a CarrierStepTestCase as its name, divider and expected step for gtest listings
     *        and failure messages.
     */
    void PrintTo(const CarrierStepTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {divider=" << testCase.divider << ", expectedStepHz=" << testCase.expectedStepHz
            << "}";
    }

    /**
     * @brief The four ways clkgpio::GetMasterFrac turns a carrier into the PLL multiplier: with divider 1
     *        (the pre-divider of the earlier SoCs) and with a plain divider, on the 54 MHz crystal of
     *        BCM2711 and on the 19.2 MHz crystal of the earlier SoCs.
     */
    std::vector<CarrierStepTestCase> makeCarrierStepTestCases() {
        return {
            // 700 MHz on BCM2711: multiplier = 2 * carrier / crystal.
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
        };
    }
}  // namespace

class CarrierStepTest : public ::testing::TestWithParam<CarrierStepTestCase> {};

/**
 * @brief The carrier step is the crystal frequency over the multiplier scale and the 2^20 fraction units:
 *        25.7 Hz and 5.1 Hz on BCM2711, 36.6 Hz and 6.1 Hz on BCM2835 for the settings above.
 */
TEST_P(CarrierStepTest, FollowsTheMultiplierOfTheSetting) {
    const auto& testCase{GetParam()};
    const FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .PllFixDivider = testCase.divider};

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
        double lowestDeviation{};
        double highestDeviation{};
        bool expectedCrossing{};
    };

    /**
     * @brief Render an IntegerStepCrossingTestCase as its name, carrier, range and expected outcome for
     *        gtest listings and failure messages.
     */
    void PrintTo(const IntegerStepCrossingTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {carrier=" << testCase.carrier << ", range=["
            << testCase.lowestDeviation << ", " << testCase.highestDeviation
            << "], expectedCrossing=" << testCase.expectedCrossing << "}";
    }

    /**
     * @brief Ranges around the integer step at 432 MHz of BCM2711 with divider 1, whose steps lie
     *        27 MHz apart, and ranges as wide as and a little narrower than that distance and the 9.6 MHz
     *        of divider 2 on BCM2835.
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
            // From one integer step to the next the fraction comes back to its start without a wrap.
            IntegerStepCrossingTestCase{.name             = "RangeAsWideAsTheStepsOnBcm2711",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 445'500'000.0,
                                        .lowestDeviation  = -13'500'000.0,
                                        .highestDeviation = 13'500'000.0,
                                        .expectedCrossing = true},
            IntegerStepCrossingTestCase{.name             = "RangeNarrowerThanTheStepsOnBcm2711",
                                        .pi4              = true,
                                        .divider          = 1,
                                        .carrier          = 445'500'000.0,
                                        .lowestDeviation  = -13'400'000.0,
                                        .highestDeviation = 13'400'000.0,
                                        .expectedCrossing = false},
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
    FakeClock fakeClock{.pi_is_2711 = testCase.pi4, .PllFixDivider = testCase.divider, .carrier = testCase.carrier};

    EXPECT_EQ(rpitx::clock::crossesIntegerStep(fakeClock, testCase.lowestDeviation, testCase.highestDeviation),
              testCase.expectedCrossing);
}

INSTANTIATE_TEST_SUITE_P(DeviationRanges, IntegerStepCrossingTest,
                         ::testing::ValuesIn(makeIntegerStepCrossingTestCases()),
                         [](const ::testing::TestParamInfo<IntegerStepCrossingTestCase>& info) {
                             return std::string{info.param.name};
                         });
