/**
 * @file test_audio_pipeline.cpp
 * @brief Unit tests for validateAudioFormat, validateLoopSupport, and AudioPipeline.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "audio_pipeline.h"
#include "captured_streams_mixin.h"
#include "fake_audio_source.h"
#include "mock_audio_source.h"
#include "signal_continuity.h"

namespace {
    /**
     * @brief Inclusive lower bound on the audio sample rate accepted by validateAudioFormat -
     *        matches the lower end of the (8 kHz - 192 kHz) window declared by the project's
     *        CLI front-ends.
     */
    constexpr int kMinSampleRateHz{8'000};

    /**
     * @brief Inclusive upper bound on the audio sample rate accepted by validateAudioFormat -
     *        matches the upper end of the (8 kHz - 192 kHz) window declared by the project's
     *        CLI front-ends.
     */
    constexpr int kMaxSampleRateHz{192'000};

    /**
     * @brief Broadcast sample rate (48 kHz). Default for every non-resample pipeline test
     *        and for the mono validate case.
     */
    constexpr int kBroadcastRateHz{48'000};

    /**
     * @brief CD-audio sample rate (44.1 kHz). Paired with stereo on the stereo validate case
     *        and used as the asymmetric peer of kBroadcastRateHz in the resample sweep.
     */
    constexpr int kCdAudioRateHz{44'100};

    /**
     * @brief Reads of a looped source after which a loop over it counts as one without end.
     */
    constexpr std::size_t ENDLESS_LOOP_READS{1'000};
}  // namespace

namespace {
    struct ValidateAudioFormatAcceptTestCase {
        std::string_view name;
        int channels{};
        int sampleRate{};
    };

    /**
     * @brief Render a ValidateAudioFormatAcceptTestCase as its name plus the (channels,
     *        sampleRate) pair for gtest listings and failure messages.
     */
    void PrintTo(const ValidateAudioFormatAcceptTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", sampleRate=" << testCase.sampleRate << "}";
    }

    /**
     * @brief Four accept cases covering both supported channel layouts and both inclusive
     *        sample-rate boundaries: mono / stereo mid-range, mono at min boundary, mono at
     *        max boundary. A regression that flipped the channel branch or shifted a boundary
     *        by one Hz trips exactly the affected case.
     */
    std::vector<ValidateAudioFormatAcceptTestCase> makeValidateAudioFormatAcceptTestCases() {
        return {
            ValidateAudioFormatAcceptTestCase{.name = "MonoBroadcast", .channels = 1, .sampleRate = kBroadcastRateHz},
            ValidateAudioFormatAcceptTestCase{.name = "StereoCdAudio", .channels = 2, .sampleRate = kCdAudioRateHz},
            ValidateAudioFormatAcceptTestCase{
                .name = "MonoAtMinBoundary", .channels = 1, .sampleRate = kMinSampleRateHz},
            ValidateAudioFormatAcceptTestCase{
                .name = "MonoAtMaxBoundary", .channels = 1, .sampleRate = kMaxSampleRateHz},
        };
    }
}  // namespace

class ValidateAudioFormatAcceptTest
    : public CapturedStreamsMixin<::testing::TestWithParam<ValidateAudioFormatAcceptTestCase>> {};

/**
 * @brief Accepted format returns true and emits no stderr diagnostic.
 *
 * The stderr-empty check pins down the silent-success half of the contract: a regression
 * that returned true while still emitting a warning would slip past a boolean-only check.
 */
TEST_P(ValidateAudioFormatAcceptTest, AcceptsAndStaysSilent) {
    const auto& testCase{GetParam()};

    const bool accepted{rpitx::audio::validateAudioFormat(
        rpitx::audio::AudioFormat{
            .channels   = testCase.channels,
            .sampleRate = testCase.sampleRate,
        },
        kMinSampleRateHz,
        kMaxSampleRateHz)};

    EXPECT_TRUE(accepted);
    EXPECT_TRUE(capturedStderr().empty());
}

INSTANTIATE_TEST_SUITE_P(InRange, ValidateAudioFormatAcceptTest,
                         ::testing::ValuesIn(makeValidateAudioFormatAcceptTestCases()),
                         [](const ::testing::TestParamInfo<ValidateAudioFormatAcceptTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidateAudioFormatRejectTestCase {
        std::string_view name;
        int channels{};
        int sampleRate{};
        std::string_view diagnosticSubstring;
    };

    /**
     * @brief Render a ValidateAudioFormatRejectTestCase as its name plus the (channels,
     *        sampleRate) pair for gtest listings and failure messages.
     */
    void PrintTo(const ValidateAudioFormatRejectTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", sampleRate=" << testCase.sampleRate << "}";
    }

    /**
     * @brief Two cases per rejection branch in the SUT: the channel branch with zero and five
     *        channels (covering "below 1" and "above 2"), the range branch with one Hz outside
     *        each inclusive boundary. diagnosticSubstring pins the stderr text to its branch,
     *        catching a regression where the wrong branch's message fires.
     */
    std::vector<ValidateAudioFormatRejectTestCase> makeValidateAudioFormatRejectTestCases() {
        return {
            ValidateAudioFormatRejectTestCase{.name                = "ZeroChannels",
                                              .channels            = 0,
                                              .sampleRate          = kBroadcastRateHz,
                                              .diagnosticSubstring = "mono or stereo"},
            ValidateAudioFormatRejectTestCase{.name                = "FiveChannels",
                                              .channels            = 5,
                                              .sampleRate          = kBroadcastRateHz,
                                              .diagnosticSubstring = "mono or stereo"},
            ValidateAudioFormatRejectTestCase{.name                = "RateBelowMinimum",
                                              .channels            = 1,
                                              .sampleRate          = kMinSampleRateHz - 1,
                                              .diagnosticSubstring = "outside the supported range"},
            ValidateAudioFormatRejectTestCase{.name                = "RateAboveMaximum",
                                              .channels            = 1,
                                              .sampleRate          = kMaxSampleRateHz + 1,
                                              .diagnosticSubstring = "outside the supported range"},
        };
    }
}  // namespace

class ValidateAudioFormatRejectTest
    : public CapturedStreamsMixin<::testing::TestWithParam<ValidateAudioFormatRejectTestCase>> {};

/**
 * @brief Rejected format returns false and emits the branch-specific stderr diagnostic.
 *
 * The substring check pins the diagnostic to its rejection branch instead of accepting any
 * non-empty stderr; together with the boolean-return assertion this catches both a wrong-branch
 * regression and a silent rejection that forgot the diagnostic entirely.
 */
TEST_P(ValidateAudioFormatRejectTest, RejectsAndEmitsBranchSpecificDiagnostic) {
    const auto& testCase{GetParam()};

    const bool accepted{rpitx::audio::validateAudioFormat(
        rpitx::audio::AudioFormat{
            .channels   = testCase.channels,
            .sampleRate = testCase.sampleRate,
        },
        kMinSampleRateHz,
        kMaxSampleRateHz)};

    EXPECT_FALSE(accepted);
    EXPECT_NE(capturedStderr().find(testCase.diagnosticSubstring), std::string::npos);
}

INSTANTIATE_TEST_SUITE_P(OutOfRange, ValidateAudioFormatRejectTest,
                         ::testing::ValuesIn(makeValidateAudioFormatRejectTestCases()),
                         [](const ::testing::TestParamInfo<ValidateAudioFormatRejectTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidateLoopSupportTestCase {
        std::string_view name;
        bool seekable{};
        bool loopRequested{};
        bool expectedAccepted{};
        std::optional<std::string_view> diagnosticSubstring;  ///< std::nullopt on accept cases.
    };

    /**
     * @brief Render a ValidateLoopSupportTestCase as its name plus the (seekable, loopRequested)
     *        pair for gtest listings and failure messages. std::boolalpha keeps the booleans
     *        readable in failure output ("seekable=false" rather than "seekable=0").
     */
    void PrintTo(const ValidateLoopSupportTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {seekable=" << testCase.seekable
            << ", loopRequested=" << testCase.loopRequested << "}";
    }

    /**
     * @brief Full 2x2 truth table over (seekable x loopRequested). The loop-not-requested
     *        branch short-circuits to accept regardless of seekable; the loop-requested branch
     *        accepts only when seekable. The single rejection corner (loopRequested=true,
     *        seekable=false) emits a "not seekable" diagnostic. The std::nullopt diagnostic on
     *        the three accept cases drives the per-case stderr-empty assertion in the body.
     */
    std::vector<ValidateLoopSupportTestCase> makeValidateLoopSupportTestCases() {
        return {
            ValidateLoopSupportTestCase{.name                = "NoLoopOnNonSeekable",
                                        .seekable            = false,
                                        .loopRequested       = false,
                                        .expectedAccepted    = true,
                                        .diagnosticSubstring = std::nullopt},
            ValidateLoopSupportTestCase{.name                = "NoLoopOnSeekable",
                                        .seekable            = true,
                                        .loopRequested       = false,
                                        .expectedAccepted    = true,
                                        .diagnosticSubstring = std::nullopt},
            ValidateLoopSupportTestCase{.name                = "LoopOnSeekable",
                                        .seekable            = true,
                                        .loopRequested       = true,
                                        .expectedAccepted    = true,
                                        .diagnosticSubstring = std::nullopt},
            ValidateLoopSupportTestCase{.name                = "LoopOnNonSeekable",
                                        .seekable            = false,
                                        .loopRequested       = true,
                                        .expectedAccepted    = false,
                                        .diagnosticSubstring = "not seekable"},
        };
    }
}  // namespace

class ValidateLoopSupportTest : public CapturedStreamsMixin<::testing::TestWithParam<ValidateLoopSupportTestCase>> {};

/**
 * @brief Decision and diagnostic match the per-case truth-table outcome.
 *
 * Sweep over the four (seekable, loopRequested) combinations: three accept silently and the
 * remaining (loopRequested=true, seekable=false) corner rejects with a "not seekable"
 * diagnostic. The accept/reject shape of the stderr check is keyed by whether the case
 * carries an expected diagnosticSubstring, so each case owns its full expected outcome.
 */
TEST_P(ValidateLoopSupportTest, MatchesExpectedOutcome) {
    const auto& testCase{GetParam()};
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(testCase.seekable));

    const bool accepted{rpitx::audio::validateLoopSupport(source, testCase.loopRequested)};

    EXPECT_EQ(accepted, testCase.expectedAccepted);
    if (testCase.diagnosticSubstring.has_value()) {
        EXPECT_NE(capturedStderr().find(testCase.diagnosticSubstring.value()), std::string::npos);
    } else {
        EXPECT_TRUE(capturedStderr().empty());
    }
}

INSTANTIATE_TEST_SUITE_P(TruthTable, ValidateLoopSupportTest, ::testing::ValuesIn(makeValidateLoopSupportTestCases()),
                         [](const ::testing::TestParamInfo<ValidateLoopSupportTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct AudioPipelineCtorRejectionTestCase {
        std::string_view name;
        int sourceChannels{};
        std::size_t targetOutputFrames{};
    };

    /**
     * @brief Render an AudioPipelineCtorRejectionTestCase as its name plus the (sourceChannels,
     *        targetOutputFrames) pair for gtest listings and failure messages.
     */
    void PrintTo(const AudioPipelineCtorRejectionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sourceChannels=" << testCase.sourceChannels
            << ", targetOutputFrames=" << testCase.targetOutputFrames << "}";
    }

    /**
     * @brief One case per rejection branch in the ctor: zero source channels is rejected by
     *        the AudioPipeline ctor's own channel-count check before any rate-converter
     *        construction; zero target output frames propagates std::invalid_argument from
     *        the per-channel AudioRateConverter the pipeline constructs internally. Surfacing
     *        the same exception type from both branches keeps the rejection contract uniform
     *        for the caller.
     */
    std::vector<AudioPipelineCtorRejectionTestCase> makeAudioPipelineCtorRejectionTestCases() {
        return {
            AudioPipelineCtorRejectionTestCase{.name = "ZeroChannels", .sourceChannels = 0, .targetOutputFrames = 1024},
            AudioPipelineCtorRejectionTestCase{
                .name = "ZeroTargetOutputFrames", .sourceChannels = 1, .targetOutputFrames = 0},
        };
    }
}  // namespace

class AudioPipelineCtorTest
    : public CapturedStreamsMixin<::testing::TestWithParam<AudioPipelineCtorRejectionTestCase>> {};

/**
 * @brief Ctor throws std::invalid_argument for any rejected config and emits no stderr diagnostic.
 *
 * The exception type is uniform across the two rejection branches (channel-count check in
 * AudioPipeline::AudioPipeline; targetOutputFrames check in the per-channel
 * AudioRateConverter ctor), so the test does not need to differentiate which branch fired -
 * surfacing std::invalid_argument from any rejected config is the public contract. The
 * stderr-empty check pins the silence half: a future ctor that printed a diagnostic before
 * throwing would slip past a throw-only assertion.
 */
TEST_P(AudioPipelineCtorTest, ThrowsInvalidArgument) {
    const auto& testCase{GetParam()};
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = testCase.sourceChannels,
            .sampleRate = kBroadcastRateHz,
        }));

    EXPECT_THROW(rpitx::audio::AudioPipeline(source,
                                             rpitx::audio::AudioPipelineConfig{
                                                 .loop               = false,
                                                 .targetSampleRate   = kBroadcastRateHz,
                                                 .targetOutputFrames = testCase.targetOutputFrames,
                                                 .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                             }),
                 std::invalid_argument);
    EXPECT_TRUE(capturedStderr().empty());
}

INSTANTIATE_TEST_SUITE_P(RejectedConfig, AudioPipelineCtorTest,
                         ::testing::ValuesIn(makeAudioPipelineCtorRejectionTestCases()),
                         [](const ::testing::TestParamInfo<AudioPipelineCtorRejectionTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Ctor pulls source.format() exactly once and never touches read() / rewind() / error() /
 *        seekable() / description().
 *
 * Pins the construction-path interaction contract: AudioPipeline must materialize its geometry
 * from the format snapshot alone. A regression that probed seekable() up-front (e.g. moving
 * validateLoopSupport into the ctor) or pre-pulled samples for warmup would trip the StrictMock.
 */
TEST(AudioPipelineCtorInteractionTest, CtorTouchesOnlyFormatOnce) {
    ::testing::StrictMock<MockAudioSource> source;
    EXPECT_CALL(source, format())
        .WillOnce(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));

    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });
}

namespace {
    struct OutputGeometryTestCase {
        std::string_view name;
        int sourceChannels{};
        rpitx::audio::AudioChannelMode channelMode{};
        std::size_t targetOutputFrames{};
        int expectedOutputChannels{};
        std::size_t expectedOutputSamplesPerBlock{};
    };

    /**
     * @brief Render an OutputGeometryTestCase as its name plus the (sourceChannels, channelMode,
     *        targetOutputFrames) triple for gtest listings.
     */
    void PrintTo(const OutputGeometryTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sourceChannels=" << testCase.sourceChannels
            << ", channelMode=" << (testCase.channelMode == rpitx::audio::AudioChannelMode::Mono ? "Mono" : "Preserve")
            << ", targetOutputFrames=" << testCase.targetOutputFrames << "}";
    }

    /**
     * @brief Three cases covering the distinct output-geometry shapes the pipeline can produce:
     *        downmix path (stereo source through Mono mode collapses to one channel), multichannel
     *        passthrough (stereo source through Preserve mode keeps both channels), single-channel
     *        passthrough (mono source through Preserve mode is trivial). The fourth (mono source,
     *        Mono mode) combination is omitted because it yields the same output geometry as
     *        (mono source, Preserve mode) and would not exercise a distinct branch.
     *        expectedOutputSamplesPerBlock is outputChannels * targetOutputFrames - listing the
     *        derived value explicitly lets the test catch a regression in either factor or in
     *        the multiplication.
     */
    std::vector<OutputGeometryTestCase> makeOutputGeometryTestCases() {
        return {
            OutputGeometryTestCase{.name                          = "StereoSourceMono",
                                   .sourceChannels                = 2,
                                   .channelMode                   = rpitx::audio::AudioChannelMode::Mono,
                                   .targetOutputFrames            = 512,
                                   .expectedOutputChannels        = 1,
                                   .expectedOutputSamplesPerBlock = 512},
            OutputGeometryTestCase{.name                          = "StereoSourcePreserve",
                                   .sourceChannels                = 2,
                                   .channelMode                   = rpitx::audio::AudioChannelMode::Preserve,
                                   .targetOutputFrames            = 256,
                                   .expectedOutputChannels        = 2,
                                   .expectedOutputSamplesPerBlock = 512},
            OutputGeometryTestCase{.name                          = "MonoSourcePreserve",
                                   .sourceChannels                = 1,
                                   .channelMode                   = rpitx::audio::AudioChannelMode::Preserve,
                                   .targetOutputFrames            = 256,
                                   .expectedOutputChannels        = 1,
                                   .expectedOutputSamplesPerBlock = 256},
        };
    }
}  // namespace

class AudioPipelineOutputGeometryTest : public CapturedStreamsMixin<::testing::TestWithParam<OutputGeometryTestCase>> {
};

/**
 * @brief Output dimensions follow channelMode and targetOutputFrames, and construction stays silent on stderr.
 *
 * Mono mode collapses any source-channel count to 1; Preserve mode passes the source-channel
 * count through. outputSamplesPerBlock() multiplies frames by the resulting channel count -
 * checking that derived value alongside the two primary getters catches a regression in
 * either factor or the multiplication itself. The stderr-empty check pins the
 * construction-path silence: a ctor or getter that leaked a warning would slip past the
 * value checks.
 */
TEST_P(AudioPipelineOutputGeometryTest, ReportsExpectedOutputDimensions) {
    const auto& testCase{GetParam()};
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = testCase.sourceChannels,
            .sampleRate = kBroadcastRateHz,
        }));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = testCase.targetOutputFrames,
                                             .channelMode        = testCase.channelMode,
                                         });

    EXPECT_EQ(pipeline.outputChannels(), testCase.expectedOutputChannels);
    EXPECT_EQ(pipeline.outputFrames(), testCase.targetOutputFrames);
    EXPECT_EQ(pipeline.outputSamplesPerBlock(), testCase.expectedOutputSamplesPerBlock);
    EXPECT_TRUE(capturedStderr().empty());
}

