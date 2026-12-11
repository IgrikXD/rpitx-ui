/**
 * @file test_rfgen_processor.cpp
 * @brief Unit tests for the frequency-offset generators of the RF generator modes.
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
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "rfgen_processor.h"

namespace {
    /**
     * @brief The next count frequency offsets of processor.
     */
    std::vector<float> samplesOf(RfGenProcessor& processor, std::size_t count) {
        std::vector<float> samples(count);
        std::ranges::generate(samples, [&processor] { return processor.nextSample(); });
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
 * @brief A sweep ramps from the lower edge of the band up to its upper edge once a millisecond and starts again.
 *
 * At 8000 samples a second a sweep is 8 samples, which step through a band of 8 kHz by 1 kHz.
 */
TEST(RfGenProcessorSweepTest, RampsAcrossTheBandOnceAMillisecond) {
    RfGenProcessor processor{{.mode = RfGenMode::Sweep, .bandwidth = 8'000.0F, .sampleRate = 8'000, .toneCount = 0}};
    const std::vector<float> expectedSamples{-4'000.0F,
                                             -3'000.0F,
                                             -2'000.0F,
                                             -1'000.0F,
                                             0.0F,
                                             1'000.0F,
                                             2'000.0F,
                                             3'000.0F,
                                             -4'000.0F,
                                             -3'000.0F,
                                             -2'000.0F,
                                             -1'000.0F,
                                             0.0F,
                                             1'000.0F,
                                             2'000.0F,
                                             3'000.0F};

    const std::vector<float> samples{samplesOf(processor, expectedSamples.size())};

    EXPECT_EQ(samples, expectedSamples);
}

/**
 * @brief A noise offset is held for the samples of 8 periods of the bandwidth, which keeps the spectrum of the
 *        noise near the band.
 *
 * A band of 100 kHz at 500000 samples a second: 500000 / (100000 / 8) = 40 samples.
 */
TEST(RfGenProcessorNoiseTest, HoldsEveryOffsetForEightPeriodsOfTheBandwidth) {
    constexpr std::size_t holdSamples{40};
    RfGenProcessor processor{
        {.mode = RfGenMode::Noise, .bandwidth = 100'000.0F, .sampleRate = 500'000, .toneCount = 0}};

    const std::vector<float> samples{samplesOf(processor, 100 * holdSamples)};

    EXPECT_EQ(samples, heldSamplesOf(samples, holdSamples));
}

/**
 * @brief A new noise offset is drawn after every hold: 100 holds do not repeat a handful of offsets.
 *
 * Two offsets of a band of 100 kHz coincide once in millions of draws, so 90 different ones out of 100 are
 * certain for a generator that draws every time.
 */
TEST(RfGenProcessorNoiseTest, DrawsANewOffsetAfterEveryHold) {
    constexpr std::size_t holdSamples{40};
    RfGenProcessor processor{
        {.mode = RfGenMode::Noise, .bandwidth = 100'000.0F, .sampleRate = 500'000, .toneCount = 0}};

    const std::vector<float> samples{samplesOf(processor, 100 * holdSamples)};

    const std::set<float> offsets{samples.begin(), samples.end()};
    EXPECT_GE(offsets.size(), 90U);
}

/**
 * @brief The noise offsets stay within the band and reach both of its outer quarters.
 *
 * A thousand offsets spread over the band miss an outer quarter with a probability of 0.75^1000.
 */
TEST(RfGenProcessorNoiseTest, SpreadsTheOffsetsOverTheBand) {
    constexpr std::size_t holdSamples{40};
    RfGenProcessor processor{
        {.mode = RfGenMode::Noise, .bandwidth = 100'000.0F, .sampleRate = 500'000, .toneCount = 0}};

    const std::vector<float> samples{samplesOf(processor, 1'000 * holdSamples)};

    const auto [minimum, maximum]{std::ranges::minmax(samples)};
    EXPECT_GE(minimum, -50'000.0F);
    EXPECT_LT(minimum, -25'000.0F);
    EXPECT_GT(maximum, 25'000.0F);
    EXPECT_LE(maximum, 50'000.0F);
}

namespace {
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
 * In 2000 hops a tone of eight stays unused with a probability of 0.875^2000.
 */
TEST_P(RfGenProcessorMultitoneTest, HopsOverEveryToneOfTheComb) {
    const auto& testCase{GetParam()};
    constexpr std::size_t hopSamples{50};
    RfGenProcessor processor{{.mode       = RfGenMode::Multitone,
                              .bandwidth  = testCase.bandwidth,
                              .sampleRate = 500'000,
                              .toneCount  = testCase.toneCount}};

    const std::vector<float> samples{samplesOf(processor, 2'000 * hopSamples)};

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
    constexpr std::size_t hopSamples{50};
    RfGenProcessor processor{
        {.mode = RfGenMode::Multitone, .bandwidth = 80'000.0F, .sampleRate = 500'000, .toneCount = 8}};

    const std::vector<float> samples{samplesOf(processor, 100 * hopSamples)};

    EXPECT_EQ(samples, heldSamplesOf(samples, hopSamples));
}

namespace {
    struct ToneCountTestCase {
        std::string_view name;
        int toneCount{};
    };

    /**
     * @brief Render a ToneCountTestCase as its name and the number of tones for gtest listings and failure
     *        messages.
     */
    void PrintTo(const ToneCountTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {toneCount=" << testCase.toneCount << "}";
    }

    /**
     * @brief Numbers of tones that make no comb: a single tone is the plain carrier.
     */
    std::vector<ToneCountTestCase> makeToneCountTestCases() {
        return {
            ToneCountTestCase{.name = "OneTone", .toneCount = 1},
            ToneCountTestCase{.name = "NoTone", .toneCount = 0},
            ToneCountTestCase{.name = "NegativeCount", .toneCount = -1},
        };
    }
}  // namespace

class RfGenProcessorToneCountTest : public ::testing::TestWithParam<ToneCountTestCase> {};

/**
 * @brief A comb of fewer than two tones is refused when the processor is built.
 */
TEST_P(RfGenProcessorToneCountTest, ThrowsOnFewerThanTwoTones) {
    const auto& testCase{GetParam()};
    const RfGenConfig config{
        .mode = RfGenMode::Multitone, .bandwidth = 80'000.0F, .sampleRate = 500'000, .toneCount = testCase.toneCount};

    EXPECT_THROW({ [[maybe_unused]] const RfGenProcessor processor{config}; }, std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(ToneCounts, RfGenProcessorToneCountTest, ::testing::ValuesIn(makeToneCountTestCases()),
                         [](const ::testing::TestParamInfo<ToneCountTestCase>& info) {
                             return std::string{info.param.name};
                         });
