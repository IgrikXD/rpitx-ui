/**
 * @file test_am_processor.cpp
 * @brief Unit tests for the AM envelope processor.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <numeric>
#include <span>
#include <vector>

#include "am_processor.h"

namespace {
    /**
     * @brief Sample rate of the audio in Hz.
     */
    constexpr double SAMPLE_RATE{48'000.0};

    /**
     * @brief Samples of a tenth of a second: 100 periods of a 1 kHz tone.
     */
    constexpr std::size_t MEASURED_SAMPLES{4'800};

    /**
     * @brief Samples after which the gain control has settled: two seconds, ten of its release time constants.
     */
    constexpr std::size_t SETTLED_SAMPLES{96'000};

    /**
     * @brief Samples of a tone that starts at phase 0.
     */
    std::vector<float> toneSamples(double amplitude, double frequency, std::size_t count) {
        std::vector<float> samples(count);
        for (std::size_t n{0}; n < count; ++n) {
            samples[n] = static_cast<float>(
                amplitude * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(n) / SAMPLE_RATE));
        }
        return samples;
    }

    /**
     * @brief Envelope of every sample of audio, processed in order.
     */
    std::vector<float> envelopeOf(AmProcessor& processor, const std::vector<float>& audio) {
        std::vector<float> envelope(audio.size());
        std::ranges::transform(
            audio, envelope.begin(), [&processor](float sample) { return processor.process(sample); });
        return envelope;
    }

    /**
     * @brief The last tenth of a second of an envelope.
     */
    std::vector<float> endOf(const std::vector<float>& envelope) {
        const std::span<const float> end{std::span{envelope}.last(MEASURED_SAMPLES)};
        return {end.begin(), end.end()};
    }

    /**
     * @brief Envelope of the last tenth of a second of a tone of two seconds, the gain control settled.
     */
    std::vector<float> settledEnvelopeOf(AmProcessor& processor, double amplitude, double frequency) {
        return endOf(envelopeOf(processor, toneSamples(amplitude, frequency, SETTLED_SAMPLES + MEASURED_SAMPLES)));
    }

    /**
     * @brief Modulation depth of an envelope: (max - min) / (max + min).
     */
    double depthOf(const std::vector<float>& envelope) {
        const auto [minimum, maximum]{std::ranges::minmax(envelope)};
        return (static_cast<double>(maximum) - minimum) / (static_cast<double>(maximum) + minimum);
    }

    /**
     * @brief Amplitude of the component of samples at frequency, which has to fit them in whole periods.
     */
    double componentOf(const std::vector<float>& samples, double frequency) {
        double inPhase{0.0};
        double quadrature{0.0};
        for (std::size_t n{0}; n < samples.size(); ++n) {
            const double phase{2.0 * std::numbers::pi * frequency * static_cast<double>(n) / SAMPLE_RATE};
            inPhase += samples[n] * std::cos(phase);
            quadrature += samples[n] * std::sin(phase);
        }
        return 2.0 * std::hypot(inPhase, quadrature) / static_cast<double>(samples.size());
    }
}  // namespace

/**
 * @brief Silence is sent as the unmodulated carrier: half of the full envelope, exactly.
 */
TEST(AmProcessorTest, SendsTheUnmodulatedCarrierForSilence) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};
    const std::vector<float> silence(MEASURED_SAMPLES, 0.0F);

    const std::vector<float> envelope{envelopeOf(processor, silence)};

    EXPECT_EQ(envelope, std::vector<float>(MEASURED_SAMPLES, 0.5F));
}

/**
 * @brief A constant offset of the audio does not move the carrier: the envelope is back at the carrier level
 *        once the 30 Hz high-pass filter has settled.
 *
 * A second is 190 periods of the 30 Hz cutoff, far more than the filter needs.
 */
TEST(AmProcessorTest, ReturnsToTheCarrierLevelUnderAConstantOffset) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};
    const std::vector<float> offset(48'000, 0.5F);

    const std::vector<float> envelope{envelopeOf(processor, offset)};

    EXPECT_NEAR(envelope.back(), 0.5F, 1e-4F);
}

/**
 * @brief A tone swings the envelope to both sides of the carrier level alike: its mean stays the carrier.
 */