INSTANTIATE_TEST_SUITE_P(ChannelModeMatrix, AudioPipelineOutputGeometryTest,
                         ::testing::ValuesIn(makeOutputGeometryTestCases()),
                         [](const ::testing::TestParamInfo<OutputGeometryTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief read() throws std::invalid_argument when the destination size is not outputSamplesPerBlock().
 *
 * The output buffer must exactly match the geometry declared by the ctor. The two EXPECT_THROW
 * calls probe the `!=` check from both sides - one sample undersize and one sample oversize -
 * which catches an off-by-one regression that a single far-from-boundary check (e.g. size=64
 * against expected 1024) would let slip through.
 */
TEST(AudioPipelineReadTest, ThrowsOnMismatchedOutputBlockSize) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });
    std::vector<float> undersizedOutputBlock(pipeline.outputSamplesPerBlock() - 1, 0.0F);
    std::vector<float> oversizedOutputBlock(pipeline.outputSamplesPerBlock() + 1, 0.0F);

    EXPECT_THROW(
        { [[maybe_unused]] const rpitx::audio::AudioPipelineStatus status{pipeline.read(undersizedOutputBlock)}; },
        std::invalid_argument);
    EXPECT_THROW(
        { [[maybe_unused]] const rpitx::audio::AudioPipelineStatus status{pipeline.read(oversizedOutputBlock)}; },
        std::invalid_argument);
}

