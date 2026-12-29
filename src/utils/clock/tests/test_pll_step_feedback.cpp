/**
 * @file test_pll_step_feedback.cpp
 * @brief Unit tests for the error feedback over the frequency step of the carrier PLL.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 13.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "fake_clock.h"
#include "pll_step_feedback.h"

namespace {
    /**
     * @brief Carrier on an integer step of the PLL multiplier of the stand-in clock, which every test leaves
     *        on BCM2711 with divider 1: 16 times half the crystal.
     */
    constexpr double INTEGER_STEP_CARRIER_HZ{432'000'000.0};

    /**
     * @brief Carrier whose PLL fraction lies far from an integer step (fraction 77672 of 1048576).
     */
    constexpr double MID_FRACTION_CARRIER_HZ{434'000'000.0};

    /**
     * @brief Highest deviation the feedback is constructed for - the white level of an SSTV picture.
     */
    constexpr float MAX_DEVIATION_HZ{2'300.0F};

    /**
     * @brief Samples of a test tone: one step of remainder moves the mean of 480 samples by 0.054 Hz.
     */
    constexpr std::size_t TONE_SAMPLES{480};

    /**
     * @brief Clock correction close to the largest one librpitx applies, in ppm: a unit of the fraction
     *        of the corrected clock is 1.000199 nominal steps.
     */
    constexpr double CLOCK_CORRECTION_PPM{-199.0};

    /**
     * @brief Deviation whose share of that correction is 119 Hz, 4.6 steps.
     */
    constexpr float WIDE_DEVIATION_HZ{600'000.0F};

    /**
     * @brief Carrier frequency change of one unit of the fraction of the stand-in clock, from its crystal: every
     *        test leaves it on BCM2711 with divider 1, where the multiplier is twice the carrier over the crystal.
     */
    [[nodiscard]] double fractionUnitHz(const FakeClock& fakeClock) {
        return static_cast<double>(fakeClock.XOSC_FREQUENCY) * (1.0 - (fakeClock.clockCorrectionPpm * 1e-6)) /
               (2.0 * 1'048'576.0);
    }

    /**
     * @brief Deviation the stand-in clock delivers for a requested one, in Hz above its unmodulated carrier.
     *
     * A request behind an integer step of the multiplier shows up as a deviation of about -27 MHz
     * (request above the step) or +27 MHz (request below the unmodulated carrier on the step).
     */
    [[nodiscard]] double deliveredDeviation(FakeClock& fakeClock, float requested) {
        const auto units{static_cast<double>(fakeClock.GetMasterFrac(requested)) -
                         static_cast<double>(fakeClock.GetMasterFrac(0.0))};
        return units * fractionUnitHz(fakeClock);
    }

    /**
     * @brief Mean of the deviations the stand-in clock delivers for the requested ones.
     */
    [[nodiscard]] double meanDeliveredDeviation(FakeClock& fakeClock, std::span<const float> requests) {
        const double sum{
            std::accumulate(requests.begin(), requests.end(), 0.0, [&fakeClock](double total, float request) {
                return total + deliveredDeviation(fakeClock, request);
            })};
        return sum / static_cast<double>(requests.size());
    }
}  // namespace

namespace {
    struct ToneTestCase {
        std::string_view name;
        double carrier{};
        float tone{};
    };

    /**
     * @brief Render a ToneTestCase as its name, carrier and tone for gtest listings and failure messages.
     */
    void PrintTo(const ToneTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {carrier=" << testCase.carrier << ", tone=" << testCase.tone << "}";
    }

    /**
     * @brief Tones between two units of the fraction: the sync, black and white tones of an SSTV signal at a
     *        carrier far from an integer step (46.6, 58.3 and 89.3 units), a level on a carrier that sits on
     *        an integer step (73.8 units from fraction 0), and a tone smaller than one unit.
     */
    std::vector<ToneTestCase> makeToneTestCases() {
        return {
            ToneTestCase{.name = "SyncTone", .carrier = MID_FRACTION_CARRIER_HZ, .tone = 1'200.0F},
            ToneTestCase{.name = "BlackLevel", .carrier = MID_FRACTION_CARRIER_HZ, .tone = 1'500.0F},
            ToneTestCase{.name = "WhiteLevel", .carrier = MID_FRACTION_CARRIER_HZ, .tone = 2'300.0F},
            ToneTestCase{.name = "LevelOnAnIntegerStepCarrier", .carrier = INTEGER_STEP_CARRIER_HZ, .tone = 1'900.5F},
            ToneTestCase{.name = "ToneBelowOneStep", .carrier = MID_FRACTION_CARRIER_HZ, .tone = 10.0F},
        };
    }
}  // namespace

class PllStepFeedbackToneTest : public ::testing::TestWithParam<ToneTestCase> {};

/**
 * @brief A constant tone is delivered exactly on average although every sample lands on the 25.7 Hz grid.
 *
 * The remainder the feedback carries is smaller than one step, so the sum of the delivered
 * deviations differs from the sum of the requested ones by less than one step and their mean
 * over 480 samples by less than 0.054 Hz - without the feedback every sample would be rounded
 * down the same way, up to a whole step off. No single sample is a step or more away from the tone.
 */
TEST_P(PllStepFeedbackToneTest, DeliversTheToneOnAverage) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.carrier = testCase.carrier};
    const double stepHz{fractionUnitHz(fakeClock)};
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, testCase.tone);

    pllStepFeedback.apply(samples);

    EXPECT_NEAR(meanDeliveredDeviation(fakeClock, samples),
                static_cast<double>(testCase.tone),
                stepHz / static_cast<double>(TONE_SAMPLES));
    for (const float sample: samples) {
        EXPECT_LT(std::abs(deliveredDeviation(fakeClock, sample) - static_cast<double>(testCase.tone)), stepHz);
    }
}

INSTANTIATE_TEST_SUITE_P(DeviationsAndCarriers, PllStepFeedbackToneTest, ::testing::ValuesIn(makeToneTestCases()),
                         [](const ::testing::TestParamInfo<ToneTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The remainder survives from one apply() call to the next.
 *
 * The transmitter feeds the feedback block by block, here one sample per call: with the remainder
 * kept, the mean of 480 samples of a 1200 Hz tone is within 0.054 Hz of the tone; a feedback that
 * started every call from zero would round each sample down to 46 units, 15.5 Hz below it.
 */
TEST(PllStepFeedbackTest, KeepsTheRemainderBetweenCalls) {
    constexpr float tone{1'200.0F};
    FakeClock fakeClock{.carrier = MID_FRACTION_CARRIER_HZ};
    const double stepHz{fractionUnitHz(fakeClock)};
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, tone);

    for (float& sample: samples) {
        pllStepFeedback.apply(std::span<float>{&sample, 1});
    }

    EXPECT_NEAR(meanDeliveredDeviation(fakeClock, samples),
                static_cast<double>(tone),
                stepHz / static_cast<double>(TONE_SAMPLES));
}

/**
 * @brief Idle samples keep the unmodulated carrier and the engine is never asked for less than it.
 *
 * The carrier sits 20 Hz above an integer step of the multiplier (fraction 0, 0.78 of a unit used
 * up), so a tone can leave a remainder of up to -20 Hz behind; 7, 8 and 9 samples of a 1500 Hz
 * tone end on different remainders. The zero samples that follow each tone must all be delivered
 * on the fraction of the unmodulated carrier and none may be requested below 0 Hz: the fraction
 * one unit lower belongs to the integer step below, 27 MHz away.
 */
TEST(PllStepFeedbackTest, KeepsIdleSamplesOnTheUnmodulatedCarrier) {
    constexpr double carrierAboveStep{20.0};
    constexpr float tone{1'500.0F};
    constexpr float idle{0.0F};
    constexpr std::size_t idleSamples{50};
    constexpr std::array<std::size_t, 3> toneRuns{7, 8, 9};
    FakeClock fakeClock{.carrier = INTEGER_STEP_CARRIER_HZ + carrierAboveStep};
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ};
    std::vector<float> deviations;
    for (const std::size_t toneRun: toneRuns) {
        deviations.insert(deviations.end(), toneRun, tone);
        deviations.insert(deviations.end(), idleSamples, idle);
    }
    std::vector<float> requests{deviations};

    pllStepFeedback.apply(requests);

    for (std::size_t i{0}; i < requests.size(); ++i) {
        EXPECT_GE(requests[i], 0.0F) << "sample " << i;
        if (deviations[i] == idle) {
            EXPECT_EQ(fakeClock.GetMasterFrac(requests[i]), fakeClock.GetMasterFrac(0.0)) << "sample " << i;
        }
    }
}

namespace {
    struct CorrectedClockToneTestCase {
        std::string_view name;
        double clockCorrectionPpm{};
        float tone{};
    };

    /**
     * @brief Render a CorrectedClockToneTestCase as its name, clock correction and tone for gtest listings and
     *        failure messages.
     */
    void PrintTo(const CorrectedClockToneTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {clockCorrectionPpm=" << testCase.clockCorrectionPpm << ", tone=" << testCase.tone
            << "}";
    }

    /**
     * @brief A 600 kHz tone to either side of the carrier, on a clock corrected by 199 ppm either way.
     */
    std::vector<CorrectedClockToneTestCase> makeCorrectedClockToneTestCases() {
        return {
            CorrectedClockToneTestCase{.name               = "ToneAboveTheCarrierOfAFastCrystal",
                                       .clockCorrectionPpm = CLOCK_CORRECTION_PPM,
                                       .tone               = WIDE_DEVIATION_HZ},
            CorrectedClockToneTestCase{.name               = "ToneBelowTheCarrierOfAFastCrystal",
                                       .clockCorrectionPpm = CLOCK_CORRECTION_PPM,
                                       .tone               = -WIDE_DEVIATION_HZ},
            CorrectedClockToneTestCase{.name               = "ToneAboveTheCarrierOfASlowCrystal",
                                       .clockCorrectionPpm = -CLOCK_CORRECTION_PPM,
                                       .tone               = WIDE_DEVIATION_HZ},
            CorrectedClockToneTestCase{.name               = "ToneBelowTheCarrierOfASlowCrystal",
                                       .clockCorrectionPpm = -CLOCK_CORRECTION_PPM,
                                       .tone               = -WIDE_DEVIATION_HZ},
        };
    }
}  // namespace

class PllStepFeedbackCorrectedClockToneTest : public ::testing::TestWithParam<CorrectedClockToneTestCase> {};

/**
 * @brief A tone is delivered exactly on average on a corrected clock as well.
 *
 * A unit of the fraction of the corrected clock is 0.0199 % off the nominal step: a feedback that counted in
 * nominal steps would deliver the 600 kHz tone 119 Hz, 4.6 steps, off. The mean of 480 samples is within 0.054 Hz
 * of the tone, and every request within one step of it.
 */
TEST_P(PllStepFeedbackCorrectedClockToneTest, DeliversTheToneOnAverage) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.carrier = MID_FRACTION_CARRIER_HZ, .clockCorrectionPpm = testCase.clockCorrectionPpm};
    const double stepHz{fractionUnitHz(fakeClock)};
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, WIDE_DEVIATION_HZ, -WIDE_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, testCase.tone);

    pllStepFeedback.apply(samples);

    EXPECT_NEAR(meanDeliveredDeviation(fakeClock, samples),
                static_cast<double>(testCase.tone),
                stepHz / static_cast<double>(TONE_SAMPLES));
    for (const float sample: samples) {
        EXPECT_LT(std::abs(static_cast<double>(sample) - static_cast<double>(testCase.tone)), stepHz);
    }
}

INSTANTIATE_TEST_SUITE_P(CorrectionsAndSides, PllStepFeedbackCorrectedClockToneTest,
                         ::testing::ValuesIn(makeCorrectedClockToneTestCases()),
                         [](const ::testing::TestParamInfo<CorrectedClockToneTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct CorrectedClockStepTestCase {
        std::string_view name;
        double direction{};  ///< 1 for an integer step above the deviations, -1 for one below them.
    };

    /**
     * @brief Render a CorrectedClockStepTestCase as its name and the side of the integer step for gtest listings
     *        and failure messages.
     */
    void PrintTo(const CorrectedClockStepTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {direction=" << testCase.direction << "}";
    }

    /**
     * @brief An integer step three steps beyond deviations of -600 kHz to 600 kHz on a corrected clock, on
     *        either side: behind the two steps the constructor keeps clear.
     */
    std::vector<CorrectedClockStepTestCase> makeCorrectedClockStepTestCases() {
        return {
            CorrectedClockStepTestCase{.name = "StepAboveBehindTheReserve", .direction = 1.0},
            CorrectedClockStepTestCase{.name = "StepBelowBehindTheReserve", .direction = -1.0},
        };
    }
}  // namespace

class PllStepFeedbackCorrectedClockStepTest : public ::testing::TestWithParam<CorrectedClockStepTestCase> {};

/**
 * @brief The reserve of a corrected clock is the two steps of an uncorrected one, whatever the deviation.
 *
 * A reserve that also held the correction of the deviation, 119 Hz for 600 kHz, would refuse the carrier.
 * The deviation nearest to the integer step is delivered within one step of it on every sample; a request behind
 * the step would come out 27 MHz away.
 */
TEST_P(PllStepFeedbackCorrectedClockStepTest, AcceptsAnIntegerStepBehindTheReserve) {
    constexpr double stepsBeyondDeviation{3.0};
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.clockCorrectionPpm = CLOCK_CORRECTION_PPM};
    const double stepHz{fractionUnitHz(fakeClock)};
    const double integerStep{INTEGER_STEP_CARRIER_HZ * (1.0 - (CLOCK_CORRECTION_PPM * 1e-6))};
    const float nearestDeviation{static_cast<float>(testCase.direction) * WIDE_DEVIATION_HZ};
    const double stepDistance{static_cast<double>(WIDE_DEVIATION_HZ) + (stepsBeyondDeviation * stepHz)};
    fakeClock.carrier = integerStep - (testCase.direction * stepDistance);
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, WIDE_DEVIATION_HZ, -WIDE_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, nearestDeviation);

    pllStepFeedback.apply(samples);

    for (const float sample: samples) {
        EXPECT_LT(std::abs(deliveredDeviation(fakeClock, sample) - static_cast<double>(nearestDeviation)), stepHz);
    }
}

INSTANTIATE_TEST_SUITE_P(Sides, PllStepFeedbackCorrectedClockStepTest,
                         ::testing::ValuesIn(makeCorrectedClockStepTestCases()),
                         [](const ::testing::TestParamInfo<CorrectedClockStepTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A deviation as wide as the distance between two integer steps is refused at any carrier.
 *
 * A request 27 MHz above the carrier has the fraction of the carrier again, one integer step higher.
 */
TEST(PllStepFeedbackTest, RefusesADeviationAsWideAsTheIntegerSteps) {
    constexpr float stepDistance{27'000'000.0F};
    FakeClock fakeClock{.carrier = MID_FRACTION_CARRIER_HZ};

    EXPECT_THROW((rpitx::clock::PllStepFeedback<FakeClock>{fakeClock, stepDistance}), std::runtime_error);
}

namespace {
    struct IntegerStepTestCase {
        std::string_view name;
        double stepAboveCarrier{};  ///< Distance from the carrier up to the next integer step, in Hz.
        bool expectedAccepted{};
    };

    /**
     * @brief Render an IntegerStepTestCase as its name, the distance to the integer step and the expected
     *        outcome for gtest listings and failure messages.
     */
    void PrintTo(const IntegerStepTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {stepAboveCarrier=" << testCase.stepAboveCarrier
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Carriers at different distances below an integer step of the multiplier. The feedback
     *        requests up to one step above the highest deviation and keeps a second step in reserve,
     *        so the carrier is refused while the integer step lies within 2300 Hz + 51.5 Hz above it;
     *        a carrier on the integer step itself has the whole range above it free.
     */
    std::vector<IntegerStepTestCase> makeIntegerStepTestCases() {
        return {
            IntegerStepTestCase{
                .name = "StepInsideTheDeviations", .stepAboveCarrier = 1'000.0, .expectedAccepted = false},
            IntegerStepTestCase{
                .name = "StepRightAboveTheCarrier", .stepAboveCarrier = 10.0, .expectedAccepted = false},
            IntegerStepTestCase{.name = "StepInsideTheReserve", .stepAboveCarrier = 2'340.0, .expectedAccepted = false},
            IntegerStepTestCase{.name = "StepBehindTheReserve", .stepAboveCarrier = 2'360.0, .expectedAccepted = true},
            IntegerStepTestCase{.name = "CarrierOnTheStep", .stepAboveCarrier = 0.0, .expectedAccepted = true},
        };
    }
}  // namespace

class PllStepFeedbackIntegerStepTest : public ::testing::TestWithParam<IntegerStepTestCase> {};

/**
 * @brief A carrier is refused exactly when a request could cross an integer step of the multiplier.
 *
 * The engine rewrites only the fraction, so a request behind the integer step would move the
 * carrier by a whole step (27 MHz with this clock). The diagnostic names the deviation and the
 * reason. An accepted carrier delivers the highest deviation - the one that comes closest to the
 * step - within one step of it on every sample.
 */
TEST_P(PllStepFeedbackIntegerStepTest, RefusesACarrierWhoseDeviationsCrossTheStep) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.carrier = INTEGER_STEP_CARRIER_HZ - testCase.stepAboveCarrier};

    if (testCase.expectedAccepted == false) {
        try {
            rpitx::clock::PllStepFeedback<FakeClock>{fakeClock, MAX_DEVIATION_HZ};
            FAIL() << "the carrier was accepted";
        } catch (const std::runtime_error& error) {
            EXPECT_NE(std::string{error.what()}.find(
                          "a frequency deviation of up to 2300 Hz crosses an integer step of the PLL multiplier"),
                      std::string::npos)
                << error.what();
        }
        return;
    }

    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, MAX_DEVIATION_HZ);
    pllStepFeedback.apply(samples);
    for (const float sample: samples) {
        EXPECT_LT(std::abs(deliveredDeviation(fakeClock, sample) - static_cast<double>(MAX_DEVIATION_HZ)),
                  fractionUnitHz(fakeClock));
    }
}

INSTANTIATE_TEST_SUITE_P(CarrierDistances, PllStepFeedbackIntegerStepTest,
                         ::testing::ValuesIn(makeIntegerStepTestCases()),
                         [](const ::testing::TestParamInfo<IntegerStepTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A constant tone below the carrier is delivered exactly on average.
 *
 * With a lowest deviation of -2300 Hz the feedback follows a -1200 Hz tone as it follows one above the
 * carrier: the mean of 480 samples is within 0.054 Hz of the tone and no sample is a step or more away.
 * A feedback without a lowest deviation would request 0 Hz for every sample.
 */
TEST(PllStepFeedbackTest, DeliversADeviationBelowTheCarrierOnAverage) {
    constexpr float tone{-1'200.0F};
    FakeClock fakeClock{.carrier = MID_FRACTION_CARRIER_HZ};
    const double stepHz{fractionUnitHz(fakeClock)};
    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ, -MAX_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, tone);

    pllStepFeedback.apply(samples);

    EXPECT_NEAR(meanDeliveredDeviation(fakeClock, samples),
                static_cast<double>(tone),
                stepHz / static_cast<double>(TONE_SAMPLES));
    for (const float sample: samples) {
        EXPECT_LT(std::abs(deliveredDeviation(fakeClock, sample) - static_cast<double>(tone)), stepHz);
    }
}

namespace {
    struct LowerIntegerStepTestCase {
        std::string_view name;
        double stepBelowCarrier{};  ///< Distance from the carrier down to the next integer step, in Hz.
        bool expectedAccepted{};
    };

    /**
     * @brief Render a LowerIntegerStepTestCase as its name, the distance to the integer step and the expected
     *        outcome for gtest listings and failure messages.
     */
    void PrintTo(const LowerIntegerStepTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {stepBelowCarrier=" << testCase.stepBelowCarrier
            << ", expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief Carriers at different distances above an integer step of the multiplier, for deviations of
     *        -2300 Hz to 2300 Hz: the reserve below the lowest deviation is that above the highest one,
     *        2300 Hz + 51.5 Hz.
     */
    std::vector<LowerIntegerStepTestCase> makeLowerIntegerStepTestCases() {
        return {
            LowerIntegerStepTestCase{
                .name = "StepInsideTheDeviations", .stepBelowCarrier = 1'000.0, .expectedAccepted = false},
            LowerIntegerStepTestCase{
                .name = "StepInsideTheReserve", .stepBelowCarrier = 2'340.0, .expectedAccepted = false},
            LowerIntegerStepTestCase{
                .name = "StepBehindTheReserve", .stepBelowCarrier = 2'360.0, .expectedAccepted = true},
        };
    }
}  // namespace

class PllStepFeedbackLowerIntegerStepTest : public ::testing::TestWithParam<LowerIntegerStepTestCase> {};

/**
 * @brief Deviations below the carrier are refused exactly when a request could cross the integer step below it.
 *
 * The diagnostic names both ends of the range. An accepted carrier delivers the lowest deviation - the
 * one that comes closest to the step - within one step of it on every sample.
 */
TEST_P(PllStepFeedbackLowerIntegerStepTest, RefusesACarrierWhoseDeviationsCrossTheStepBelowIt) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock{.carrier = INTEGER_STEP_CARRIER_HZ + testCase.stepBelowCarrier};

    if (testCase.expectedAccepted == false) {
        try {
            rpitx::clock::PllStepFeedback<FakeClock>{fakeClock, MAX_DEVIATION_HZ, -MAX_DEVIATION_HZ};
            FAIL() << "the carrier was accepted";
        } catch (const std::runtime_error& error) {
            EXPECT_NE(std::string{error.what()}.find("a frequency deviation of -2300 to 2300 Hz crosses an integer "
                                                     "step of the PLL multiplier"),
                      std::string::npos)
                << error.what();
        }
        return;
    }

    rpitx::clock::PllStepFeedback<FakeClock> pllStepFeedback{fakeClock, MAX_DEVIATION_HZ, -MAX_DEVIATION_HZ};
    std::vector<float> samples(TONE_SAMPLES, -MAX_DEVIATION_HZ);
    pllStepFeedback.apply(samples);
    for (const float sample: samples) {
        EXPECT_LT(std::abs(deliveredDeviation(fakeClock, sample) + static_cast<double>(MAX_DEVIATION_HZ)),
                  fractionUnitHz(fakeClock));
    }
}

INSTANTIATE_TEST_SUITE_P(CarrierDistances, PllStepFeedbackLowerIntegerStepTest,
                         ::testing::ValuesIn(makeLowerIntegerStepTestCases()),
                         [](const ::testing::TestParamInfo<LowerIntegerStepTestCase>& info) {
                             return std::string{info.param.name};
                         });