TEST(AmProcessorTest, ModulatesTheEnvelopeAroundTheCarrierLevel) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};

    const std::vector<float> envelope{settledEnvelopeOf(processor, 0.5, 1'000.0)};

    const double mean{std::accumulate(envelope.begin(), envelope.end(), 0.0) / static_cast<double>(envelope.size())};
    EXPECT_NEAR(mean, 0.5, 1e-4);
}

/**
 * @brief A steady tone is sent at least as deep as audio at the target of the gain control and never
 *        overmodulated.
 *
 * The envelope is 0.5 * (1 + 0.9 * a): audio levelled to the target 0.8 gives a depth of 0.9 * 0.8 = 0.72, and
 * the gain control never takes the peak of a tone for more than it is. A depth of 0.9 would be audio at full
 * scale, and the envelope has to stay clear of 0 and 1.
 */
TEST(AmProcessorTest, SendsASteadyToneBetweenTheNominalDepthAndFullScale) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};

    const double depth{depthOf(settledEnvelopeOf(processor, 0.5, 1'000.0))};

    EXPECT_GE(depth, 0.72);
    EXPECT_LT(depth, 0.9);
}

/**
 * @brief Loud and quiet audio is sent with the same depth: the gain control levels it.
 *
 * The tones differ by 12 dB. Below its gate the gain control holds its level instead of releasing it, which
 * happens to the sample next to a zero crossing of the quiet tone only: the depths may differ by 0.01.
 */
TEST(AmProcessorTest, SendsLoudAndQuietAudioWithTheSameDepth) {
    AmProcessor loudProcessor{static_cast<float>(SAMPLE_RATE)};
    AmProcessor quietProcessor{static_cast<float>(SAMPLE_RATE)};

    const double loudDepth{depthOf(settledEnvelopeOf(loudProcessor, 1.0, 1'000.0))};
    const double quietDepth{depthOf(settledEnvelopeOf(quietProcessor, 0.25, 1'000.0))};

    EXPECT_NEAR(quietDepth, loudDepth, 0.01);
}

/**
 * @brief Audio far below the target is raised by 20 dB and no more.
 *
 * A tone of 0.05 would need a gain of 16 for the target of 0.8 and gets the largest gain of 10: an amplitude of
 * 0.5 less the 0.11 % the 4.5 kHz low-pass filter takes off a 1 kHz tone, a depth of 0.9 * 0.5 * 0.9989 = 0.4495.
 */
TEST(AmProcessorTest, RaisesQuietAudioByTwentyDecibelsAtMost) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};

    const double depth{depthOf(settledEnvelopeOf(processor, 0.05, 1'000.0))};

    EXPECT_NEAR(depth, 0.4495, 0.002);
}

/**
 * @brief A tone above the voice band reaches the envelope 27.7 dB below a tone inside it.
 *
 * The low-pass filter is a second-order Butterworth section with its cutoff at 4.5 kHz, designed by the bilinear
 * transform at 48 kHz: |H(f)| = 1 / sqrt(1 + (tan(pi f / 48000) / tan(pi 4500 / 48000))^4), which is 0.9989 at
 * 1 kHz and 0.0410 at 15 kHz. A cutoff 500 Hz lower or higher would change the ratio by 2 dB.
 */
TEST(AmProcessorTest, AttenuatesAToneAboveTheVoiceBand) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};
    const std::vector<float> voiceTone{toneSamples(0.4, 1'000.0, SETTLED_SAMPLES + MEASURED_SAMPLES)};
    const std::vector<float> highTone{toneSamples(0.4, 15'000.0, SETTLED_SAMPLES + MEASURED_SAMPLES)};
    std::vector<float> audio(voiceTone.size());
    std::ranges::transform(voiceTone, highTone, audio.begin(), std::plus{});

    const std::vector<float> settledEnvelope{endOf(envelopeOf(processor, audio))};

    const double ratioDb{20.0 *
                         std::log10(componentOf(settledEnvelope, 1'000.0) / componentOf(settledEnvelope, 15'000.0))};
    EXPECT_NEAR(ratioDb, 27.7, 0.5);
}

/**
 * @brief Audio far above full scale is held within the envelope range instead of wrapped around it.
 *
 * A square wave of ten times full scale drives the envelope against both ends of its range before the gain
 * control has taken the level down.
 */
TEST(AmProcessorTest, HoldsOverdrivenAudioWithinTheEnvelopeRange) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};
    std::vector<float> squareWave(MEASURED_SAMPLES);
    for (std::size_t n{0}; n < squareWave.size(); ++n) {
        squareWave[n] = (n / 24) % 2 == 0 ? 10.0F : -10.0F;
    }

    const std::vector<float> envelope{envelopeOf(processor, squareWave)};

    const auto [minimum, maximum]{std::ranges::minmax(envelope)};
    EXPECT_FLOAT_EQ(minimum, 0.0F);
    EXPECT_FLOAT_EQ(maximum, 1.0F);
}

/**
 * @brief A tone at full scale starts without driving the envelope against the ends of its range: the gain
 *        control begins at a gain of 1.
 */
TEST(AmProcessorTest, StartsAToneAtFullScaleWithoutSaturation) {
    AmProcessor processor{static_cast<float>(SAMPLE_RATE)};

    const std::vector<float> envelope{envelopeOf(processor, toneSamples(1.0, 1'000.0, MEASURED_SAMPLES))};

    const auto [minimum, maximum]{std::ranges::minmax(envelope)};
    EXPECT_GT(minimum, 0.0F);
    EXPECT_LT(maximum, 1.0F);
}