/**
 * @brief read() throws std::logic_error when the source returns a partial-frame sample count.
 *
 * AudioBlockReader treats a non-multiple-of-channels positive return as a backend invariant
 * violation rather than a soft EOF, surfacing it as std::logic_error so the failure cannot be
 * misread as a clean end-of-stream. The mock is the only way to exercise this path - no real
 * source produces a misaligned return in practice. Stereo with a return of 3 (3 % 2 != 0) is
 * the smallest input that trips the check.
 */
TEST(AudioPipelineReadTest, ThrowsLogicErrorOnPartialFrameFromSource) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 2,
            .sampleRate = kBroadcastRateHz,
        }));
    constexpr std::size_t kPartialFrameSamplesRead{3};
    ON_CALL(source, read(::testing::_)).WillByDefault(::testing::Return(kPartialFrameSamplesRead));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                         });
    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_THROW(
        { [[maybe_unused]] const rpitx::audio::AudioPipelineStatus status{pipeline.read(outputBlock)}; },
        std::logic_error);
}

/**
 * @brief Mono passthrough reproduces the input sample-by-sample bit-exactly.
 *
 * Equal source/target rate with a mono source collapses the data path to four std::copy
 * hops (libsoxr is not even instantiated) - no arithmetic touches the sample values, so
 * gtest's 4-ULP float precision is the right strictness; any larger drift signals a
 * non-passthrough code path leaking into the equal-rate mono case. kSourceFrames is a
 * multiple of targetOutputFrames so the inner loop indexes referenceSamples in-bounds
 * through every Ok block.
 */
