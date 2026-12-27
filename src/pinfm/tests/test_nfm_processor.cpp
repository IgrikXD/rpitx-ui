/**
 * @file test_nfm_processor.cpp
 * @brief Unit tests for the narrow-band FM frequency-deviation processor.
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
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <span>
#include <vector>

#include "nfm_processor.h"

namespace {
    /**
     * @brief Sample rate of the audio in Hz.
     */
    constexpr float SAMPLE_RATE{48'000.0F};

    /**
     * @brief Peak deviation of the processors of the tests in Hz: the wide mode.
     */
    constexpr float PEAK_DEVIATION{5'000.0F};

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
     * @brief Frequency deviation of every sample of audio, processed in order.
     */
    std::vector<float> deviationOf(NfmProcessor& nfmProcessor, const std::vector<float>& audio) {
        std::vector<float> deviation(audio.size());
        std::ranges::transform(
            audio, deviation.begin(), [&nfmProcessor](float sample) { return nfmProcessor.process(sample); });
        return deviation;
    }

    /**
     * @brief The last tenth of a second of a deviation.
     */
    std::vector<float> endOf(const std::vector<float>& deviation) {
        const std::span<const float> end{std::span{deviation}.last(MEASURED_SAMPLES)};
        return {end.begin(), end.end()};
    }

    /**
     * @brief Deviation of the last tenth of a second of a tone of 2.1 seconds, the gain control settled.
     */
    std::vector<float> settledDeviationOf(NfmProcessor& nfmProcessor, double amplitude, double frequency) {
        return endOf(deviationOf(nfmProcessor, toneSamples(amplitude, frequency, SETTLED_SAMPLES + MEASURED_SAMPLES)));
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
 * @brief Silence is sent as the unmodulated carrier: no deviation at all.
 */
TEST(NfmProcessorTest, SendsTheUnmodulatedCarrierForSilence) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};
    const std::vector<float> silence(MEASURED_SAMPLES, 0.0F);

    const std::vector<float> deviation{deviationOf(nfmProcessor, silence)};

    EXPECT_EQ(deviation, std::vector<float>(MEASURED_SAMPLES, 0.0F));
}

/**
 * @brief A constant offset of the audio does not shift the carrier: the deviation is back at 0 Hz once the
 *        30 Hz high-pass filter has settled.
 *
 * A tenth of a second is three periods of the 30 Hz cutoff: the step response of the filter has fallen to two
 * millionths of the offset by then, 0.007 Hz at the gain of 1.18 the gain control has reached.
 */
TEST(NfmProcessorTest, ReturnsToTheCarrierUnderAConstantOffset) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};
    const std::vector<float> offset(MEASURED_SAMPLES, 0.5F);

    const std::vector<float> deviation{deviationOf(nfmProcessor, offset)};

    EXPECT_NEAR(deviation.back(), 0.0F, 0.01F);
}

/**
 * @brief A steady tone deviates the carrier by the peak the gain control levels it to.
 *
 * The level detector of the gain control rises 30 times faster than it falls, so under a tone it settles where
 * its rise and its fall balance over a cycle: at k = 0.934 of the peak, the root of
 * 29 * (2 * sqrt(1 - k^2) - k * (pi - 2 * asin(k))) = k * pi - 2. The tone is levelled to a peak of
 * 0.8 / 0.934 = 0.857 of full scale, a deviation of 0.857 * 5000 = 4283 Hz; a target of the gain control 0.01
 * off would move it by the 50 Hz allowed.
 */
