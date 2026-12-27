/**
 * @file test_ssb_processor.cpp
 * @brief Unit tests for the single-sideband modulation processor.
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
#include <complex>
#include <cstddef>
#include <numbers>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iq_sample.h"
#include "ssb_processor.h"

namespace {
    /**
     * @brief Sample rate of the audio and of the IQ samples in Hz.
     */
    constexpr double SAMPLE_RATE{48'000.0};

    /**
     * @brief Samples of a tenth of a second: 100 periods of a 1 kHz tone, 10 of a 100 Hz tone.
     */
    constexpr std::size_t MEASURED_SAMPLES{4'800};

    /**
     * @brief Samples after which the filters and the gain control have settled: a tenth of a second.
     */
    constexpr std::size_t SETTLED_SAMPLES{4'800};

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
     * @brief IQ sample of every sample of audio, processed in order, as I + jQ.
     */
    std::vector<std::complex<float>> signalOf(SsbProcessor& ssbProcessor, const std::vector<float>& audio) {
        std::vector<std::complex<float>> signal(audio.size());
        std::ranges::transform(audio, signal.begin(), [&ssbProcessor](float sample) {
            const rpitx::dsp::IqSample iq{ssbProcessor.process(sample)};
            return std::complex<float>{iq.i, iq.q};
        });
        return signal;
    }

    /**
     * @brief The last tenth of a second of a signal.
     */
    std::vector<std::complex<float>> endOf(const std::vector<std::complex<float>>& signal) {
        const std::span<const std::complex<float>> end{std::span{signal}.last(MEASURED_SAMPLES)};
        return {end.begin(), end.end()};
    }

    /**
     * @brief IQ samples of the last tenth of a second of a tone of 0.2 seconds, the processor settled.
     */
    std::vector<std::complex<float>> settledSignalOf(SsbProcessor& ssbProcessor, double amplitude, double frequency) {
        return endOf(signalOf(ssbProcessor, toneSamples(amplitude, frequency, SETTLED_SAMPLES + MEASURED_SAMPLES)));
    }

    /**
     * @brief Amplitude of the component of signal that turns at frequency: above the carrier for a positive
     *        frequency, below it for a negative one. The frequency has to fit the signal in whole periods.
     */
    double componentOf(const std::vector<std::complex<float>>& signal, double frequency) {
        std::complex<double> sum{0.0, 0.0};
        for (std::size_t n{0}; n < signal.size(); ++n) {
            const double phase{2.0 * std::numbers::pi * frequency * static_cast<double>(n) / SAMPLE_RATE};
            sum += std::complex<double>{signal[n]} * std::polar(1.0, -phase);
        }
        return std::abs(sum) / static_cast<double>(signal.size());
    }
}  // namespace

/**
 * @brief Silence keeps the carrier off: no IQ signal at all.
 */
TEST(SsbProcessorTest, SendsNothingForSilence) {
    SsbProcessor ssbProcessor{SsbMode::USB};
    const std::vector<float> silence(MEASURED_SAMPLES, 0.0F);
    const std::vector<std::complex<float>> noSignal(MEASURED_SAMPLES);

    const std::vector<std::complex<float>> signal{signalOf(ssbProcessor, silence)};

    EXPECT_EQ(signal, noSignal);
}

namespace {
    struct SidebandTestCase {
        std::string_view name;
        SsbMode mode{};
        double sidebandFrequency{};  ///< Where a 1 kHz tone is sent, relative to the carrier, in Hz.
    };

    /**
     * @brief Render a SidebandTestCase as its name and the frequency of the tone for gtest listings and failure
     *        messages.
     */
    void PrintTo(const SidebandTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sidebandFrequency=" << testCase.sidebandFrequency << "}";
    }

    /**
     * @brief The two sidebands: a 1 kHz tone is sent 1 kHz above the carrier in the upper and 1 kHz below it in
     *        the lower sideband.
     */
    std::vector<SidebandTestCase> makeSidebandTestCases() {
        return {
            SidebandTestCase{.name = "UpperSideband", .mode = SsbMode::USB, .sidebandFrequency = 1'000.0},
            SidebandTestCase{.name = "LowerSideband", .mode = SsbMode::LSB, .sidebandFrequency = -1'000.0},
        };
    }
}  // namespace

class SsbProcessorSidebandTest : public ::testing::TestWithParam<SidebandTestCase> {};

/**
 * @brief A tone is sent in the sideband of the mode at the target level of the gain control, 0.8.
 *
 * The magnitude of the IQ signal of a tone is steady, so the gain control levels it to its target but for a
 * ripple of 0.0001: a tenth of the 0.001 allowed.
 */
TEST_P(SsbProcessorSidebandTest, SendsAToneInTheSidebandOfTheModeAtTheTargetLevel) {
    const auto& testCase{GetParam()};
    SsbProcessor ssbProcessor{testCase.mode};

    const std::vector<std::complex<float>> signal{settledSignalOf(ssbProcessor, 0.5, 1'000.0)};

    EXPECT_NEAR(componentOf(signal, testCase.sidebandFrequency), 0.8, 0.001);
}

INSTANTIATE_TEST_SUITE_P(UpperAndLower, SsbProcessorSidebandTest, ::testing::ValuesIn(makeSidebandTestCases()),
                         [](const ::testing::TestParamInfo<SidebandTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The other sideband of a tone is suppressed by 80 dB at least.
 *
 * The 255-tap Hilbert filter with its Blackman window has a gain of 0.99986 at 1 kHz, which leaves the other
 * sideband 83 dB below the wanted one. A Hamming window or half the taps would leave it at 64 - 67 dB.
 */
TEST(SsbProcessorTest, SuppressesTheOtherSideband) {
    SsbProcessor ssbProcessor{SsbMode::USB};

    const std::vector<std::complex<float>> signal{settledSignalOf(ssbProcessor, 0.5, 1'000.0)};

    const double suppressionDb{20.0 * std::log10(componentOf(signal, 1'000.0) / componentOf(signal, -1'000.0))};
    EXPECT_GE(suppressionDb, 80.0);
}

/**
 * @brief The gain is not raised in a pause: below its gate of 0.003 the gain control holds its level.
 *
 * A tone of 0.5 leaves the band-pass filter at 0.495 and is sent at the target level 0.8 with a gain of 1.62.
 * A tone of 0.002 behind it lies below the gate and keeps the gain the level detector has when the first tone
 * has died away in the filters: the magnitude stays above the gate for 287 samples, and the detector, which
 * follows a falling magnitude by 0.1 % a sample, is down at 0.436 by then, a gain of 1.83. The level of the tone
 * is 0.002 * 0.99 * 1.83 = 0.0036; a gain control that released in the pause would raise the tone by its largest
 * gain of 10, to 0.02.
 */
TEST(SsbProcessorTest, HoldsItsGainBelowTheGate) {
    SsbProcessor ssbProcessor{SsbMode::USB};
    std::vector<float> audio{toneSamples(0.5, 1'000.0, SETTLED_SAMPLES)};
    const std::vector<float> pause{toneSamples(0.002, 1'000.0, 2 * MEASURED_SAMPLES)};
    audio.insert(audio.end(), pause.begin(), pause.end());

    const std::vector<std::complex<float>> pauseSignal{endOf(signalOf(ssbProcessor, audio))};

    EXPECT_NEAR(componentOf(pauseSignal, 1'000.0), 0.0036, 0.0003);
}

namespace {
    struct VoiceBandTestCase {
        std::string_view name;
        double frequency{};
        double expectedLevel{};
    };

    /**
     * @brief Render a VoiceBandTestCase as its name, the frequency of the tone and the expected level for gtest
     *        listings and failure messages.
     */
    void PrintTo(const VoiceBandTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {frequency=" << testCase.frequency << ", expectedLevel=" << testCase.expectedLevel
            << "}";
    }

    /**
     * @brief Tones below, inside and above the 300 - 3000 Hz voice band, with the level of their I samples.
     *
     * A tone of 0.05 gets the largest gain of 10, so its level is 0.5 times the gain of the band-pass filter: a
     * second-order Butterworth high-pass section at 300 Hz and a low-pass section at 3 kHz, designed by the
     * bilinear transform at 48 kHz. With t(f) = tan(pi f / 48000) their gains are
     * 1 / sqrt(1 + (t(300) / t(f))^4) and 1 / sqrt(1 + (t(f) / t(3000))^4): 0.1104 and 1.0000 at 100 Hz,
     * 0.9960 and 0.9942 at 1 kHz, 1.0000 and 0.2247 at 6 kHz.
     */
    std::vector<VoiceBandTestCase> makeVoiceBandTestCases() {
        return {
            VoiceBandTestCase{.name = "BelowTheVoiceBand", .frequency = 100.0, .expectedLevel = 0.0552},
            VoiceBandTestCase{.name = "InsideTheVoiceBand", .frequency = 1'000.0, .expectedLevel = 0.4951},
            VoiceBandTestCase{.name = "AboveTheVoiceBand", .frequency = 6'000.0, .expectedLevel = 0.1124},
        };
    }
}  // namespace

class SsbProcessorVoiceBandTest : public ::testing::TestWithParam<VoiceBandTestCase> {};

/**
 * @brief A tone inside the voice band passes the band-pass filter, one outside it is attenuated as the two
 *        Butterworth sections of the filter attenuate it.
 *
 * The I samples are the filtered audio with the gain applied, so their two sidebands add up to the level of
 * the tone. The expected levels are rounded to four digits, and the filters work in single precision: the
 * 0.001 allowed is twenty times both.
 */
TEST_P(SsbProcessorVoiceBandTest, LimitsTheAudioToTheVoiceBand) {
    const auto& testCase{GetParam()};
    SsbProcessor ssbProcessor{SsbMode::USB};

    const std::vector<std::complex<float>> signal{settledSignalOf(ssbProcessor, 0.05, testCase.frequency)};

    std::vector<std::complex<float>> inPhaseSignal(signal.size());
    std::ranges::transform(signal, inPhaseSignal.begin(), [](std::complex<float> sample) {
        return std::complex<float>{sample.real(), 0.0F};
    });
    EXPECT_NEAR(2.0 * componentOf(inPhaseSignal, testCase.frequency), testCase.expectedLevel, 0.001);
}

INSTANTIATE_TEST_SUITE_P(Tones, SsbProcessorVoiceBandTest, ::testing::ValuesIn(makeVoiceBandTestCases()),
                         [](const ::testing::TestParamInfo<VoiceBandTestCase>& info) {
                             return std::string{info.param.name};
                         });
