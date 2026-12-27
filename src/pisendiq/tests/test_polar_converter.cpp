/**
 * @file test_polar_converter.cpp
 * @brief Unit tests for the conversion of IQ samples into frequency / amplitude samples.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <complex>
#include <limits>
#include <numbers>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "polar_converter.h"

namespace {
    /**
     * @brief Largest distance of a frequency deviation from its expected value in Hz, at up to 48 kHz.
     *
     * A radian a sample is 7639 Hz at 48 kHz, so 0.01 Hz is a phase step off by 1.3e-6 of a radian: three times
     * what the rounding of the phase, of the conversion to Hz and of their product can add up to in single
     * precision at the largest deviation tested, 18 kHz.
     */
    constexpr float DEVIATION_TOLERANCE_HZ{0.01F};

    /**
     * @brief I and Q of a sample of full scale an eighth of a turn off an axis: the square root of a half.
     */
    constexpr float DIAGONAL{std::numbers::sqrt2_v<float> / 2.0F};

    struct PhaseStepTestCase {
        std::string_view name;
        int sampleRate{};
        std::complex<float> sample;
        float expectedDeviation{};
    };

    /**
     * @brief Render a PhaseStepTestCase as its name, the sample rate, the sample and the expected deviation for
     *        gtest listings and failure messages.
     */
    void PrintTo(const PhaseStepTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sampleRate=" << testCase.sampleRate << ", sample=" << testCase.sample
            << ", expectedDeviation=" << testCase.expectedDeviation << "}";
    }

    /**
     * @brief First samples of a transmission, a part of a turn away from the phase 0 the carrier starts with.
     *
     * A whole turn in one sample period is the sample rate, so at 48 kHz an eighth of a turn is 6 kHz, a quarter
     * 12 kHz and three eighths 18 kHz, above the carrier for a turn ahead and below it for a turn back. At 8 kHz
     * a quarter of a turn is 2 kHz.
     */
    std::vector<PhaseStepTestCase> makePhaseStepTestCases() {
        return {
            PhaseStepTestCase{
                .name = "NoTurn", .sampleRate = 48'000, .sample = {1.0F, 0.0F}, .expectedDeviation = 0.0F},
            PhaseStepTestCase{.name              = "EighthOfATurnAhead",
                              .sampleRate        = 48'000,
                              .sample            = {DIAGONAL, DIAGONAL},
                              .expectedDeviation = 6'000.0F},
            PhaseStepTestCase{.name              = "QuarterOfATurnAhead",
                              .sampleRate        = 48'000,
                              .sample            = {0.0F, 1.0F},
                              .expectedDeviation = 12'000.0F},
            PhaseStepTestCase{.name              = "ThreeEighthsOfATurnAhead",
                              .sampleRate        = 48'000,
                              .sample            = {-DIAGONAL, DIAGONAL},
                              .expectedDeviation = 18'000.0F},
            PhaseStepTestCase{.name              = "QuarterOfATurnBack",
                              .sampleRate        = 48'000,
                              .sample            = {0.0F, -1.0F},
                              .expectedDeviation = -12'000.0F},
            PhaseStepTestCase{.name              = "ThreeEighthsOfATurnBack",
                              .sampleRate        = 48'000,
                              .sample            = {-DIAGONAL, -DIAGONAL},
                              .expectedDeviation = -18'000.0F},
            PhaseStepTestCase{.name              = "QuarterOfATurnAheadAtAnotherRate",
                              .sampleRate        = 8'000,
                              .sample            = {0.0F, 1.0F},
                              .expectedDeviation = 2'000.0F},
        };
    }
}  // namespace

class PolarConverterPhaseStepTest : public ::testing::TestWithParam<PhaseStepTestCase> {};

/**
 * @brief A sample becomes the frequency deviation that turns the carrier to the phase of the sample within one
 *        sample period.
 */
TEST_P(PolarConverterPhaseStepTest, TurnsTheCarrierToThePhaseOfTheSampleWithinOneSamplePeriod) {
    const auto& testCase{GetParam()};
    pisendiq::PolarConverter polarConverter{testCase.sampleRate, 1.0F};

    const pisendiq::PolarSample polar{polarConverter.convert(testCase.sample)};

    EXPECT_NEAR(polar.deviation, testCase.expectedDeviation, DEVIATION_TOLERANCE_HZ);
}

INSTANTIATE_TEST_SUITE_P(Directions, PolarConverterPhaseStepTest, ::testing::ValuesIn(makePhaseStepTestCases()),
                         [](const ::testing::TestParamInfo<PhaseStepTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The phase step of a sample is measured from the sample before it: the samples of a tone give its
 *        frequency.
 *
 * A tone 1 kHz above the carrier advances by a 48th of a turn per sample at 48 kHz, so every one of its samples
 * is a deviation of 1 kHz, however far the phase has run from the one the carrier started with.
 */
TEST(PolarConverterTest, FollowsTheFrequencyOfATone) {
    constexpr int samplesPerTurn{48};
    constexpr double turn{2.0 * std::numbers::pi};
    pisendiq::PolarConverter polarConverter{48'000, 1.0F};

    for (int n{1}; n <= samplesPerTurn; ++n) {
        SCOPED_TRACE("sample " + std::to_string(n));
        const std::complex<double> sample{std::polar(1.0, turn * n / samplesPerTurn)};
        const pisendiq::PolarSample polar{
            polarConverter.convert({static_cast<float>(sample.real()), static_cast<float>(sample.imag())})};
        EXPECT_NEAR(polar.deviation, 1'000.0F, DEVIATION_TOLERANCE_HZ);
    }
}

/**
 * @brief A sample too weak for the carrier leaves the phase where the last keyed sample put it.
 *
 * The first sample turns the carrier a quarter of a turn ahead. The weak sample points along the phase 0, but
 * the third sample, at half a turn, is still a quarter of a turn from the first one: 12 kHz at 48 kHz, where
 * half a turn from the weak sample would be 24 kHz.
 */
TEST(PolarConverterTest, KeepsThePhaseOverASampleTooWeakForTheCarrier) {
    pisendiq::PolarConverter polarConverter{48'000, 1.0F};
    [[maybe_unused]] const pisendiq::PolarSample keyedSample{polarConverter.convert({0.0F, 1.0F})};
    [[maybe_unused]] const pisendiq::PolarSample weakSample{polarConverter.convert({0.01F, 0.0F})};

    const pisendiq::PolarSample polar{polarConverter.convert({-1.0F, 0.0F})};

    EXPECT_NEAR(polar.deviation, 12'000.0F, DEVIATION_TOLERANCE_HZ);
}

namespace {
    struct LevelTestCase {
        std::string_view name;
        float magnitude{};
        float expectedLevel{};
    };

    /**
     * @brief Render a LevelTestCase as its name, the magnitude and the expected level for gtest listings and
     *        failure messages.
     */
    void PrintTo(const LevelTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {magnitude=" << testCase.magnitude << ", expectedLevel=" << testCase.expectedLevel
            << "}";
    }

    /**
     * @brief Magnitudes around the borders of the eight amplitude levels.
     *
     * Level n stands for a magnitude of n / 8, and a magnitude takes the nearest level: level 1 begins at 1 / 16,
     * level 2 at 3 / 16 and level 8 at 15 / 16. Below 1 / 16 the carrier is off, level 0; full scale and
     * everything above it is level 8.
     */
    std::vector<LevelTestCase> makeLevelTestCases() {
        return {
            LevelTestCase{.name = "BelowTheLowestLevel", .magnitude = 0.0624F, .expectedLevel = 0.0F},
            LevelTestCase{.name = "StartOfTheLowestLevel", .magnitude = 0.0625F, .expectedLevel = 1.0F},
            LevelTestCase{.name = "EndOfTheLowestLevel", .magnitude = 0.1874F, .expectedLevel = 1.0F},
            LevelTestCase{.name = "StartOfTheSecondLevel", .magnitude = 0.1875F, .expectedLevel = 2.0F},
            LevelTestCase{.name = "HalfScale", .magnitude = 0.5F, .expectedLevel = 4.0F},
            LevelTestCase{.name = "EndOfTheSeventhLevel", .magnitude = 0.9374F, .expectedLevel = 7.0F},
            LevelTestCase{.name = "StartOfTheHighestLevel", .magnitude = 0.9375F, .expectedLevel = 8.0F},
            LevelTestCase{.name = "FullScale", .magnitude = 1.0F, .expectedLevel = 8.0F},
            LevelTestCase{.name = "AboveFullScale", .magnitude = 4.0F, .expectedLevel = 8.0F},
        };
    }
}  // namespace

class PolarConverterLevelTest : public ::testing::TestWithParam<LevelTestCase> {};

/**
 * @brief A sample gets the amplitude level nearest to its magnitude: none below the lowest level, the highest
 *        one from full scale on.
 */
TEST_P(PolarConverterLevelTest, GivesASampleTheLevelNearestToItsMagnitude) {
    const auto& testCase{GetParam()};
    pisendiq::PolarConverter polarConverter{48'000, 1.0F};

    const pisendiq::PolarSample polar{polarConverter.convert({testCase.magnitude, 0.0F})};

    EXPECT_FLOAT_EQ(polar.level, testCase.expectedLevel);
}

INSTANTIATE_TEST_SUITE_P(Magnitudes, PolarConverterLevelTest, ::testing::ValuesIn(makeLevelTestCases()),
                         [](const ::testing::TestParamInfo<LevelTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The magnitude of a sample is the length of its vector: I 0.3 and Q 0.4 are a magnitude of 0.5, level 4.
 *
 * The sum of the two parts would be level 6 and the larger part alone level 3.
 */
TEST(PolarConverterTest, TakesTheLengthOfTheVectorForTheMagnitude) {
    pisendiq::PolarConverter polarConverter{48'000, 1.0F};

    const pisendiq::PolarSample polar{polarConverter.convert({0.3F, 0.4F})};

    EXPECT_FLOAT_EQ(polar.level, 4.0F);
}

/**
 * @brief The gain is applied before the level is chosen: a sample of 0.04, too weak for the carrier, is 0.08
 *        with a gain of 2 and gets level 1.
 */
TEST(PolarConverterTest, AppliesTheGainBeforeTheLevelIsChosen) {
    pisendiq::PolarConverter polarConverter{48'000, 2.0F};

    const pisendiq::PolarSample polar{polarConverter.convert({0.04F, 0.0F})};

    EXPECT_FLOAT_EQ(polar.level, 1.0F);
}

/**
 * @brief The peak is the largest magnitude of all samples so far with the gain applied, the ones too weak for
 *        the carrier included.
 *
 * With a gain of 2 the samples of 0.02, 0.75 and 0.5 have the magnitudes 0.04, 1.5 and 1.
 */
TEST(PolarConverterTest, ReportsTheLargestMagnitudeWithTheGainApplied) {
    pisendiq::PolarConverter polarConverter{48'000, 2.0F};
    std::vector<float> peaks;

    for (const float magnitude: {0.02F, 0.75F, 0.5F}) {
        [[maybe_unused]] const pisendiq::PolarSample polar{polarConverter.convert({magnitude, 0.0F})};
        peaks.push_back(polarConverter.peak());
    }

    EXPECT_EQ(peaks, (std::vector<float>{0.04F, 1.5F, 1.5F}));
}

namespace {
    struct NonFiniteSampleTestCase {
        std::string_view name;
        std::complex<float> sample;
    };

    /**
     * @brief Render a NonFiniteSampleTestCase as its name and the sample for gtest listings and failure messages.
     */
    void PrintTo(const NonFiniteSampleTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sample=" << testCase.sample << "}";
    }

    /**
     * @brief Samples without a finite magnitude: an infinite one, one that is not a number, and one whose I and Q
     *        are finite while their magnitude is beyond the range of float.
     */
    std::vector<NonFiniteSampleTestCase> makeNonFiniteSampleTestCases() {
        return {
            NonFiniteSampleTestCase{.name = "Infinite", .sample = {std::numeric_limits<float>::infinity(), 0.0F}},
            NonFiniteSampleTestCase{.name = "NotANumber", .sample = {0.0F, std::numeric_limits<float>::quiet_NaN()}},
            NonFiniteSampleTestCase{.name   = "MagnitudeBeyondFloat",
                                    .sample = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max()}},
        };
    }
}  // namespace

class PolarConverterNonFiniteSampleTest : public ::testing::TestWithParam<NonFiniteSampleTestCase> {};

/**
 * @brief A sample without a finite magnitude keeps the carrier off and leaves the peak as it was.
 */
TEST_P(PolarConverterNonFiniteSampleTest, KeepsTheCarrierOffAndThePeakUnchanged) {
    const auto& testCase{GetParam()};
    pisendiq::PolarConverter polarConverter{48'000, 1.0F};
    [[maybe_unused]] const pisendiq::PolarSample firstSample{polarConverter.convert({0.5F, 0.0F})};

    const pisendiq::PolarSample polar{polarConverter.convert(testCase.sample)};

    EXPECT_FLOAT_EQ(polar.level, 0.0F);
    EXPECT_FLOAT_EQ(polar.deviation, 0.0F);
    EXPECT_FLOAT_EQ(polarConverter.peak(), 0.5F);
}

INSTANTIATE_TEST_SUITE_P(InfinityAndNaN, PolarConverterNonFiniteSampleTest,
                         ::testing::ValuesIn(makeNonFiniteSampleTestCases()),
                         [](const ::testing::TestParamInfo<NonFiniteSampleTestCase>& info) {
                             return std::string{info.param.name};
                         });