TEST(NfmProcessorTest, SendsASteadyToneWithTheDeviationOfItsLevelledPeak) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};

    const double toneDeviation{componentOf(settledDeviationOf(nfmProcessor, 1.0, 1'000.0), 1'000.0)};

    EXPECT_NEAR(toneDeviation, 4'283.0, 50.0);
}

/**
 * @brief The deviation scales with the peak deviation: the audio that deviates a wide transmitter by a
 *        frequency deviates a narrow one, of half the peak deviation, by half of it.
 */
TEST(NfmProcessorTest, ScalesTheDeviationWithThePeakDeviation) {
    NfmProcessor wideProcessor{SAMPLE_RATE, 5'000.0F};
    NfmProcessor narrowProcessor{SAMPLE_RATE, 2'500.0F};
    const std::vector<float> audio{toneSamples(0.5, 1'000.0, MEASURED_SAMPLES)};

    const std::vector<float> wideDeviation{deviationOf(wideProcessor, audio)};
    const std::vector<float> narrowDeviation{deviationOf(narrowProcessor, audio)};

    std::vector<float> doubledNarrowDeviation(narrowDeviation.size());
    std::ranges::transform(
        narrowDeviation, doubledNarrowDeviation.begin(), [](float deviation) { return 2.0F * deviation; });
    EXPECT_EQ(wideDeviation, doubledNarrowDeviation);
}

/**
 * @brief Audio far below the target is raised by 20 dB and no more.
 *
 * A tone of 0.05 would need a gain of 17 for the target of 0.8 and gets the largest gain of 10: an amplitude of
 * 0.5, which the 3 kHz low-pass filter leaves a 1 kHz tone but for 0.007 %. The deviation is 0.5 * 5000 Hz
 * less that share, 2499.8 Hz; the rounding of the single-precision filters stays far below the 0.1 Hz allowed.
 */
TEST(NfmProcessorTest, RaisesQuietAudioByTwentyDecibelsAtMost) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};

    const double toneDeviation{componentOf(settledDeviationOf(nfmProcessor, 0.05, 1'000.0), 1'000.0)};

    EXPECT_NEAR(toneDeviation, 2'499.8, 0.1);
}

/**
 * @brief The gain is not raised in a pause: below its gate of 0.003 the gain control holds its level.
 *
 * A tone at full scale is levelled with a gain of 0.8 / 0.934 = 0.857. A tone of 0.002 behind it lies below the
 * gate and keeps the gain the level detector has when the 30 Hz high-pass filter has settled: its transient of
 * 0.042, with the tone on it, is above the gate in about 715 samples, in each of which the detector falls by
 * 0.01 %, and the gain rises to 0.857 * 1.07 = 0.92. The deviation is 0.92 * 0.002 * 5000 = 9.2 Hz; a gain
 * control that released in the pause would have raised the tone 1.9 times by the end of its two tenths of a
 * second, to 17.7 Hz.
 */
TEST(NfmProcessorTest, HoldsItsGainBelowTheGate) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};
    std::vector<float> audio{toneSamples(1.0, 1'000.0, SETTLED_SAMPLES)};
    const std::vector<float> pause{toneSamples(0.002, 1'000.0, 2 * MEASURED_SAMPLES)};
    audio.insert(audio.end(), pause.begin(), pause.end());

    const double pauseDeviation{componentOf(endOf(deviationOf(nfmProcessor, audio)), 1'000.0)};

    EXPECT_NEAR(pauseDeviation, 9.2, 0.3);
}

/**
 * @brief A tone an octave above the voice band deviates the carrier 25.5 dB less than a tone inside it.
 *
 * The low-pass filter is a fourth-order Butterworth filter with its cutoff at 3 kHz, designed by the bilinear
 * transform at 48 kHz: |H(f)| = 1 / sqrt(1 + (tan(pi f / 48000) / tan(pi 3000 / 48000))^8), which is 0.99993
 * at 1 kHz and 0.0531 at 6 kHz. A second-order filter would take 13 dB off the higher tone, and two equal
 * second-order sections 25.8 dB: more than the 0.05 dB allowed.
 */
TEST(NfmProcessorTest, AttenuatesAToneAnOctaveAboveTheVoiceBand) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};
    const std::vector<float> voiceTone{toneSamples(0.4, 1'000.0, SETTLED_SAMPLES + MEASURED_SAMPLES)};
    const std::vector<float> highTone{toneSamples(0.4, 6'000.0, SETTLED_SAMPLES + MEASURED_SAMPLES)};
    std::vector<float> audio(voiceTone.size());
    std::ranges::transform(voiceTone, highTone, audio.begin(), std::plus{});

    const std::vector<float> settledDeviation{endOf(deviationOf(nfmProcessor, audio))};

    const double ratioDb{20.0 *
                         std::log10(componentOf(settledDeviation, 1'000.0) / componentOf(settledDeviation, 6'000.0))};
    EXPECT_NEAR(ratioDb, 25.5, 0.05);
}

/**
 * @brief Audio far above full scale is clipped at the peak deviation instead of deviating the carrier further.
 *
 * A square wave of ten times full scale drives the deviation against both of its limits before the gain control
 * has taken the level down.
 */
TEST(NfmProcessorTest, ClipsOverdrivenAudioAtThePeakDeviation) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};
    std::vector<float> squareWave(MEASURED_SAMPLES);
    for (std::size_t n{0}; n < squareWave.size(); ++n) {
        squareWave[n] = (n / 24) % 2 == 0 ? 10.0F : -10.0F;
    }

    const std::vector<float> deviation{deviationOf(nfmProcessor, squareWave)};

    const auto [minimum, maximum]{std::ranges::minmax(deviation)};
    EXPECT_FLOAT_EQ(minimum, -PEAK_DEVIATION);
    EXPECT_FLOAT_EQ(maximum, PEAK_DEVIATION);
}

/**
 * @brief A tone of half of full scale starts without being clipped: the gain control begins at a gain of 1.
 *
 * A gain control that began at its largest gain of 10 would turn the opening of the tone into a square wave
 * between the two limits of the deviation.
 */
TEST(NfmProcessorTest, StartsAToneWithoutClipping) {
    NfmProcessor nfmProcessor{SAMPLE_RATE, PEAK_DEVIATION};

    const std::vector<float> deviation{deviationOf(nfmProcessor, toneSamples(0.5, 1'000.0, MEASURED_SAMPLES))};

    const auto [minimum, maximum]{std::ranges::minmax(deviation)};
    EXPECT_GT(minimum, -PEAK_DEVIATION);
    EXPECT_LT(maximum, PEAK_DEVIATION);
}
