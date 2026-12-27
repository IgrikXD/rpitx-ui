/**
 * @file test_rfgen_processor.cpp
 * @brief Unit tests for the frequency-offset generators of the RF generator modes.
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
#include <array>
#include <cstddef>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "rfgen_processor.h"

namespace {
    /**
     * @brief The next count frequency offsets of rfGenProcessor.
     */
    std::vector<float> samplesOf(RfGenProcessor& rfGenProcessor, std::size_t count) {
        std::vector<float> samples(count);
        std::ranges::generate(samples, [&rfGenProcessor] { return rfGenProcessor.nextSample(); });
        return samples;
    }

    /**
     * @brief Every holdSamples-th offset of samples, each repeated holdSamples times: samples themselves when
     *        every offset is held for holdSamples samples.
     */
    std::vector<float> heldSamplesOf(const std::vector<float>& samples, std::size_t holdSamples) {
        std::vector<float> heldSamples;
        heldSamples.reserve(samples.size());
        for (std::size_t first{0}; first < samples.size(); first += holdSamples) {
            heldSamples.insert(heldSamples.end(), holdSamples, samples[first]);
        }
        return heldSamples;
    }
}  // namespace

/**
 * @brief A sweep ramps from the lower edge of the band towards its upper edge once a millisecond and starts
 *        again.
 *
 * At 8000 samples a second a sweep is 8 samples, which step through a band of 4 kHz by 500 Hz.
 */
TEST(RfGenProcessorSweepTest, RampsAcrossTheBandOnceAMillisecond) {
    RfGenProcessor rfGenProcessor{
        {.mode = RfGenMode::Sweep, .bandwidth = 4'000.0F, .sampleRate = 8'000, .toneCount = 0}};
    const std::vector<float> expectedSamples{-2'000.0F,
                                             -1'500.0F,
                                             -1'000.0F,
                                             -500.0F,
                                             0.0F,
                                             500.0F,
                                             1'000.0F,
                                             1'500.0F,
                                             -2'000.0F,
                                             -1'500.0F,
                                             -1'000.0F,
                                             -500.0F,
                                             0.0F,
                                             500.0F,
                                             1'000.0F,
                                             1'500.0F};

    const std::vector<float> samples{samplesOf(rfGenProcessor, expectedSamples.size())};

    EXPECT_EQ(samples, expectedSamples);
}

namespace {
    /**
     * @brief Noise over a band of 100 kHz at 500000 samples a second.
     */
    constexpr RfGenConfig NOISE_CONFIG{
        .mode = RfGenMode::Noise, .bandwidth = 100'000.0F, .sampleRate = 500'000, .toneCount = 0};

    /**
     * @brief Samples a noise offset of NOISE_CONFIG is held for.
     */
    constexpr std::size_t HOLD_SAMPLES{40};
}  // namespace

/**
 * @brief A noise offset is held for the samples of 8 periods of the bandwidth, which keeps the spectrum of the
 *        noise near the band.
 *
 * A band of 100 kHz at 500000 samples a second: 500000 / (100000 / 8) = 40 samples.
 */
TEST(RfGenProcessorNoiseTest, HoldsEveryOffsetForEightPeriodsOfTheBandwidth) {
    RfGenProcessor rfGenProcessor{NOISE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 100 * HOLD_SAMPLES)};

    EXPECT_EQ(samples, heldSamplesOf(samples, HOLD_SAMPLES));
}

/**
 * @brief A new noise offset is drawn after every hold: 100 holds do not repeat a handful of offsets.
 *
 * A draw has 2^24 values, so two draws give the same offset once in 17 million pairs, and 90 different
 * offsets out of 100 are certain for a generator that draws every time.
 */
TEST(RfGenProcessorNoiseTest, DrawsANewOffsetAfterEveryHold) {
    RfGenProcessor rfGenProcessor{NOISE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 100 * HOLD_SAMPLES)};

    const std::set<float> offsets{samples.begin(), samples.end()};
    EXPECT_GE(offsets.size(), 90U);
}

/**
 * @brief The noise offsets stay within the band: half the bandwidth to either side of the carrier.
 */
