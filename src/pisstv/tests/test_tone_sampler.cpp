/**
 * @file test_tone_sampler.cpp
 * @brief Unit tests for the conversion of tones into frequency samples.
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
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "sstv_mode.h"
#include "tone_sampler.h"

namespace {
    struct SampleRateTestCase {
        std::string_view name;
        uint32_t sampleRate{};
        std::size_t expectedFirstToneSamples{};
        std::size_t expectedSecondToneSamples{};
    };

    /**
     * @brief Render a SampleRateTestCase as its name and the expected numbers of samples for gtest listings and
     *        failure messages.
     */
    void PrintTo(const SampleRateTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sampleRate=" << testCase.sampleRate
            << ", firstToneSamples=" << testCase.expectedFirstToneSamples
            << ", secondToneSamples=" << testCase.expectedSecondToneSamples << "}";
    }

    /**
     * @brief Sample rates at which a tone of 10 ms and one of 30 ms last a whole number of samples: a hundredth
     *        and three hundredths of the samples of a second. At the first rate a millisecond is 44.1 samples, no
     *        whole number.
     */
    std::vector<SampleRateTestCase> makeSampleRateTestCases() {
        return {
            SampleRateTestCase{.name                      = "Rate44100",
                               .sampleRate                = 44'100,
                               .expectedFirstToneSamples  = 441,
                               .expectedSecondToneSamples = 1'323},
            SampleRateTestCase{.name                      = "Rate48000",
                               .sampleRate                = 48'000,
                               .expectedFirstToneSamples  = 480,
                               .expectedSecondToneSamples = 1'440},
        };
    }
}  // namespace

class ToneSamplerToneLengthTest : public ::testing::TestWithParam<SampleRateTestCase> {};

/**
 * @brief A tone becomes its frequency repeated for its duration at the sample rate of the sampler, one tone
 *        after another.
 */
TEST_P(ToneSamplerToneLengthTest, HoldsTheFrequencyOfEveryToneForItsDuration) {
    const auto& testCase{GetParam()};
    constexpr std::array<pisstv::Tone, 2> tones{
        {{.frequency = 1200.0F, .durationMs = 10.0}, {.frequency = 1900.0F, .durationMs = 30.0}}};
    std::vector<float> expectedSamples(testCase.expectedFirstToneSamples, 1200.0F);
    expectedSamples.insert(expectedSamples.end(), testCase.expectedSecondToneSamples, 1900.0F);
    pisstv::ToneSampler toneSampler{testCase.sampleRate};
    std::vector<float> samples;

    toneSampler.append(tones, samples);

    EXPECT_EQ(samples, expectedSamples);
}

INSTANTIATE_TEST_SUITE_P(SampleRates, ToneSamplerToneLengthTest, ::testing::ValuesIn(makeSampleRateTestCases()),
                         [](const ::testing::TestParamInfo<SampleRateTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Every tone of a list ends within half a sample of its position, however many tones precede it.
 *
 * A pixel of a Martin M1 scan lasts 0.4576 ms, 21.9648 samples at 48 kHz, so pixel n of a scan ends
 * 21.9648 * n samples into it; no pixel ends on half a sample, the nearest one is 0.0008 of a sample off. The
 * frequency of every tone is the number of its pixel, so the samples up to the last one of a pixel are the ones
 * whose value does not exceed that number. Tones cut down or rounded to whole samples one by one would end the
 * scan 309 samples early or 11 samples late.
 */
TEST(ToneSamplerTest, EndsEveryToneWithinHalfASampleOfItsPosition) {
    constexpr int pixels{320};
    constexpr double pixelSamples{21.9648};
    std::vector<pisstv::Tone> tones;
    for (int pixel{0}; pixel < pixels; ++pixel) {
        tones.push_back({.frequency = static_cast<float>(pixel), .durationMs = 0.4576});
    }
    pisstv::ToneSampler toneSampler{48'000};
    std::vector<float> samples;

    toneSampler.append(tones, samples);

    for (int pixel{0}; pixel < pixels; ++pixel) {
        SCOPED_TRACE("pixel " + std::to_string(pixel));
        const auto pixelEnd{std::ranges::upper_bound(samples, static_cast<float>(pixel)) - samples.begin()};
        EXPECT_NEAR(static_cast<double>(pixelEnd), pixelSamples * (pixel + 1), 0.5);
    }
}

/**
 * @brief The fraction of a sample a tone leaves over is carried into the tone of the next call.
 *
 * A tone of 0.14 ms is 1.4 samples at 10 kHz. Four of them, appended one call at a time, end 1.4, 2.8, 4.2 and
 * 5.6 samples into the stream: at samples 1, 3, 4 and 6, the nearest whole ones.
 */
TEST(ToneSamplerTest, CarriesTheFractionOfASampleIntoTheNextCall) {
    constexpr std::array<pisstv::Tone, 1> tone{{{.frequency = 1500.0F, .durationMs = 0.14}}};
    const std::vector<std::size_t> expectedSizes{1, 3, 4, 6};
    pisstv::ToneSampler toneSampler{10'000};
    std::vector<float> samples;
    std::vector<std::size_t> sizes;

    for (std::size_t call{0}; call < expectedSizes.size(); ++call) {
        toneSampler.append(tone, samples);
        sizes.push_back(samples.size());
    }

    EXPECT_EQ(sizes, expectedSizes);
}