TEST(AudioPipelineReadTest, MonoPassthroughReproducesInput) {
    constexpr std::size_t kSourceFrames{4096};
    std::vector<float> samples(kSourceFrames);
    for (std::size_t frame{0}; frame < kSourceFrames; ++frame) {
        samples[frame] = static_cast<float>(frame) / static_cast<float>(kSourceFrames) * 0.5F;
    }
    const auto referenceSamples{samples};
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 99.0F);
    std::size_t comparedSampleCount{0};
    while (true) {
        const auto status{pipeline.read(outputBlock)};
        if (status == rpitx::audio::AudioPipelineStatus::End) {
            break;
        }
        ASSERT_EQ(status, rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t sampleIdx{0}; sampleIdx < outputBlock.size(); ++sampleIdx, ++comparedSampleCount) {
            EXPECT_FLOAT_EQ(outputBlock[sampleIdx], referenceSamples[comparedSampleCount])
                << "Mismatch at sample " << comparedSampleCount;
        }
    }
    EXPECT_EQ(comparedSampleCount, referenceSamples.size());
}

/**
 * @brief Stereo source through Mono mode averages L and R to the arithmetic mean of the channel levels.
 *
 * Every source frame is filled with (L=1.0, R=0.5), so a correct arithmetic-mean downmix
 * produces 0.75 for every output sample. The asymmetric levels are deliberate: a regression
 * that returned only the first channel (1.0) or only the second (0.5) trips the EXPECT_NEAR,
 * and so does a sum-without-scaling bug (1.5) or a sign-flip on the average (-0.75). A
 * symmetric (L=+1, R=-1) fixture would average to zero and let sum-without-scaling and
 * sign-flip regressions slip through silently.
 */
TEST(AudioPipelineReadTest, StereoMonoModeAveragesChannels) {
    constexpr std::size_t kSourceFrames{2048};
    std::vector<float> samples(kSourceFrames * 2);
    for (std::size_t frame{0}; frame < kSourceFrames; ++frame) {
        samples[(frame * 2) + 0] = 1.0F;
        samples[(frame * 2) + 1] = 0.5F;
    }
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 2,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 99.0F);
    const auto status{pipeline.read(outputBlock)};

    ASSERT_EQ(status, rpitx::audio::AudioPipelineStatus::Ok);
    for (float sample: outputBlock) {
        EXPECT_NEAR(sample, 0.75F, 1e-5F);
    }
}

/**
 * @brief Stereo source through Preserve mode passes each channel through independently.
 *
 * Every source frame is filled with (L=0.25, R=-0.5); Preserve mode must leave both
 * components untouched on the output. A regression that downmixed despite Preserve mode
 * would average the two to -0.125 and trip the EXPECT_NEAR on both interleaved slots.
 */
TEST(AudioPipelineReadTest, StereoPreserveModePropagatesIndependentChannels) {
    constexpr std::size_t kSourceFrames{2048};
    std::vector<float> samples(kSourceFrames * 2);
    for (std::size_t frame{0}; frame < kSourceFrames; ++frame) {
        samples[(frame * 2) + 0] = 0.25F;
        samples[(frame * 2) + 1] = -0.5F;
    }
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 2,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 99.0F);
    const auto status{pipeline.read(outputBlock)};

    ASSERT_EQ(status, rpitx::audio::AudioPipelineStatus::Ok);
    for (std::size_t sampleIdx{0}; sampleIdx + 1 < outputBlock.size(); sampleIdx += 2) {
        EXPECT_NEAR(outputBlock[sampleIdx + 0], 0.25F, 1e-5F);
        EXPECT_NEAR(outputBlock[sampleIdx + 1], -0.5F, 1e-5F);
    }
}

/**
 * @brief read() returns Error when the source's first call returns zero samples with error()=true.
 *
 * Distinguishes a fatal I/O failure from a clean EOF on the same zero-sample return - the
 * pipeline must report Error, not End. The orthogonal positive-then-error branch is covered
 * by ReportsErrorWhenSourceErrorsAfterPositiveRead.
 */