TEST(RfGenProcessorNoiseTest, KeepsTheOffsetsWithinTheBand) {
    RfGenProcessor rfGenProcessor{NOISE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 1'000 * HOLD_SAMPLES)};

    const auto [minimum, maximum]{std::ranges::minmax(samples)};
    EXPECT_GE(minimum, -50'000.0F);
    EXPECT_LE(maximum, 50'000.0F);
}

namespace {
    /**
     * @brief Numbers of the offsets, one of every holdSamples samples, in the four quarters of a band of 100 kHz,
     *        from the lowest quarter to the highest.
     */
    std::array<int, 4> quarterCountsOf(const std::vector<float>& samples, std::size_t holdSamples) {
        std::array<int, 4> counts{};
        for (std::size_t first{0}; first < samples.size(); first += holdSamples) {
            const float offset{samples[first]};
            const std::size_t quarter{(offset >= -25'000.0F ? 1U : 0U) + (offset >= 0.0F ? 1U : 0U) +
                                      (offset >= 25'000.0F ? 1U : 0U)};
            ++counts[quarter];
        }
        return counts;
    }
}  // namespace

/**
 * @brief The noise offsets are spread evenly over the band: every quarter of it gets its share of them.
 *
 * A quarter of the band gets 250 of 1000 evenly spread offsets with a standard deviation of 14. The 80 allowed
 * are 5.8 of them, which an even spread exceeds once in tens of millions of runs; a spread that thins out
 * towards the edges of the band as a triangle leaves 125 in an outer quarter.
 */
TEST(RfGenProcessorNoiseTest, SpreadsTheOffsetsEvenlyOverTheBand) {
    RfGenProcessor rfGenProcessor{NOISE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 1'000 * HOLD_SAMPLES)};

    for (const int count: quarterCountsOf(samples, HOLD_SAMPLES)) {
        EXPECT_NEAR(count, 250, 80);
    }
}

namespace {
    /**
     * @brief Samples of a hop of a ten-thousandth of a second at 500000 samples a second.
     */
    constexpr std::size_t HOP_SAMPLES{50};

    /**
     * @brief Comb of eight tones over 80 kHz at 500000 samples a second.
     */
    constexpr RfGenConfig MULTITONE_CONFIG{
        .mode = RfGenMode::Multitone, .bandwidth = 80'000.0F, .sampleRate = 500'000, .toneCount = 8};

    struct ToneCombTestCase {
        std::string_view name;
        float bandwidth{};
        int toneCount{};
        std::set<float> expectedTones;
    };

    /**
     * @brief Render a ToneCombTestCase as its name, the bandwidth and the number of tones for gtest listings and
     *        failure messages.
     */
    void PrintTo(const ToneCombTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {bandwidth=" << testCase.bandwidth << ", toneCount=" << testCase.toneCount << "}";
    }

    /**
     * @brief Tone combs: the band is divided into as many equal parts as there are tones, with a tone in the
     *        middle of each. Two tones over 10 kHz are 5 kHz apart, five over 100 kHz 20 kHz and eight over
     *        80 kHz 10 kHz.
     */
    std::vector<ToneCombTestCase> makeToneCombTestCases() {
        return {
            ToneCombTestCase{
                .name = "TwoTones", .bandwidth = 10'000.0F, .toneCount = 2, .expectedTones = {-2'500.0F, 2'500.0F}},
            ToneCombTestCase{.name          = "FiveTones",
                             .bandwidth     = 100'000.0F,
                             .toneCount     = 5,
                             .expectedTones = {-40'000.0F, -20'000.0F, 0.0F, 20'000.0F, 40'000.0F}},
            ToneCombTestCase{
                .name      = "EightTones",
                .bandwidth = 80'000.0F,
                .toneCount = 8,
                .expectedTones =
                    {-35'000.0F, -25'000.0F, -15'000.0F, -5'000.0F, 5'000.0F, 15'000.0F, 25'000.0F, 35'000.0F}},
        };
    }
}  // namespace

class RfGenProcessorMultitoneTest : public ::testing::TestWithParam<ToneCombTestCase> {};

/**
 * @brief The multitone offsets are the tones of the comb, and every tone of it is used.
 *
 * In 200 hops a tone of eight stays unused with a probability of 0.875^200, three in a million millions.
 */
TEST_P(RfGenProcessorMultitoneTest, HopsOverEveryToneOfTheComb) {
    const auto& testCase{GetParam()};
    RfGenProcessor rfGenProcessor{{.mode       = RfGenMode::Multitone,
                                   .bandwidth  = testCase.bandwidth,
                                   .sampleRate = 500'000,
                                   .toneCount  = testCase.toneCount}};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 200 * HOP_SAMPLES)};

    const std::set<float> tones{samples.begin(), samples.end()};
    EXPECT_EQ(tones, testCase.expectedTones);
}

INSTANTIATE_TEST_SUITE_P(ToneCombs, RfGenProcessorMultitoneTest, ::testing::ValuesIn(makeToneCombTestCases()),
                         [](const ::testing::TestParamInfo<ToneCombTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A tone is held for a hop of a ten-thousandth of a second: 50 samples at 500000 samples a second.
 */
TEST(RfGenProcessorMultitoneHopTest, HoldsEveryToneForAHop) {
    RfGenProcessor rfGenProcessor{MULTITONE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 100 * HOP_SAMPLES)};

    EXPECT_EQ(samples, heldSamplesOf(samples, HOP_SAMPLES));
}

namespace {
    /**
     * @brief Number of the holds of holdSamples samples that start with another offset than the hold before
     *        them.
     */
    std::size_t changesOf(const std::vector<float>& samples, std::size_t holdSamples) {
        std::size_t changes{0};
        for (std::size_t first{holdSamples}; first < samples.size(); first += holdSamples) {
            changes += samples[first] != samples[first - holdSamples] ? 1U : 0U;
        }
        return changes;
    }
}  // namespace

/**
 * @brief A tone is drawn at every hop: most of 99 hops change the tone.
 *
 * A hop draws one of the eight tones, so it changes the tone seven times out of eight: 87 times in 99 hops with
 * a standard deviation of 3.3. A generator that held a tone for two hops or more would change it 49 times at
 * most.
 */
TEST(RfGenProcessorMultitoneHopTest, DrawsAToneAtEveryHop) {
    RfGenProcessor rfGenProcessor{MULTITONE_CONFIG};

    const std::vector<float> samples{samplesOf(rfGenProcessor, 100 * HOP_SAMPLES)};

    EXPECT_GT(changesOf(samples, HOP_SAMPLES), 49U);
}

namespace {
    struct RefusedToneCountTestCase {
        std::string_view name;
        int toneCount{};
    };

    /**
     * @brief Render a RefusedToneCountTestCase as its name and the number of tones for gtest listings and
     *        failure messages.
     */
    void PrintTo(const RefusedToneCountTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {toneCount=" << testCase.toneCount << "}";
    }

    /**
     * @brief Numbers of tones that make no comb: a single tone is the plain carrier.
     */
    std::vector<RefusedToneCountTestCase> makeRefusedToneCountTestCases() {
        return {
            RefusedToneCountTestCase{.name = "OneTone", .toneCount = 1},
            RefusedToneCountTestCase{.name = "NoTone", .toneCount = 0},
            RefusedToneCountTestCase{.name = "NegativeCount", .toneCount = -1},
        };
    }
}  // namespace

class RfGenProcessorRefusedToneCountTest : public ::testing::TestWithParam<RefusedToneCountTestCase> {};

/**
 * @brief A comb of fewer than two tones is refused when the processor is built.
 */
TEST_P(RfGenProcessorRefusedToneCountTest, ThrowsOnFewerThanTwoTones) {
    const auto& testCase{GetParam()};
    const RfGenConfig config{
        .mode = RfGenMode::Multitone, .bandwidth = 80'000.0F, .sampleRate = 500'000, .toneCount = testCase.toneCount};

    EXPECT_THROW({ [[maybe_unused]] const RfGenProcessor rfGenProcessor{config}; }, std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(TooFew, RfGenProcessorRefusedToneCountTest,
                         ::testing::ValuesIn(makeRefusedToneCountTestCases()),
                         [](const ::testing::TestParamInfo<RefusedToneCountTestCase>& info) {
                             return std::string{info.param.name};
                         });
