/**
 * @file test_fmrds_processor.cpp
 * @brief Unit tests for the FM broadcast multiplex processor.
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
#include <cstdint>
#include <functional>
#include <numbers>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "fmrds_processor.h"
#include "rds_encoder.h"
#include "rds_pulse.h"
#include "rds_receiver.h"

namespace {
    /**
     * @brief Sample rate of the multiplex signal and of the audio handed to the processor, in Hz.
     */
    constexpr int SAMPLE_RATE{228'000};

    /**
     * @brief Peak deviation of FM broadcasting in Hz.
     */
    constexpr float PEAK_DEVIATION{75'000.0F};

    /**
     * @brief Frames of a tenth of a second: whole periods of 1 kHz, 5 kHz, 19 kHz, 37 kHz and 39 kHz.
     */
    constexpr std::size_t MEASURED_FRAMES{22'800};

    /**
     * @brief Frames after which the gain control has settled: two seconds, about ten of its release time
     *        constants.
     */
    constexpr std::size_t SETTLED_FRAMES{456'000};

    /**
     * @brief Frames of twelve RDS groups of 104 bits of 192 samples.
     */
    constexpr std::size_t TWELVE_GROUPS_FRAMES{12 * static_cast<std::size_t>(RDS_BITS_PER_GROUP) * RDS_SAMPLES_PER_BIT};

    /**
     * @brief Configuration of a processor of the given number of channels with the 50 us pre-emphasis.
     */
    constexpr FmRdsConfig configOf(int channels) {
        return {.channels       = channels,
                .mpxSampleRate  = SAMPLE_RATE,
                .peakDeviation  = PEAK_DEVIATION,
                .preEmphasisTau = 50e-6F};
    }

    /**
     * @brief Frames of a tone that starts at phase 0.
     */
    std::vector<float> toneFrames(double amplitude, double frequency, std::size_t count) {
        std::vector<float> frames(count);
        for (std::size_t n{0}; n < count; ++n) {
            frames[n] = static_cast<float>(
                amplitude * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(n) / SAMPLE_RATE));
        }
        return frames;
    }

    /**
     * @brief Stereo audio of a 1 kHz tone of amplitude 0.5 times the level of each channel: left and right
     *        samples in turn.
     */
    std::vector<float> stereoTone(double leftLevel, double rightLevel, std::size_t frames) {
        const std::vector<float> tone{toneFrames(0.5, 1'000.0, frames)};
        std::vector<float> audio;
        audio.reserve(2 * frames);
        for (const float sample: tone) {
            audio.push_back(static_cast<float>(leftLevel) * sample);
            audio.push_back(static_cast<float>(rightLevel) * sample);
        }
        return audio;
    }

    /**
     * @brief Multiplex signal of audio, one frequency deviation per frame.
     */
    std::vector<float> multiplexOf(FmRdsProcessor& fmRdsProcessor, const std::vector<float>& audio,
                                   std::size_t frames) {
        std::vector<float> multiplex(frames);
        fmRdsProcessor.process(audio, multiplex);
        return multiplex;
    }

    /**
     * @brief The last tenth of a second of a multiplex signal.
     */
    std::vector<float> endOf(const std::vector<float>& multiplex) {
        const std::span<const float> end{std::span{multiplex}.last(MEASURED_FRAMES)};
        return {end.begin(), end.end()};
    }

    /**
     * @brief Component of samples at frequency as a phasor: its magnitude is the amplitude of the component.
     *        The frequency has to fit the samples in whole periods.
     */
    std::complex<double> phasorOf(const std::vector<float>& samples, double frequency) {
        std::complex<double> sum{0.0, 0.0};
        for (std::size_t n{0}; n < samples.size(); ++n) {
            const double phase{2.0 * std::numbers::pi * frequency * static_cast<double>(n) / SAMPLE_RATE};
            sum += static_cast<double>(samples[n]) * std::polar(1.0, -phase);
        }
        return 2.0 * sum / static_cast<double>(samples.size());
    }

    /**
     * @brief Amplitude of the component of samples at frequency.
     */
    double componentOf(const std::vector<float>& samples, double frequency) {
        return std::abs(phasorOf(samples, frequency));
    }

    struct ConfigTestCase {
        std::string_view name;
        int channels{};
        int mpxSampleRate{};
    };

    /**
     * @brief Render a ConfigTestCase as its name, the channels and the sample rate for gtest listings and failure
     *        messages.
     */
    void PrintTo(const ConfigTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", mpxSampleRate=" << testCase.mpxSampleRate
            << "}";
    }

    /**
     * @brief Configurations no processor can be built for: audio of no channel or of three, and sample rates of
     *        zero and below it.
     */
    std::vector<ConfigTestCase> makeConfigTestCases() {
        return {
            ConfigTestCase{.name = "ZeroChannels", .channels = 0, .mpxSampleRate = SAMPLE_RATE},
            ConfigTestCase{.name = "ThreeChannels", .channels = 3, .mpxSampleRate = SAMPLE_RATE},
            ConfigTestCase{.name = "ZeroSampleRate", .channels = 1, .mpxSampleRate = 0},
            ConfigTestCase{.name = "NegativeSampleRate", .channels = 2, .mpxSampleRate = -SAMPLE_RATE},
        };
    }
}  // namespace

class FmRdsProcessorConfigTest : public ::testing::TestWithParam<ConfigTestCase> {};

/**
 * @brief A configuration without mono or stereo audio or without a sample rate is refused when the processor
 *        is built.
 */
TEST_P(FmRdsProcessorConfigTest, ThrowsOnAConfigurationItCannotRun) {
    const auto& testCase{GetParam()};
    const FmRdsConfig config{.channels       = testCase.channels,
                             .mpxSampleRate  = testCase.mpxSampleRate,
                             .peakDeviation  = PEAK_DEVIATION,
                             .preEmphasisTau = 50e-6F};

    EXPECT_THROW({ [[maybe_unused]] const FmRdsProcessor fmRdsProcessor{config}; }, std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(InvalidSettings, FmRdsProcessorConfigTest, ::testing::ValuesIn(makeConfigTestCases()),
                         [](const ::testing::TestParamInfo<ConfigTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct BlockSizeTestCase {
        std::string_view name;
        int channels{};
        std::size_t audioSamples{};
        std::size_t multiplexFrames{};
    };

    /**
     * @brief Render a BlockSizeTestCase as its name and the sizes for gtest listings and failure messages.
     */
    void PrintTo(const BlockSizeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", audioSamples=" << testCase.audioSamples
            << ", multiplexFrames=" << testCase.multiplexFrames << "}";
    }

    /**
     * @brief Blocks whose audio does not hold one sample per channel for every frame of the multiplex signal.
     */
    std::vector<BlockSizeTestCase> makeBlockSizeTestCases() {
        return {
            BlockSizeTestCase{.name = "MonoOneSampleShort", .channels = 1, .audioSamples = 99, .multiplexFrames = 100},
            BlockSizeTestCase{.name = "MonoOneSampleLong", .channels = 1, .audioSamples = 101, .multiplexFrames = 100},
            BlockSizeTestCase{
                .name = "StereoWithOneSampleAFrame", .channels = 2, .audioSamples = 100, .multiplexFrames = 100},
            BlockSizeTestCase{
                .name = "StereoOneSampleLong", .channels = 2, .audioSamples = 201, .multiplexFrames = 100},
        };
    }
}  // namespace

class FmRdsProcessorBlockSizeTest : public ::testing::TestWithParam<BlockSizeTestCase> {};

/**
 * @brief A block of audio that does not match the frames asked for is refused instead of read past its end.
 */
TEST_P(FmRdsProcessorBlockSizeTest, ThrowsOnAudioOfAnotherSizeThanTheFrames) {
    const auto& testCase{GetParam()};
    FmRdsProcessor fmRdsProcessor{configOf(testCase.channels)};
    const std::vector<float> audio(testCase.audioSamples);
    std::vector<float> multiplex(testCase.multiplexFrames);

    EXPECT_THROW(fmRdsProcessor.process(audio, multiplex), std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(WrongSampleCounts, FmRdsProcessorBlockSizeTest, ::testing::ValuesIn(makeBlockSizeTestCases()),
                         [](const ::testing::TestParamInfo<BlockSizeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Mono silence is the RDS subcarrier alone: between the lowest deviation EN 50067:1998 1.3 allows it,
 *        1 kHz, and the 5 % of the peak deviation it is given here, 3.75 kHz, and without a pilot tone.
 *
 * A pilot tone would be 7.5 kHz at 19 kHz. The RDS subcarrier, 38 kHz away, leaks less than
 * 3750 / (pi * 38000 * 0.1) = 0.3 Hz into the tenth of a second measured, far below the 10 Hz allowed.
 */
TEST(FmRdsProcessorTest, SendsTheRdsSubcarrierAloneForMonoSilence) {
    FmRdsProcessor fmRdsProcessor{configOf(1)};
    const std::vector<float> silence(TWELVE_GROUPS_FRAMES, 0.0F);

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, silence, TWELVE_GROUPS_FRAMES)};

    const auto [minimum, maximum]{std::ranges::minmax(multiplex)};
    EXPECT_GE(maximum, 1'000.0F);
    EXPECT_LE(maximum, 3'750.0F);
    EXPECT_GE(minimum, -3'750.0F);
    EXPECT_LT(componentOf(endOf(multiplex), 19'000.0), 10.0);
}

/**
 * @brief A stereo multiplex carries the 19 kHz pilot tone at a tenth of the peak deviation, 7.5 kHz: the upper
 *        end of the 8 - 10 % of ITU-R BS.450.
 *
 * The RDS subcarrier next to it leaks less than 0.2 % of the pilot into the measurement.
 */
TEST(FmRdsProcessorTest, AddsThePilotToneAtATenthOfThePeakDeviationForStereo) {
    FmRdsProcessor fmRdsProcessor{configOf(2)};
    const std::vector<float> silence(2 * MEASURED_FRAMES, 0.0F);

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, silence, MEASURED_FRAMES)};

    EXPECT_NEAR(componentOf(multiplex, 19'000.0), 7'500.0, 15.0);
}

/**
 * @brief Mono audio deviates the carrier by at least what audio at the target of the gain control would, and by
 *        less than audio at full scale.
 *
 * Mono audio gets 0.9 of the peak deviation, the share of the sum of two stereo channels: 0.9 * 0.8 * 75 kHz =
 * 54 kHz for audio levelled to the target 0.8, and 67.5 kHz at full scale. The gain control never takes the
 * peak of a tone for more than it is.
 */
TEST(FmRdsProcessorTest, SendsMonoAudioBetweenTheTargetAndFullScale) {
    FmRdsProcessor fmRdsProcessor{configOf(1)};
    const std::size_t frames{SETTLED_FRAMES + MEASURED_FRAMES};

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, toneFrames(0.5, 1'000.0, frames), frames)};

    const double toneDeviation{componentOf(endOf(multiplex), 1'000.0)};
    EXPECT_GE(toneDeviation, 54'000.0);
    EXPECT_LT(toneDeviation, 67'500.0);
}

namespace {
    struct StereoTestCase {
        std::string_view name;
        double leftLevel{};
        double rightLevel{};
        double expectedSidebandShare{};
    };

    /**
     * @brief Render a StereoTestCase as its name, the channel levels and the expected share for gtest listings
     *        and failure messages.
     */
    void PrintTo(const StereoTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {leftLevel=" << testCase.leftLevel << ", rightLevel=" << testCase.rightLevel
            << ", expectedSidebandShare=" << testCase.expectedSidebandShare << "}";
    }

    /**
     * @brief A tone in the left channel, the right one, both alike and both in opposite phase.
     *
     * The sum of the channels is sent as it is and their difference on the suppressed 38 kHz subcarrier, both
     * with the same gain. A tone of amplitude a in one channel is a sum of a and a difference of a, which the
     * subcarrier splits into two sidebands of a / 2: each sideband has a quarter of the three components. Equal
     * channels have no difference and so no sidebands; opposite channels have no sum, so each sideband has half.
     */
    std::vector<StereoTestCase> makeStereoTestCases() {
        return {
            StereoTestCase{.name = "LeftOnly", .leftLevel = 1.0, .rightLevel = 0.0, .expectedSidebandShare = 0.25},
            StereoTestCase{.name = "RightOnly", .leftLevel = 0.0, .rightLevel = 1.0, .expectedSidebandShare = 0.25},
            StereoTestCase{.name = "BothAlike", .leftLevel = 1.0, .rightLevel = 1.0, .expectedSidebandShare = 0.0},
            StereoTestCase{.name = "BothOpposite", .leftLevel = 1.0, .rightLevel = -1.0, .expectedSidebandShare = 0.5},
        };
    }
}  // namespace

class FmRdsProcessorStereoTest : public ::testing::TestWithParam<StereoTestCase> {};

/**
 * @brief The sum of the channels and the two sidebands of their difference share the deviation of the audio as
 *        the channels are alike or not, and together they stay between the target and full scale as mono audio
 *        does.
 *
 * A difference sent with 4 % more or less gain than the sum would move a share of a quarter by the 0.005 allowed.
 */
TEST_P(FmRdsProcessorStereoTest, SplitsTheAudioIntoTheSumAndTheSidebandsOfTheDifference) {
    const auto& testCase{GetParam()};
    FmRdsProcessor fmRdsProcessor{configOf(2)};
    const std::size_t frames{SETTLED_FRAMES + MEASURED_FRAMES};

    const std::vector<float> multiplex{
        endOf(multiplexOf(fmRdsProcessor, stereoTone(testCase.leftLevel, testCase.rightLevel, frames), frames))};

    const double lowerSideband{componentOf(multiplex, 37'000.0)};
    const double upperSideband{componentOf(multiplex, 39'000.0)};
    const double audioDeviation{componentOf(multiplex, 1'000.0) + lowerSideband + upperSideband};
    EXPECT_GE(audioDeviation, 54'000.0);
    EXPECT_LT(audioDeviation, 67'500.0);
    EXPECT_NEAR(lowerSideband / audioDeviation, testCase.expectedSidebandShare, 0.005);
    EXPECT_NEAR(upperSideband / audioDeviation, testCase.expectedSidebandShare, 0.005);
}

INSTANTIATE_TEST_SUITE_P(ChannelLevels, FmRdsProcessorStereoTest, ::testing::ValuesIn(makeStereoTestCases()),
                         [](const ::testing::TestParamInfo<StereoTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The 38 kHz subcarrier crosses zero with a positive slope whenever the pilot tone is zero, the phase
 *        ITU-R BS.450 asks for.
 *
 * With the pilot P sin(p) the subcarrier is sin(2p), and a tone A sin(a) in the left channel gives the upper
 * sideband -(A / 2) cos(2p + a) next to the tone itself. Written as phasors, the upper sideband divided by the
 * square of the pilot and by the tone is a quarter of a turn ahead whatever the phases of pilot and tone are;
 * a subcarrier of the opposite polarity would be a quarter of a turn behind, and one a sample of the 228 kHz
 * rate early or late 60 degrees off. The 0.05 rad allowed are 3 degrees.
 */
TEST(FmRdsProcessorTest, LocksTheStereoSubcarrierToThePilotTone) {
    FmRdsProcessor fmRdsProcessor{configOf(2)};
    const std::size_t frames{SETTLED_FRAMES + MEASURED_FRAMES};

    const std::vector<float> multiplex{endOf(multiplexOf(fmRdsProcessor, stereoTone(1.0, 0.0, frames), frames))};

    const std::complex<double> pilot{phasorOf(multiplex, 19'000.0)};
    const std::complex<double> relation{phasorOf(multiplex, 39'000.0) / (pilot * pilot * phasorOf(multiplex, 1'000.0))};
    EXPECT_NEAR(std::arg(relation), std::numbers::pi / 2.0, 0.05);
}

/**
 * @brief The RDS subcarrier is locked in phase or in quadrature to the third harmonic of the pilot tone, within
 *        the 10 degrees of EN 50067:1998 1.2.
 *
 * The multiplex of stereo silence is the pilot P sin(p) and the RDS subcarrier. With the pilot taken out it is
 * multiplied by sin(3p) and by cos(3p) and summed over every period of the pilot, three whole cycles of the
 * subcarrier. A subcarrier at the angle a to the third harmonic leaves its energy in the two sums as cos(a)^2
 * to sin(a)^2: within 10 degrees of 0 or of 90 degrees the smaller share is at most tan(10 degrees)^2 = 3.1 %
 * of the larger one.
 */
TEST(FmRdsProcessorTest, LocksTheRdsSubcarrierToTheThirdHarmonicOfThePilotTone) {
    constexpr std::size_t pilotPeriod{12};
    constexpr double largestShare{0.031};
    FmRdsProcessor fmRdsProcessor{configOf(2)};
    const std::vector<float> silence(2 * MEASURED_FRAMES, 0.0F);

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, silence, MEASURED_FRAMES)};

    // The phasor of P sin(p) is P at the angle p - pi / 2
    const std::complex<double> pilot{phasorOf(multiplex, 19'000.0)};
    double inPhase{0.0};
    double inQuadrature{0.0};
    for (std::size_t start{0}; start + pilotPeriod <= multiplex.size(); start += pilotPeriod) {
        std::complex<double> product{0.0, 0.0};
        for (std::size_t n{start}; n < start + pilotPeriod; ++n) {
            const double pilotPhase{(2.0 * std::numbers::pi * 19'000.0 * static_cast<double>(n) / SAMPLE_RATE) +
                                    std::arg(pilot) + (std::numbers::pi / 2.0)};
            const double subcarrier{static_cast<double>(multiplex[n]) - (std::abs(pilot) * std::sin(pilotPhase))};
            product += subcarrier * std::polar(1.0, 3.0 * pilotPhase);
        }
        inPhase += product.imag() * product.imag();
        inQuadrature += product.real() * product.real();
    }

    EXPECT_LE(std::min(inPhase, inQuadrature), largestShare * std::max(inPhase, inQuadrature));
}

namespace {
    struct PreEmphasisTestCase {
        std::string_view name;
        float preEmphasisTau{};
        double expectedRiseDb{};
    };

    /**
     * @brief Render a PreEmphasisTestCase as its name, the time constant and the expected rise for gtest listings
     *        and failure messages.
     */
    void PrintTo(const PreEmphasisTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {preEmphasisTau=" << testCase.preEmphasisTau
            << ", expectedRiseDb=" << testCase.expectedRiseDb << "}";
    }

    /**
     * @brief The two time constants of FM broadcasting with the rise of 5 kHz over 1 kHz.
     *
     * A pre-emphasis of the time constant t raises a frequency f by sqrt(1 + (2 pi f t)^2): 1.862 at 5 kHz and
     * 1.048 at 1 kHz for 50 us, 4.99 dB between them, and 2.560 and 1.105 for 75 us, 7.29 dB.
     */
    std::vector<PreEmphasisTestCase> makePreEmphasisTestCases() {
        return {
            PreEmphasisTestCase{.name = "FiftyMicroseconds", .preEmphasisTau = 50e-6F, .expectedRiseDb = 4.99},
            PreEmphasisTestCase{.name = "SeventyFiveMicroseconds", .preEmphasisTau = 75e-6F, .expectedRiseDb = 7.29},
        };
    }
}  // namespace

class FmRdsProcessorPreEmphasisTest : public ::testing::TestWithParam<PreEmphasisTestCase> {};

/**
 * @brief The higher of two tones of one level is sent stronger by the pre-emphasis of the time constant.
 *
 * The filter of the processor levels off far above the audio band and the 15 kHz low-pass filter leaves 5 kHz
 * alone, so the rise stays within a quarter of a decibel of the formula.
 */
TEST_P(FmRdsProcessorPreEmphasisTest, RaisesTheHigherOfTwoTonesByThePreEmphasis) {
    const auto& testCase{GetParam()};
    FmRdsProcessor fmRdsProcessor{{.channels       = 1,
                                   .mpxSampleRate  = SAMPLE_RATE,
                                   .peakDeviation  = PEAK_DEVIATION,
                                   .preEmphasisTau = testCase.preEmphasisTau}};
    const std::size_t frames{SETTLED_FRAMES + MEASURED_FRAMES};
    const std::vector<float> lowTone{toneFrames(0.3, 1'000.0, frames)};
    const std::vector<float> highTone{toneFrames(0.3, 5'000.0, frames)};
    std::vector<float> audio(frames);
    std::ranges::transform(lowTone, highTone, audio.begin(), std::plus{});

    const std::vector<float> multiplex{endOf(multiplexOf(fmRdsProcessor, audio, frames))};

    const double riseDb{20.0 * std::log10(componentOf(multiplex, 5'000.0) / componentOf(multiplex, 1'000.0))};
    EXPECT_NEAR(riseDb, testCase.expectedRiseDb, 0.25);
}

INSTANTIATE_TEST_SUITE_P(TimeConstants, FmRdsProcessorPreEmphasisTest, ::testing::ValuesIn(makePreEmphasisTestCases()),
                         [](const ::testing::TestParamInfo<PreEmphasisTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Audio far above full scale never deviates the carrier beyond the peak deviation.
 *
 * Both channels carry a square wave of ten times full scale.
 */
TEST(FmRdsProcessorTest, KeepsOverdrivenAudioWithinThePeakDeviation) {
    FmRdsProcessor fmRdsProcessor{configOf(2)};
    std::vector<float> squareWave(2 * MEASURED_FRAMES);
    for (std::size_t sample{0}; sample < squareWave.size(); ++sample) {
        squareWave[sample] = (sample / 456) % 2 == 0 ? 10.0F : -10.0F;
    }

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, squareWave, MEASURED_FRAMES)};

    const auto [minimum, maximum]{std::ranges::minmax(multiplex)};
    EXPECT_GE(minimum, -PEAK_DEVIATION);
    EXPECT_LE(maximum, PEAK_DEVIATION);
}

namespace {
    struct ChannelsTestCase {
        std::string_view name;
        int channels{};
        int expectedStereoBit{};
    };

    /**
     * @brief Render a ChannelsTestCase as its name and the expected bit for gtest listings and failure messages.
     */
    void PrintTo(const ChannelsTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels
            << ", expectedStereoBit=" << testCase.expectedStereoBit << "}";
    }

    /**
     * @brief Mono and stereo with bit d0 of the decoder identification: 0 for mono, 1 for stereo
     *        (EN 50067:1998 table 9).
     */
    std::vector<ChannelsTestCase> makeChannelsTestCases() {
        return {
            ChannelsTestCase{.name = "Mono", .channels = 1, .expectedStereoBit = 0},
            ChannelsTestCase{.name = "Stereo", .channels = 2, .expectedStereoBit = 1},
        };
    }
}  // namespace

class FmRdsProcessorChannelsTest : public ::testing::TestWithParam<ChannelsTestCase> {};

/**
 * @brief The RDS groups of the multiplex signal carry the PI code given to the encoder of the processor and
 *        tell a receiver whether the multiplex is stereo.
 *
 * Bit d0 of the decoder identification travels in the type 0A group with the segment address 3, the two least
 * significant bits of block 2, as its third least significant bit (EN 50067:1998 figure 12).
 */
TEST_P(FmRdsProcessorChannelsTest, TellsAReceiverThePiCodeAndWhetherTheMultiplexIsStereo) {
    const auto& testCase{GetParam()};
    constexpr uint16_t pi{0xD3C5};
    FmRdsProcessor fmRdsProcessor{configOf(testCase.channels)};
    fmRdsProcessor.encoder().setPi(pi);
    const std::vector<float> silence(static_cast<std::size_t>(testCase.channels) * TWELVE_GROUPS_FRAMES, 0.0F);

    const std::vector<float> multiplex{multiplexOf(fmRdsProcessor, silence, TWELVE_GROUPS_FRAMES)};

    const std::vector<rds_receiver::Group> groups{rds_receiver::groupsOf(rds_receiver::demodulate(multiplex))};
    const auto lastSegment{std::ranges::find_if(groups, [](const rds_receiver::Group& group) {
        return group.typeCode() == 0 && (group.words[1] & 0x3U) == 3U;
    })};
    ASSERT_NE(lastSegment, groups.end());
    const int stereoBit{(lastSegment->words[1] >> 2) & 1};
    EXPECT_EQ(stereoBit, testCase.expectedStereoBit);
    EXPECT_TRUE(std::ranges::all_of(
        groups, [](const rds_receiver::Group& group) { return group.valid() && group.words[0] == pi; }));
}

INSTANTIATE_TEST_SUITE_P(Multiplexes, FmRdsProcessorChannelsTest, ::testing::ValuesIn(makeChannelsTestCases()),
                         [](const ::testing::TestParamInfo<ChannelsTestCase>& info) {
                             return std::string{info.param.name};
                         });