TEST(AudioPipelineReadTest, ReportsErrorWhenSourceErrorFlagIsSet) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    ON_CALL(source, read(::testing::_)).WillByDefault(::testing::Return(0));
    ON_CALL(source, error()).WillByDefault(::testing::Return(true));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Error);
}

/**
 * @brief read() returns Error when the source surfaces error()=true on the same call that
 *        returned a positive partial sample count.
 *
 * AudioSource's contract (audio_source.h) permits a backend to report a fatal failure after
 * a positive short read. ReportsErrorWhenSourceErrorFlagIsSet covers the orthogonal
 * zero-sample-then-error branch; this one covers the positive-then-error variant.
 */
TEST(AudioPipelineReadTest, ReportsErrorWhenSourceErrorsAfterPositiveRead) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    constexpr std::size_t kPositiveSamplesRead{64};
    ON_CALL(source, read(::testing::_)).WillByDefault(::testing::Return(kPositiveSamplesRead));
    ON_CALL(source, error()).WillByDefault(::testing::Return(true));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Error);
}

/**
 * @brief Non-loop pipeline on an empty source returns End on the first read and stays at End thereafter.
 *
 * The first EXPECT pins down the empty short-circuit: no silence block or Ok with garbage on
 * a missing-input source. The second pins down the latched-End invariant: the drained flag
 * stays set and subsequent reads continue returning End instead of attempting to restart.
 */
TEST(AudioPipelineReadTest, NonLoopOnEmptySourceReturnsEndAndStays) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    ON_CALL(source, read(::testing::_)).WillByDefault(::testing::Return(0));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::End);
    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::End);
}

/**
 * @brief Loop mode replays content from a seekable source across multiple blocks without ever reporting End.
 *
 * Source content is intentionally shorter than a single output block (600 frames vs 1024
 * samples per call) so every read() requires at least one rewind to fill the block,
 * exercising the loop boundary path multiple times across the five iterations.
 */
TEST(AudioPipelineReadTest, LoopModeReplaysContent) {
    constexpr std::size_t kSourceFrames{600};
    constexpr std::size_t kIterations{5};
    std::vector<float> samples(kSourceFrames, 0.5F);
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    for (std::size_t blockIdx{0}; blockIdx < kIterations; ++blockIdx) {
        EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
    }
}

/**
 * @brief Loop mode without the crossfade replays the source sample for sample.
 *
 * A ramp of 100 frames is read in blocks of 64, so the seams fall inside the blocks. Every output
 * sample must be the source sample at its position modulo 100: the crossfade would blend the 32 frames
 * in front of a seam with the first 32 of the source and go on behind them, a loop 32 frames short.
 */
TEST(AudioPipelineReadTest, LoopModeWithoutCrossfadeRepeatsTheSourceExactly) {
    constexpr std::size_t sourceFrames{100};
    constexpr std::size_t blockFrames{64};
    constexpr std::size_t iterations{5};
    std::vector<float> samples(sourceFrames);
    for (std::size_t frame{0}; frame < sourceFrames; ++frame) {
        samples[frame] = static_cast<float>(frame) / static_cast<float>(sourceFrames);
    }
    const std::vector<float> referenceSamples{samples};
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = blockFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                             .loopCrossfade      = false,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    for (std::size_t blockIdx{0}; blockIdx < iterations; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t i{0}; i < blockFrames; ++i) {
            EXPECT_EQ(outputBlock[i], referenceSamples[((blockIdx * blockFrames) + i) % sourceFrames])
                << "block " << blockIdx << ", sample " << i;
        }
    }
}

namespace {
    struct ShortLoopTestCase {
        std::string_view name;
        int channels{};
        std::size_t sourceFrames{};
    };

    /**
     * @brief Render a ShortLoopTestCase as its name plus the (channels, sourceFrames) pair for gtest listings and
     *        failure messages.
     */
    void PrintTo(const ShortLoopTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", sourceFrames=" << testCase.sourceFrames << "}";
    }

    /**
     * @brief Sources not longer than the crossfade of 32 frames: the shortest one the crossfade would blend, one in
     *        between, one as long as the crossfade, and a stereo one with more samples than the crossfade has frames.
     */
    std::vector<ShortLoopTestCase> makeShortLoopTestCases() {
        return {
            ShortLoopTestCase{.name = "TwoFrames", .channels = 1, .sourceFrames = 2},
            ShortLoopTestCase{.name = "SixteenFrames", .channels = 1, .sourceFrames = 16},
            ShortLoopTestCase{.name = "AsLongAsTheCrossfade", .channels = 1, .sourceFrames = 32},
            ShortLoopTestCase{.name = "StereoTwentyFrames", .channels = 2, .sourceFrames = 20},
        };
    }
}  // namespace

class AudioPipelineShortLoopTest : public ::testing::TestWithParam<ShortLoopTestCase> {};

/**
 * @brief A looped source not longer than the crossfade repeats sample for sample, without a crossfade.
 *
 * The crossfade at a seam blends up to 32 frames with as many frames read again from the start of the source:
 * for a source of 32 frames or fewer that is the whole source, so the block would never fill. Each source is a
 * ramp of distinct values, read in blocks of 64 frames, so that seams fall inside the blocks as well as on their
 * boundaries: every output sample must be the source sample at its position modulo the length of the source. The
 * source is read through a mock that throws once it is read more often than ENDLESS_LOOP_READS times, three times
 * what the five blocks need at most, so an endless loop fails the test at once.
 */
TEST_P(AudioPipelineShortLoopTest, RepeatsTheSourceWithoutCrossfade) {
    const auto& testCase{GetParam()};
    constexpr std::size_t blockFrames{64};
    constexpr std::size_t iterations{5};
    const rpitx::audio::AudioFormat sourceFormat{.channels = testCase.channels, .sampleRate = kBroadcastRateHz};
    std::vector<float> samples(testCase.sourceFrames * static_cast<std::size_t>(testCase.channels));
    for (std::size_t i{0}; i < samples.size(); ++i) {
        samples[i] = static_cast<float>(i + 1) / static_cast<float>(samples.size());
    }
    const std::vector<float> referenceSamples{samples};
    FakeAudioSource fakeSource{sourceFormat, std::move(samples), true};
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format()).WillByDefault(::testing::Return(sourceFormat));
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(true));
    ON_CALL(source, rewind()).WillByDefault([&fakeSource] { return fakeSource.rewind(); });
    std::size_t sourceReads{0};
    ON_CALL(source, read(::testing::_)).WillByDefault([&fakeSource, &sourceReads](std::span<float> dst) {
        if (++sourceReads > ENDLESS_LOOP_READS) {
            throw std::runtime_error{"the pipeline reads the looped source without end"};
        }
        return fakeSource.read(dst);
    });
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = blockFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    for (std::size_t blockIdx{0}; blockIdx < iterations; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t i{0}; i < outputBlock.size(); ++i) {
            EXPECT_EQ(outputBlock[i], referenceSamples[((blockIdx * outputBlock.size()) + i) % referenceSamples.size()])
                << "block " << blockIdx << ", sample " << i;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(SourceLengths, AudioPipelineShortLoopTest, ::testing::ValuesIn(makeShortLoopTestCases()),
                         [](const ::testing::TestParamInfo<ShortLoopTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A looped source that has become shorter than the crossfade goes on without a crossfade and within the block.
 *
 * The source holds 127 frames, read in blocks of 64, so its end falls one frame before the end of the second
 * block; once rewound it holds 31 frames, fewer than the 32 that the crossfade of that seam reads again from its
 * start. The block has room for one frame more: the pipeline must deliver the first pass and then the shorter one
 * sample for sample, as a source of 31 frames loops, and an AddressSanitizer build fails the test on a write behind
 * the block. A mock serves the two ramps, the shorter one from the first rewind on, and throws once it is read
 * more often than ENDLESS_LOOP_READS times.
 */
TEST(AudioPipelineReadTest, LoopsASourceThatShrankBelowTheCrossfadeWithoutIt) {
    constexpr std::size_t longFrames{127};
    constexpr std::size_t shortFrames{31};
    constexpr std::size_t blockFrames{64};
    constexpr std::size_t iterations{6};
    const rpitx::audio::AudioFormat sourceFormat{.channels = 1, .sampleRate = kBroadcastRateHz};
    std::vector<float> longSamples(longFrames);
    for (std::size_t i{0}; i < longFrames; ++i) {
        longSamples[i] = static_cast<float>(i + 1) / static_cast<float>(longFrames);
    }
    std::vector<float> shortSamples(shortFrames);
    for (std::size_t i{0}; i < shortFrames; ++i) {
        shortSamples[i] = -static_cast<float>(i + 1) / static_cast<float>(shortFrames);
    }
    std::vector<float> expectedSamples{longSamples};
    while (expectedSamples.size() < iterations * blockFrames) {
        expectedSamples.insert(expectedSamples.end(), shortSamples.begin(), shortSamples.end());
    }
    FakeAudioSource longSource{sourceFormat, std::move(longSamples), true};
    FakeAudioSource shortSource{sourceFormat, std::move(shortSamples), true};
    FakeAudioSource* currentSource{&longSource};
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format()).WillByDefault(::testing::Return(sourceFormat));
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(true));
    ON_CALL(source, rewind()).WillByDefault([&currentSource, &shortSource] {
        currentSource = &shortSource;
        return shortSource.rewind();
    });
    std::size_t sourceReads{0};
    ON_CALL(source, read(::testing::_)).WillByDefault([&currentSource, &sourceReads](std::span<float> dst) {
        if (++sourceReads > ENDLESS_LOOP_READS) {
            throw std::runtime_error{"the pipeline reads the looped source without end"};
        }
        return currentSource->read(dst);
    });
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = blockFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    for (std::size_t blockIdx{0}; blockIdx < iterations; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t i{0}; i < blockFrames; ++i) {
            EXPECT_EQ(outputBlock[i], expectedSamples[(blockIdx * blockFrames) + i])
                << "block " << blockIdx << ", sample " << i;
        }
    }
}

namespace {
    struct ClampTestCase {
        std::string_view name;
        bool clampToFullScale{};
        std::vector<float> expectedSamples;
    };

    /**
     * @brief Render a ClampTestCase as its name and the clamp setting for gtest listings and failure messages.
     */
    void PrintTo(const ClampTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {clampToFullScale=" << testCase.clampToFullScale << "}";
    }

    /**
     * @brief Samples of the over-range source: beyond full scale to either side, and inside it.
     */
    constexpr std::array<float, 4> OVER_RANGE_SOURCE_SAMPLES{2.5F, -3.0F, 0.5F, -0.25F};

    /**
     * @brief The over-range source as a clamping and as a non-clamping pipeline delivers it.
     */
    std::vector<ClampTestCase> makeClampTestCases() {
        return {
            ClampTestCase{.name = "Clamped", .clampToFullScale = true, .expectedSamples = {1.0F, -1.0F, 0.5F, -0.25F}},
            ClampTestCase{
                .name = "Unclamped", .clampToFullScale = false, .expectedSamples = {2.5F, -3.0F, 0.5F, -0.25F}},
        };
    }
}  // namespace

class AudioPipelineClampTest : public ::testing::TestWithParam<ClampTestCase> {};

/**
 * @brief Samples beyond full scale are clamped to it unless the pipeline is configured to keep them.
 *
 * Source and target share their rate, so the samples pass the converter unchanged: clamped, 2.5 and -3
 * arrive as 1 and -1, unclamped as read; the samples inside the range are left alone in both.
 */
TEST_P(AudioPipelineClampTest, ClampsTheSourceToFullScaleOnlyWhenAsked) {
    const auto& testCase{GetParam()};
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::vector<float>(OVER_RANGE_SOURCE_SAMPLES.begin(), OVER_RANGE_SOURCE_SAMPLES.end()),
                           false};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = OVER_RANGE_SOURCE_SAMPLES.size(),
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                             .clampToFullScale   = testCase.clampToFullScale,
                                         });
    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 7.0F);

    ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);

    EXPECT_EQ(outputBlock, testCase.expectedSamples);
}

INSTANTIATE_TEST_SUITE_P(ClampSettings, AudioPipelineClampTest, ::testing::ValuesIn(makeClampTestCases()),
                         [](const ::testing::TestParamInfo<ClampTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The crossfade at a loop seam blends clamped samples as well.
 *
 * Every sample of the source lies beyond full scale. The seam falls inside a block, so the crossfade reads the
 * head of the source a second time; a clamp of the first read alone would blend 2.5 and -3 into the seam and
 * take the block beyond full scale.
 */
TEST(AudioPipelineReadTest, LoopSeamOfAClampedSourceStaysWithinFullScale) {
    constexpr std::size_t sourceFrames{100};
    constexpr std::size_t blockFrames{64};
    constexpr std::size_t iterations{5};
    std::vector<float> samples(sourceFrames);
    for (std::size_t frame{0}; frame < sourceFrames; ++frame) {
        samples[frame] = frame % 2 == 0 ? 2.5F : -3.0F;
    }
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = blockFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    for (std::size_t blockIdx{0}; blockIdx < iterations; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t i{0}; i < blockFrames; ++i) {
            EXPECT_LE(std::abs(outputBlock[i]), 1.0F) << "block " << blockIdx << ", sample " << i;
        }
    }
}

/**
 * @brief Loop mode invokes source.rewind() at least once when the source drains mid-block.
 *
 * LoopModeReplaysContent already pins the state-side outcome (Ok across iterations); this test
 * pins the interaction-side: the SUT must actually drive rewind() on the source. The test
 * deliberately does not assert on the returned status - the rewind expectation is the
 * verifiable contract here, and pinning the status would duplicate LoopModeReplaysContent.
 */
TEST(AudioPipelineReadTest, LoopModeInvokesRewindWhenSourceDrains) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(true));
    constexpr std::size_t kInitialPartialReadSamples{100};
    EXPECT_CALL(source, read(::testing::_))
        .WillOnce(::testing::Return(kInitialPartialReadSamples))
        .WillRepeatedly(::testing::Return(0));
    EXPECT_CALL(source, rewind()).Times(::testing::AtLeast(1)).WillRepeatedly(::testing::Return(true));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    [[maybe_unused]] const auto status{pipeline.read(outputBlock)};
}

/**
 * @brief Loop mode on an empty seekable source reports End instead of livelocking on empty replays.
 *
 * Rewinding an empty source produces another empty read on every iteration - the SUT must
 * detect "no progress after rewind" and convert it to End rather than spinning forever
 * pulling zero samples through an unending sequence of rewinds. The AtMost ceilings turn
 * a livelock regression into a loud EXPECT_CALL failure instead of a ctest timeout.
 */
TEST(AudioPipelineReadTest, LoopModeReportsEndOnEmptySource) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(true));
    constexpr int kLivelockCallCeiling{8};
    EXPECT_CALL(source, read(::testing::_))
        .Times(::testing::AtMost(kLivelockCallCeiling))
        .WillRepeatedly(::testing::Return(0));
    EXPECT_CALL(source, rewind())
        .Times(::testing::AtMost(kLivelockCallCeiling))
        .WillRepeatedly(::testing::Return(true));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::End);
}

/**
 * @brief Loop mode reports Error when source.rewind() fails on the boundary.
 *
 * Distinct from LoopModeReportsEndOnEmptySource (rewind()=true followed by empty source).
 * Here rewind() returns false on the first EOF - the SUT must surface this as Error rather
 * than swallow the failure and fall through to End.
 */
TEST(AudioPipelineReadTest, ReportsErrorWhenLoopRewindFails) {
    ::testing::NiceMock<MockAudioSource> source;
    ON_CALL(source, format())
        .WillByDefault(::testing::Return(rpitx::audio::AudioFormat{
            .channels   = 1,
            .sampleRate = kBroadcastRateHz,
        }));
    ON_CALL(source, seekable()).WillByDefault(::testing::Return(true));
    ON_CALL(source, read(::testing::_)).WillByDefault(::testing::Return(0));
    ON_CALL(source, rewind()).WillByDefault(::testing::Return(false));
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);

    EXPECT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Error);
}

/**
 * @brief Passthrough emits exactly the source frame count.
 *
 * Equal source/target rate routes AudioRateConverter to its passthrough fast path - no
 * libsoxr, no drain padding. With kSourceFrames a multiple of targetOutputFrames
 * block-rounding adds nothing either, pinning the total to kSourceFrames bit-for-bit -
 * a regression that spuriously built soxr on an equal-rate config trips the EXPECT_EQ that
 * AudioPipelineResampleSweepTest's 10% tolerance would mask.
 */
TEST(AudioPipelineReadTest, PassthroughEmitsExactSourceFrameCount) {
    constexpr std::size_t kSourceFrames{16'384};
    constexpr std::size_t kTargetOutputFrames{1'024};
    std::vector<float> samples(kSourceFrames, 0.5F);
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kBroadcastRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = kTargetOutputFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    std::size_t totalSamples{0};
    while (true) {
        const auto status{pipeline.read(outputBlock)};
        if (status == rpitx::audio::AudioPipelineStatus::End) {
            break;
        }
        ASSERT_EQ(status, rpitx::audio::AudioPipelineStatus::Ok);
        totalSamples += outputBlock.size();
    }

    EXPECT_EQ(totalSamples, kSourceFrames);
}

/**
 * @brief Resampling returns both stereo channels without silence, from the first frame on and in step.
 *
 * The source carries the offset tone on the left channel and its mirror image on the right one,
 * so neither channel ever comes near zero and a zero in the output can only be padding. 40
 * blocks at 44.1 -> 48 kHz span the first 0.85 s, in which a pipeline that pads the blocks
 * libsoxr leaves short inserts silence more than ten times. The source is longer than that, so
 * the end-of-stream padding stays out of the picture.
 *
 * The first frame has to be signal already: a pipeline that hands out a block while its
 * converters still ask for input - instead of feeding them - returns the untouched block
 * buffer, i.e. silence. The right channel has to be the exact negation of the left one in every frame:
 * the converters run the same arithmetic on negated input, so any frame that breaks the mirror
 * image means one channel got its input a block early or late.
 */
TEST(AudioPipelineReadTest, ResampledStereoCarriesNoSilenceFromFirstFrame) {
    constexpr std::size_t kSourceFrames{44'100};
    constexpr std::size_t kTargetOutputFrames{1'024};
    constexpr std::size_t kBlocks{40};
    const std::vector<float> tone{makeOffsetTone(kCdAudioRateHz, kSourceFrames)};
    std::vector<float> samples;
    samples.reserve(2 * kSourceFrames);
    for (const float toneSample: tone) {
        samples.push_back(toneSample);
        samples.push_back(-toneSample);
    }
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 2,
                               .sampleRate = kCdAudioRateHz,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = kTargetOutputFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    std::vector<float> leftSignal;
    std::vector<float> rightSignal;
    for (std::size_t blockIdx{0}; blockIdx < kBlocks; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        for (std::size_t frame{0}; frame < kTargetOutputFrames; ++frame) {
            leftSignal.push_back(outputBlock[2 * frame]);
            rightSignal.push_back(outputBlock[(2 * frame) + 1]);
        }
    }

    std::size_t framesOutOfStep{0};
    for (std::size_t frame{0}; frame < leftSignal.size(); ++frame) {
        if (leftSignal[frame] != -rightSignal[frame]) {
            ++framesOutOfStep;
        }
    }

    EXPECT_NE(leftSignal.front(), 0.0F);
    EXPECT_NE(rightSignal.front(), 0.0F);
    EXPECT_EQ(countSilenceInsideSignal(leftSignal), 0U);
    EXPECT_EQ(countSilenceInsideSignal(rightSignal), 0U);
    EXPECT_EQ(framesOutOfStep, 0U);
}

/**
 * @brief Looping a file that ends on an input block boundary keeps delivering the tone seamlessly.
 *
 * 512 frames of the tone at 8 kHz are 64 whole periods and, at 8 -> 48 kHz with 1024-frame
 * blocks, exactly three input blocks: every loop iteration ends on a block boundary, the seam
 * gets no crossfade, and the converters see one endless periodic tone. Each of the 200 reads
 * (4.3 s, about 65 iterations) has to deliver a block, and after the start transient every
 * sample has to match the tone. A pipeline that empties its converters at the boundary either
 * never completes a block again - the input-block limit turns that into a logic_error instead
 * of a hang - or cuts the end of the file out of every iteration, which shifts the tone's phase.
 */
TEST(AudioPipelineReadTest, LoopedBlockAlignedSourceKeepsDeliveringTheTone) {
    constexpr int kVoiceRateHz{8'000};
    constexpr std::size_t kSourceFrames{512};
    constexpr std::size_t kTargetOutputFrames{1'024};
    constexpr std::size_t kBlocks{200};
    constexpr std::size_t kSkipFrames{2'400};  // 50 ms at 48 kHz
    constexpr float kToneTolerance{1e-3F};
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = kVoiceRateHz,
                           },
                           makeOffsetTone(kVoiceRateHz, kSourceFrames),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = true,
                                             .targetSampleRate   = kBroadcastRateHz,
                                             .targetOutputFrames = kTargetOutputFrames,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    std::vector<float> convertedSignal;
    for (std::size_t blockIdx{0}; blockIdx < kBlocks; ++blockIdx) {
        ASSERT_EQ(pipeline.read(outputBlock), rpitx::audio::AudioPipelineStatus::Ok);
        convertedSignal.insert(convertedSignal.end(), outputBlock.begin(), outputBlock.end());
    }

    EXPECT_EQ(countSamplesOffTone(convertedSignal, kBroadcastRateHz, kSkipFrames, kToneTolerance), 0U);
}

namespace {
    struct ResampleTestCase {
        std::string_view name;
        int sourceRate{};
        int targetRate{};
    };

    /**
     * @brief Render a ResampleTestCase as its name plus the (sourceRate -> targetRate) pair
     *        for gtest listings.
     */
    void PrintTo(const ResampleTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {" << testCase.sourceRate << " -> " << testCase.targetRate << "}";
    }

    /**
     * @brief Three rate-converting regimes the pipeline must handle: the canonical 44.1 /
     *        48 kHz upsample, its symmetric downsample, and a large upsample into the
     *        project's broadcast ceiling. Same canonical pairing as the SoxrResampler and
     *        AudioRateConverter test suites. The same-rate passthrough configuration is
     *        covered exact-match by PassthroughEmitsExactSourceFrameCount instead - libsoxr is
     *        never instantiated on that path, so the 10% drain budget carried by the
     *        sweep below would be meaninglessly generous there.
     */
    std::vector<ResampleTestCase> makeResampleTestCases() {
        return {
            ResampleTestCase{.name = "Upsample441kTo48k", .sourceRate = kCdAudioRateHz, .targetRate = kBroadcastRateHz},
            ResampleTestCase{
                .name = "Downsample48kTo441k", .sourceRate = kBroadcastRateHz, .targetRate = kCdAudioRateHz},
            ResampleTestCase{
                .name = "LargeUpsample441kTo192k", .sourceRate = kCdAudioRateHz, .targetRate = kMaxSampleRateHz},
        };
    }
}  // namespace

class AudioPipelineResampleSweepTest : public ::testing::TestWithParam<ResampleTestCase> {};

/**
 * @brief Total output sample count is approximately sourceFrames * targetRate / sourceRate.
 *
 * The expected count derives from the rate ratio applied to the source frame budget; the 10%
 * tolerance absorbs the zero padding of the last input block and the drain padding of the
 * last output block (each up to one block). A regression that dropped input mid-stream or
 * emitted runaway blocks would exceed the tolerance and surface on the EXPECT_NEAR.
 */
TEST_P(AudioPipelineResampleSweepTest, EmitsTargetRateBlocksWithoutInputDrop) {
    constexpr std::size_t kSourceFrames{16'384};
    const auto& testCase{GetParam()};
    std::vector<float> samples(kSourceFrames, 0.5F);
    FakeAudioSource source{rpitx::audio::AudioFormat{
                               .channels   = 1,
                               .sampleRate = testCase.sourceRate,
                           },
                           std::move(samples),
                           true};
    rpitx::audio::AudioPipeline pipeline(source,
                                         rpitx::audio::AudioPipelineConfig{
                                             .loop               = false,
                                             .targetSampleRate   = testCase.targetRate,
                                             .targetOutputFrames = 1024,
                                             .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                         });

    std::vector<float> outputBlock(pipeline.outputSamplesPerBlock(), 0.0F);
    std::size_t totalSamples{0};
    while (true) {
        const auto status{pipeline.read(outputBlock)};
        if (status == rpitx::audio::AudioPipelineStatus::End) {
            break;
        }
        ASSERT_EQ(status, rpitx::audio::AudioPipelineStatus::Ok);
        totalSamples += outputBlock.size();
    }
    const double expected{static_cast<double>(kSourceFrames) * testCase.targetRate / testCase.sourceRate};
    EXPECT_NEAR(static_cast<double>(totalSamples), expected, expected * 0.10);
}

INSTANTIATE_TEST_SUITE_P(RatioMatrix, AudioPipelineResampleSweepTest, ::testing::ValuesIn(makeResampleTestCases()),
                         [](const ::testing::TestParamInfo<ResampleTestCase>& info) {
                             return std::string{info.param.name};
                         });
