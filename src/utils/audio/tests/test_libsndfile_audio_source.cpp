/**
 * @file test_libsndfile_audio_source.cpp
 * @brief Unit tests for the libsndfile-backed AudioSource factory.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sndfile.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <ostream>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "captured_streams_mixin.h"
#include "libsndfile_audio_source.h"

namespace {
    /**
     * @brief CD-audio sample rate (44.1 kHz). Paired with stereo on the open-format case.
     */
    constexpr int kCdAudioRateHz{44'100};

    /**
     * @brief Broadcast sample rate (48 kHz). Default for the mono open-format case and
     *        for every read / rewind / dispatcher fixture.
     */
    constexpr int kBroadcastRateHz{48'000};

    /**
     * @brief Default fixture-WAV frame count. 256 frames keeps the on-disk PCM_16 WAV
     *        in the low-kilobyte range (~0.5 KiB mono, ~1 KiB stereo) - cheap enough to
     *        write per test yet large enough to materialize a non-degenerate sample
     *        buffer for both channel layouts.
     */
    constexpr int kDefaultFixtureFrames{256};

    /**
     * @brief Write a WAV fixture (mono or stereo, PCM_16 unless format says otherwise) to a unique temp path.
     *
     * Each call writes a fresh file at `<temp_dir>/rpitx_test_<random>.wav` so parallel
     * ctest workers do not clash on the same path. The sample content is a deterministic
     * linear ramp in [0, 0.5] - low-amplitude, well within libsndfile's PCM_16 -> float
     * range and adjacent-frame-distinct so a rewind comparison can detect any non-zero
     * seek offset.
     *
     * @throws std::runtime_error On sf_open failure or short write.
     */
    [[nodiscard]] std::string writeTempWav(int channels, int sampleRate, int frames,
                                           int format = SF_FORMAT_WAV | SF_FORMAT_PCM_16) {
        SF_INFO info{};
        info.channels   = channels;
        info.samplerate = sampleRate;
        info.format     = format;

        std::random_device randomDevice;
        const auto path{
            (std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()) + ".wav"))
                .string()};

        SNDFILE* handle{sf_open(path.c_str(), SFM_WRITE, &info)};
        if (handle == nullptr) {
            throw std::runtime_error{std::string{"writeTempWav: sf_open failed: "} + sf_strerror(nullptr)};
        }

        const auto frameCount{static_cast<std::size_t>(frames)};
        std::vector<float> samples(frameCount * static_cast<std::size_t>(channels));
        for (std::size_t n{0}; n < frameCount; ++n) {
            const float sample{static_cast<float>(n) / static_cast<float>(frames) * 0.5F};
            for (int c{0}; c < channels; ++c) {
                samples[(n * static_cast<std::size_t>(channels)) + static_cast<std::size_t>(c)] = sample;
            }
        }
        const sf_count_t written{sf_writef_float(handle, samples.data(), frames)};
        sf_close(handle);
        if (written != frames) {
            throw std::runtime_error{"writeTempWav: short write"};
        }
        return path;
    }

    /**
     * @brief RAII guard that removes the file on destruction.
     *
     * Keeps ctest's temp directory clean across hundreds of unit-test runs instead of
     * relying on the operating system's eventual GC of the temp tree.
     */
    struct TempFileGuard {
        std::string path;
        ~TempFileGuard() {
            if (path.empty() == false) {
                std::error_code ec;
                std::filesystem::remove(path, ec);
            }
        }
    };

    /**
     * @brief Write bytes to a unique temp path.
     *
     * @throws std::runtime_error When the file cannot be written.
     */
    [[nodiscard]] std::string writeTempBytes(std::span<const char> bytes) {
        std::random_device randomDevice;
        const auto path{
            (std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()) + ".bin"))
                .string()};
        std::ofstream file{path, std::ios::binary};
        file.write(bytes.data(), std::ssize(bytes));
        file.close();
        if (file.good() == false) {
            throw std::runtime_error{"writeTempBytes: failed to write " + path};
        }
        return path;
    }

    /**
     * @brief Channel count of the raw fixture.
     */
    constexpr int RAW_FIXTURE_CHANNELS{2};

    /**
     * @brief Samples of the raw fixture, four stereo frames: values every raw encoding stores exactly.
     */
    constexpr std::array<float, 8> RAW_FIXTURE_SAMPLES{0.0F, 0.0F, 0.5F, 0.25F, -0.5F, -0.25F, -1.0F, 0.5F};

    /**
     * @brief Write samples to a unique temp path in the given encoding, without a header.
     *
     * @throws std::runtime_error When the file cannot be written.
     */
    [[nodiscard]] std::string writeTempRaw(rpitx::audio::RawSampleFormat sampleFormat,
                                           std::span<const float> samples = RAW_FIXTURE_SAMPLES) {
        std::vector<char> bytes;
        const auto write{[&bytes](const auto value) {
            const auto valueBytes{std::bit_cast<std::array<char, sizeof(value)>>(value)};
            bytes.insert(bytes.end(), valueBytes.begin(), valueBytes.end());
        }};
        for (const float sample: samples) {
            switch (sampleFormat) {
                case rpitx::audio::RawSampleFormat::Unsigned8:
                    write(static_cast<uint8_t>(128.0F + (128.0F * sample)));
                    break;
                case rpitx::audio::RawSampleFormat::Signed16:
                    write(static_cast<int16_t>(32768.0F * sample));
                    break;
                case rpitx::audio::RawSampleFormat::Float32:
                    write(sample);
                    break;
                case rpitx::audio::RawSampleFormat::Float64:
                    write(static_cast<double>(sample));
                    break;
            }
        }
        return writeTempBytes(bytes);
    }
}  // namespace

class MakeFileAudioSourceFailureTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief makeFileAudioSource returns nullptr and emits a stderr diagnostic for a nonexistent path.
 *
 * The failure-path contract is two-fold: the factory surfaces the error through a nullptr
 * return so callers can branch on a simple null check instead of a try/catch, and through
 * a stderr diagnostic so a CLI launch failure is visible to the operator. Asserting that
 * stderr is non-empty rather than checking its exact content keeps the test stable across
 * libsndfile release notes - the surviving contract is "tells the user something went
 * wrong," not the precise wording of sf_strerror.
 */
TEST_F(MakeFileAudioSourceFailureTest, ReturnsNullptrAndPrintsDiagnosticForNonexistentPath) {
    const auto audioSource{rpitx::audio::makeFileAudioSource("/this/path/does/not/exist/at/all.wav")};

    EXPECT_EQ(audioSource, nullptr);
    EXPECT_FALSE(capturedStderr().empty());
}

namespace {
    struct OpenFormatTestCase {
        std::string_view name;
        int channels{};
        int sampleRateHz{};
    };

    /**
     * @brief Render an open-format case as its name and the (channels, sampleRateHz) pair
     *        for gtest listings and failure messages.
     */
    void PrintTo(const OpenFormatTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {channels=" << testCase.channels << ", sampleRateHz=" << testCase.sampleRateHz << "}";
    }

    /**
     * @brief Representative channel / rate pairs the file factory must open and report
     *        correctly: a mono broadcast WAV and a stereo CD-rate WAV. Two cases cover
     *        the two channel layouts the project's audio path uses in practice; the
     *        broadcast / CD pairing is the same canonical pairing used by the
     *        SoxrResampler and AudioRateConverter test suites.
     */
    std::vector<OpenFormatTestCase> makeOpenFormatTestCases() {
        return {
            OpenFormatTestCase{.name = "MonoBroadcast", .channels = 1, .sampleRateHz = kBroadcastRateHz},
            OpenFormatTestCase{.name = "StereoCd", .channels = 2, .sampleRateHz = kCdAudioRateHz},
        };
    }
}  // namespace

class MakeFileAudioSourceOpenTest : public ::testing::TestWithParam<OpenFormatTestCase> {};

/**
 * @brief Opening a valid WAV exposes the per-case format plus the universal success invariants.
 *
 * Per-case half (channels, sampleRate) verifies the ctor wired SF_INFO through into
 * AudioFormat for each input pair. Universal half (seekable() true, error() false,
 * description() non-empty) holds for any regular-file backing produced by libsndfile and
 * is therefore checked on both cases as a bundle rather than split into a parallel test.
 * A regression that hardcoded a wrong channel count or sample rate trips exactly one of
 * the two cases, isolating the misrouted axis; a universal-invariant regression (e.g.
 * always-false seekable) trips both uniformly - still surfaced, but without per-case
 * attribution.
 */
TEST_P(MakeFileAudioSourceOpenTest, ExposesFormatAndSuccessInvariantsForValidWav) {
    const auto& testCase{GetParam()};
    TempFileGuard guard{writeTempWav(testCase.channels, testCase.sampleRateHz, kDefaultFixtureFrames)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(audioSource, nullptr);

    const auto audioFormat{audioSource->format()};

    EXPECT_EQ(audioFormat.channels, testCase.channels);
    EXPECT_EQ(audioFormat.sampleRate, testCase.sampleRateHz);
    EXPECT_TRUE(audioSource->seekable());
    EXPECT_FALSE(audioSource->error());
    EXPECT_FALSE(audioSource->description().empty());
}

INSTANTIATE_TEST_SUITE_P(ChannelRatePairs, MakeFileAudioSourceOpenTest, ::testing::ValuesIn(makeOpenFormatTestCases()),
                         [](const ::testing::TestParamInfo<OpenFormatTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief read() fills the destination buffer with floats normalized to [-1, 1].
 *
 * Sizing the destination exactly to the fixture frame count lets the test assert a
 * full-consume (samplesRead == destination.size()) before the range-check loop - without
 * that, a buggy "always return 0" SUT would let the loop trivially pass against the
 * default-initialized zeros and miss the regression. The fixture writes a [0, 0.5]
 * linear ramp, well within the full scale of its 16-bit encoding, so a raw-int16 leak from
 * a buggy format conversion would produce out-of-range values and trip the loop.
 */
TEST(MakeFileAudioSourceTest, ReadProducesNormalizedFloats) {
    TempFileGuard guard{writeTempWav(1, kBroadcastRateHz, kDefaultFixtureFrames)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(audioSource, nullptr);
    std::vector<float> destinationSamples(static_cast<std::size_t>(kDefaultFixtureFrames), 0.0F);

    const auto samplesRead{audioSource->read(destinationSamples)};

    EXPECT_EQ(samplesRead, destinationSamples.size());
    for (float sample: destinationSamples) {
        EXPECT_GE(sample, -1.0F);
        EXPECT_LE(sample, 1.0F);
    }
}

/**
 * @brief read() throws std::invalid_argument on an empty destination span.
 *
 * The empty-span branch of the SUT contract surfaces a programmer error - a caller that
 * forgot to size its buffer before calling read() - via throw rather than a sticky error
 * flag, so the fault propagates loudly through the test harness instead of being masked
 * under generic "source failed" telemetry. Exercising against a mono fixture isolates the
 * empty branch from the channel-alignment branch (covered by
 * ReadThrowsOnUnalignedDestinationSize).
 */
TEST(MakeFileAudioSourceTest, ReadThrowsOnEmptyDestination) {
    TempFileGuard guard{writeTempWav(1, kBroadcastRateHz, kDefaultFixtureFrames)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(audioSource, nullptr);
    std::vector<float> emptyDestination;

    EXPECT_THROW(
        { [[maybe_unused]] const std::size_t samplesRead{audioSource->read(emptyDestination)}; },
        std::invalid_argument);
}

/**
 * @brief read() throws std::invalid_argument when destination size is not a multiple of channels.
 *
 * The alignment branch of the SUT contract is exercised against a stereo fixture (channels=2)
 * with a 7-element destination: 7 % 2 != 0 trips the rejection. An odd buffer size against
 * a mono fixture would always satisfy size % 1 == 0 and miss this branch entirely - the
 * stereo fixture is what makes the test discriminating.
 */
TEST(MakeFileAudioSourceTest, ReadThrowsOnUnalignedDestinationSize) {
    TempFileGuard guard{writeTempWav(2, kBroadcastRateHz, kDefaultFixtureFrames)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(audioSource, nullptr);
    constexpr std::size_t kUnalignedDestinationSize{7};
    std::vector<float> unalignedDestination(kUnalignedDestinationSize, 0.0F);

    EXPECT_THROW(
        { [[maybe_unused]] const std::size_t samplesRead{audioSource->read(unalignedDestination)}; },
        std::invalid_argument);
}

/**
 * @brief rewind() restores the read position so a second pass matches the first byte-for-byte.
 *
 * Both passes read the same number of frames into separately-allocated buffers and the
 * comparison is via vector equality. Byte-for-byte equality is a stricter contract than
 * "rewind seeked somewhere earlier" - it catches a regression where the seek lands at a
 * non-zero offset (e.g. header skip miscounted) by failing on the very first differing
 * sample. The fixture's linear-ramp content guarantees adjacent frames differ, so any
 * non-zero seek offset produces an immediate mismatch instead of accidentally aliasing
 * into the same data.
 */
TEST(MakeFileAudioSourceTest, RewindRestartsReadFromTheBeginning) {
    TempFileGuard guard{writeTempWav(1, kBroadcastRateHz, kDefaultFixtureFrames)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(audioSource, nullptr);
    std::vector<float> firstPassSamples(static_cast<std::size_t>(kDefaultFixtureFrames), 0.0F);
    std::vector<float> secondPassSamples(static_cast<std::size_t>(kDefaultFixtureFrames), 0.0F);

    EXPECT_EQ(audioSource->read(firstPassSamples), firstPassSamples.size());
    EXPECT_TRUE(audioSource->rewind());
    EXPECT_EQ(audioSource->read(secondPassSamples), secondPassSamples.size());
    EXPECT_EQ(firstPassSamples, secondPassSamples);
}

/**
 * @brief Float samples beyond full scale are handed on as stored, a sample that is not finite as silence.
 *
 * Three stereo frames of raw floats: beyond full scale to either side, not a number, inside the range, and
 * infinite to either side. AudioPipeline clamps the samples for the consumers that need full scale, while one
 * that limits the magnitude of an IQ pair itself keeps its phase only when the source leaves 2.5 and -3 as they
 * are.
 */
TEST(MakeFileAudioSourceTest, KeepsFloatSamplesBeyondFullScale) {
    constexpr std::array<float, 6> overRangeSamples{2.5F,
                                                    -3.0F,
                                                    std::numeric_limits<float>::quiet_NaN(),
                                                    0.5F,
                                                    std::numeric_limits<float>::infinity(),
                                                    -std::numeric_limits<float>::infinity()};
    TempFileGuard guard{writeTempRaw(rpitx::audio::RawSampleFormat::Float32, overRangeSamples)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(
        guard.path,
        rpitx::audio::RawAudioFormat{.sampleFormat = rpitx::audio::RawSampleFormat::Float32,
                                     .format = {.channels = RAW_FIXTURE_CHANNELS, .sampleRate = kBroadcastRateHz}})};
    ASSERT_NE(audioSource, nullptr);
    std::vector<float> decodedSamples(overRangeSamples.size(), 7.0F);

    const auto samplesRead{audioSource->read(decodedSamples)};

    EXPECT_EQ(samplesRead, decodedSamples.size());
    EXPECT_EQ(decodedSamples, (std::vector<float>{2.5F, -3.0F, 0.0F, 0.5F, 0.0F, 0.0F}));
}

/**
 * @brief makeAudioSource with useStdin=false routes to makeFileAudioSource and produces a usable source.
 *
 * The dispatcher's false-branch is a thin tail call into the file factory, so the smallest
 * stable signal that the dispatch wiring is intact is a non-null return on the same input
 * makeFileAudioSource would accept. Re-asserting the full format / metadata contract here
 * would duplicate ExposesFormatAndSuccessInvariantsForValidWav; the dispatcher is only
 * responsible for routing, not for re-validating libsndfile's output.
 */
TEST(MakeAudioSourceTest, DispatchesToFileFactoryWhenStdinFlagFalse) {
    TempFileGuard guard{writeTempWav(1, kBroadcastRateHz, kDefaultFixtureFrames)};

    const auto audioSource{rpitx::audio::makeAudioSource(false, guard.path)};

    EXPECT_NE(audioSource, nullptr);
}

namespace {
    struct RawFormatTestCase {
        std::string_view name;
        rpitx::audio::RawSampleFormat sampleFormat{};
    };

    /**
     * @brief Render a raw-format case as its name for gtest listings and failure messages.
     */
    void PrintTo(const RawFormatTestCase& testCase, std::ostream* os) {
        *os << testCase.name;
    }

    /**
     * @brief The four encodings of raw samples.
     */
    std::vector<RawFormatTestCase> makeRawFormatTestCases() {
        return {
            RawFormatTestCase{.name = "Unsigned8", .sampleFormat = rpitx::audio::RawSampleFormat::Unsigned8},
            RawFormatTestCase{.name = "Signed16", .sampleFormat = rpitx::audio::RawSampleFormat::Signed16},
            RawFormatTestCase{.name = "Float32", .sampleFormat = rpitx::audio::RawSampleFormat::Float32},
            RawFormatTestCase{.name = "Float64", .sampleFormat = rpitx::audio::RawSampleFormat::Float64},
        };
    }
}  // namespace

class MakeFileAudioSourceRawTest : public ::testing::TestWithParam<RawFormatTestCase> {};

/**
 * @brief A file of raw samples is decoded as the stated format says.
 *
 * The fixture holds the same eight values in each encoding - 0, the halves, the quarters and the negative
 * full scale - which all of them store exactly, so the decoded floats must equal them: a wrong sample width,
 * signedness or scale changes at least one. The stated channel count and sample rate are reported back, and
 * a regular file stays seekable.
 */
TEST_P(MakeFileAudioSourceRawTest, DecodesTheStatedEncoding) {
    const auto& testCase{GetParam()};
    TempFileGuard guard{writeTempRaw(testCase.sampleFormat)};
    const auto audioSource{rpitx::audio::makeFileAudioSource(
        guard.path,
        rpitx::audio::RawAudioFormat{.sampleFormat = testCase.sampleFormat,
                                     .format = {.channels = RAW_FIXTURE_CHANNELS, .sampleRate = kBroadcastRateHz}})};
    ASSERT_NE(audioSource, nullptr);
    std::vector<float> decodedSamples(RAW_FIXTURE_SAMPLES.size(), 2.0F);

    const auto samplesRead{audioSource->read(decodedSamples)};

    EXPECT_EQ(audioSource->format().channels, RAW_FIXTURE_CHANNELS);
    EXPECT_EQ(audioSource->format().sampleRate, kBroadcastRateHz);
    EXPECT_TRUE(audioSource->seekable());
    EXPECT_EQ(samplesRead, decodedSamples.size());
    EXPECT_EQ(decodedSamples, std::vector<float>(RAW_FIXTURE_SAMPLES.begin(), RAW_FIXTURE_SAMPLES.end()));
}

INSTANTIATE_TEST_SUITE_P(SampleFormats, MakeFileAudioSourceRawTest, ::testing::ValuesIn(makeRawFormatTestCases()),
                         [](const ::testing::TestParamInfo<RawFormatTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief makeAudioSource hands the format of raw samples on to the file factory.
 *
 * Without the format the headerless fixture cannot be opened at all, so a source that decodes it and reports
 * the stated sample rate proves the format arrived.
 */
TEST(MakeAudioSourceTest, PassesTheRawFormatToTheFileFactory) {
    TempFileGuard guard{writeTempRaw(rpitx::audio::RawSampleFormat::Signed16)};

    const auto audioSource{rpitx::audio::makeAudioSource(
        false,
        guard.path,
        rpitx::audio::RawAudioFormat{.sampleFormat = rpitx::audio::RawSampleFormat::Signed16,
                                     .format = {.channels = RAW_FIXTURE_CHANNELS, .sampleRate = kCdAudioRateHz}})};

    ASSERT_NE(audioSource, nullptr);
    std::vector<float> decodedSamples(RAW_FIXTURE_SAMPLES.size(), 2.0F);
    EXPECT_EQ(audioSource->read(decodedSamples), decodedSamples.size());
    EXPECT_EQ(decodedSamples, std::vector<float>(RAW_FIXTURE_SAMPLES.begin(), RAW_FIXTURE_SAMPLES.end()));
    EXPECT_EQ(audioSource->format().sampleRate, kCdAudioRateHz);
}

namespace {
    /**
     * @brief RAII guard that puts a descriptor in the place of stdin and puts stdin back on destruction.
     */
    class StdinRedirect {
    public:
        /**
         * @param descriptor Open descriptor, or -1 when opening it failed; the guard takes it over.
         * @throws std::runtime_error When the descriptor cannot take the place of stdin.
         */
        explicit StdinRedirect(int descriptor) : savedStdin_{descriptor == STDIN_FILENO ? -1 : dup(STDIN_FILENO)} {
            // A process started without stdin has nothing to save, and the descriptor is 0 itself.
            const bool redirected{descriptor == STDIN_FILENO ||
                                  (descriptor >= 0 && dup2(descriptor, STDIN_FILENO) >= 0)};
            if (descriptor > STDIN_FILENO) {
                close(descriptor);
            }
            if (redirected == false) {
                if (savedStdin_ >= 0) {
                    close(savedStdin_);
                }
                throw std::runtime_error{"StdinRedirect: failed to redirect stdin"};
            }
        }

        ~StdinRedirect() {
            if (savedStdin_ < 0) {
                close(STDIN_FILENO);
                return;
            }
            dup2(savedStdin_, STDIN_FILENO);
            close(savedStdin_);
        }

        StdinRedirect(const StdinRedirect&)            = delete;
        StdinRedirect& operator=(const StdinRedirect&) = delete;

    private:
        int savedStdin_;
    };
}  // namespace

/**
 * @brief makeAudioSource hands the format of raw samples on to the stdin factory as well.
 *
 * The raw fixture takes the place of stdin. Without the format the headerless stream cannot be opened; a
 * source on stdin is never seekable, although this one is a regular file.
 */
TEST(MakeAudioSourceTest, PassesTheRawFormatToTheStdinFactory) {
    TempFileGuard guard{writeTempRaw(rpitx::audio::RawSampleFormat::Signed16)};
    const StdinRedirect stdinRedirect{open(guard.path.c_str(), O_RDONLY)};

    const auto audioSource{rpitx::audio::makeAudioSource(
        true,
        "",
        rpitx::audio::RawAudioFormat{.sampleFormat = rpitx::audio::RawSampleFormat::Signed16,
                                     .format = {.channels = RAW_FIXTURE_CHANNELS, .sampleRate = kCdAudioRateHz}})};

    ASSERT_NE(audioSource, nullptr);
    std::vector<float> decodedSamples(RAW_FIXTURE_SAMPLES.size(), 2.0F);
    EXPECT_EQ(audioSource->read(decodedSamples), decodedSamples.size());
    EXPECT_EQ(decodedSamples, std::vector<float>(RAW_FIXTURE_SAMPLES.begin(), RAW_FIXTURE_SAMPLES.end()));
    EXPECT_EQ(audioSource->format().sampleRate, kCdAudioRateHz);
    EXPECT_FALSE(audioSource->seekable());
}

namespace {
    /**
     * @brief Frame count of the streams: their bytes fit into the smallest pipe buffer Linux gives, one page.
     */
    constexpr int STREAM_FRAMES{64};

    /**
     * @brief Channel count of the streams: stereo, so that a frame holds more than one sample.
     */
    constexpr int STREAM_CHANNELS{2};

    /**
     * @brief Data size that the header of a WAV stream of unknown length states, in bytes.
     */
    constexpr sf_count_t UNKNOWN_DATA_SIZE{0xFFFF'FFFF};

    /**
     * @brief Read end of a pipe that holds bytes, its write end closed.
     *
     * The write end does not block, so a pipe too small for the bytes fails the write instead of the test hanging.
     *
     * @throws std::runtime_error When the pipe cannot be created or does not take every byte.
     */
    [[nodiscard]] int pipeHolding(std::span<const char> bytes) {
        std::array<int, 2> ends{};
        if (pipe(ends.data()) != 0) {
            throw std::runtime_error{"pipeHolding: failed to create a pipe"};
        }
        const bool nonBlocking{fcntl(ends[1], F_SETFL, O_NONBLOCK) == 0};
        const ssize_t written{nonBlocking ? write(ends[1], bytes.data(), bytes.size()) : -1};
        close(ends[1]);
        if (written != std::ssize(bytes)) {
            close(ends[0]);
            throw std::runtime_error{"pipeHolding: the pipe did not take every byte"};
        }
        return ends[0];
    }

    /**
     * @brief Bytes of a file.
     *
     * @throws std::runtime_error When the file cannot be read.
     */
    [[nodiscard]] std::vector<char> fileBytes(const std::string& path) {
        std::ifstream file{path, std::ios::binary};
        std::vector<char> bytes{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
        if (file.bad() || bytes.empty()) {
            throw std::runtime_error{"fileBytes: failed to read " + path};
        }
        return bytes;
    }

    /**
     * @brief Bytes of a WAV file with the sizes of its header replaced by those of a stream of unknown length, as
     *        ffmpeg writes them to a pipe.
     *
     * @throws std::runtime_error When the bytes hold no data chunk.
     */
    [[nodiscard]] std::vector<char> withUnknownLength(std::vector<char> wavBytes) {
        constexpr std::array<char, 4> unknownSize{'\xFF', '\xFF', '\xFF', '\xFF'};
        constexpr std::string_view dataChunkId{"data"};
        constexpr std::ptrdiff_t riffSizeOffset{4};
        constexpr std::ptrdiff_t firstChunkOffset{12};
        const auto dataChunk{
            std::search(wavBytes.begin() + firstChunkOffset, wavBytes.end(), dataChunkId.begin(), dataChunkId.end())};
        if (std::distance(dataChunk, wavBytes.end()) < std::ssize(dataChunkId) + std::ssize(unknownSize)) {
            throw std::runtime_error{"withUnknownLength: no data chunk"};
        }
        std::ranges::copy(unknownSize, wavBytes.begin() + riffSizeOffset);
        std::ranges::copy(unknownSize, dataChunk + std::ssize(dataChunkId));
        return wavBytes;
    }

    /**
     * @brief Frame count that libsndfile states for a WAV stream it reads from a pipe.
     *
     * @throws std::runtime_error When the pipe cannot hold the bytes or libsndfile cannot open the stream.
     */
    [[nodiscard]] sf_count_t statedFrames(std::span<const char> wavBytes) {
        SF_INFO info{};
        SNDFILE* const stream{sf_open_fd(pipeHolding(wavBytes), SFM_READ, &info, SF_TRUE)};
        if (stream == nullptr) {
            throw std::runtime_error{"statedFrames: libsndfile cannot open the stream"};
        }
        sf_close(stream);
        return info.frames;
    }

    /**
     * @brief Every sample a source delivers until its end, read in blocks of blockFrames frames.
     */
    [[nodiscard]] std::vector<float> readToEnd(rpitx::audio::AudioSource& audioSource, std::size_t blockFrames = 16) {
        const std::size_t blockSamples{blockFrames * static_cast<std::size_t>(audioSource.format().channels)};
        std::vector<float> samples;
        for (;;) {
            const std::size_t filledSamples{samples.size()};
            samples.resize(filledSamples + blockSamples);
            const std::size_t samplesRead{audioSource.read(std::span{samples}.subspan(filledSamples))};
            samples.resize(filledSamples + samplesRead);
            if (samplesRead < blockSamples) {
                return samples;
            }
        }
    }
}  // namespace

/**
 * @brief A WAV stream on stdin whose header states its length ends behind its data chunk, whatever follows it.
 *
 * Only a header that states the data size of a stream of unknown length makes the source read on behind the data
 * chunk: a WAV file may carry chunks behind it, which hold no samples. The stream holds a WAV file of STREAM_FRAMES
 * 16-bit stereo frames followed by 64 more bytes, on a pipe in the place of stdin: the source must deliver the
 * samples the file decodes to and none of the 16 frames the bytes behind them would make.
 */
TEST(MakeStdinAudioSourceTest, EndsAWavStreamOfStatedLengthBehindItsDataChunk) {
    constexpr std::size_t trailingBytes{64};
    TempFileGuard guard{writeTempWav(STREAM_CHANNELS, kBroadcastRateHz, STREAM_FRAMES)};
    const auto fileSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(fileSource, nullptr);
    const std::vector<float> fileSamples{readToEnd(*fileSource)};
    std::vector<char> streamBytes{fileBytes(guard.path)};
    streamBytes.insert(streamBytes.end(), trailingBytes, '\x40');
    const StdinRedirect stdinRedirect{pipeHolding(streamBytes)};

    const auto streamSource{rpitx::audio::makeStdinAudioSource()};

    ASSERT_NE(streamSource, nullptr);
    EXPECT_EQ(fileSamples.size(), static_cast<std::size_t>(STREAM_FRAMES * STREAM_CHANNELS));
    EXPECT_EQ(readToEnd(*streamSource), fileSamples);
}

/**
 * @brief A FLAC stream that arrives in parts is decoded like the file it comes from.
 *
 * libsndfile takes the first 12 bytes of the stream out of the pipe to find its format, in one read, and the FLAC
 * decoder needs them again: without them, or with a part of them, the source would not open. The stream holds a FLAC
 * file of STREAM_FRAMES 16-bit stereo frames, on a pipe in the place of stdin whose first read gives a part of the
 * marker alone: the source must deliver the samples the file decodes to and a clean end. The last block read is longer
 * than the rest of the stream, so the decoder reads up to the end of the pipe.
 */
TEST(MakeStdinAudioSourceTest, DecodesAFlacStreamThatArrivesInParts) {
    constexpr std::size_t firstPart{2};
    constexpr std::size_t blockFrames{15};
    TempFileGuard guard{
        writeTempWav(STREAM_CHANNELS, kBroadcastRateHz, STREAM_FRAMES, SF_FORMAT_FLAC | SF_FORMAT_PCM_16)};
    const auto fileSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(fileSource, nullptr);
    const std::vector<float> fileSamples{readToEnd(*fileSource)};
    const std::vector<char> streamBytes{fileBytes(guard.path)};
    std::array<int, 2> ends{};
    ASSERT_EQ(pipe2(ends.data(), O_DIRECT | O_NONBLOCK), 0);
    const StdinRedirect stdinRedirect{ends[0]};
    // A read does not go beyond bytes written with O_DIRECT.
    ASSERT_EQ(write(ends[1], streamBytes.data(), firstPart), static_cast<ssize_t>(firstPart));
    ASSERT_EQ(fcntl(ends[1], F_SETFL, O_NONBLOCK), 0);
    const std::span<const char> rest{std::span{streamBytes}.subspan(firstPart)};
    ASSERT_EQ(write(ends[1], rest.data(), rest.size()), std::ssize(rest));
    close(ends[1]);

    const auto streamSource{rpitx::audio::makeStdinAudioSource()};

    ASSERT_NE(streamSource, nullptr);
    EXPECT_EQ(fileSamples.size(), static_cast<std::size_t>(STREAM_FRAMES * STREAM_CHANNELS));
    EXPECT_EQ(readToEnd(*streamSource, blockFrames), fileSamples);
    EXPECT_FALSE(streamSource->error());
}

/**
 * @brief A system error of the read fails the source.
 *
 * A WAV file takes the place of stdin and, once the source is open, a directory takes the place of the file: the
 * read of its samples fails with EISDIR. Unlike data the decoder cannot read, that is no end of the audio: the
 * source must deliver nothing and report the error.
 */
TEST(MakeStdinAudioSourceTest, ReportsASystemErrorOfTheRead) {
    TempFileGuard guard{writeTempWav(STREAM_CHANNELS, kBroadcastRateHz, STREAM_FRAMES)};
    const StdinRedirect stdinRedirect{open(guard.path.c_str(), O_RDONLY)};
    const auto streamSource{rpitx::audio::makeStdinAudioSource()};
    ASSERT_NE(streamSource, nullptr);
    const StdinRedirect directoryRedirect{open(std::filesystem::temp_directory_path().c_str(), O_RDONLY | O_DIRECTORY)};
    std::vector<float> samples(static_cast<std::size_t>(STREAM_FRAMES * STREAM_CHANNELS), 0.0F);

    const std::size_t samplesRead{streamSource->read(samples)};

    EXPECT_EQ(samplesRead, 0U);
    EXPECT_TRUE(streamSource->error());
}

/**
 * @brief A system error of the read fails the source of a FLAC stream on a pipe as well.
 *
 * The source reads such a stream for libsndfile, for which it ends at the error. The decoder takes a stream as short
 * as a FLAC file of STREAM_FRAMES 16-bit stereo frames from the pipe at once, so the stream lacks its last byte: the
 * decoder has to read again for the samples, and by then a directory has taken the place of stdin. The source must
 * deliver nothing and report the error.
 */
TEST(MakeStdinAudioSourceTest, ReportsASystemErrorOfTheReadOfAFlacStream) {
    TempFileGuard guard{
        writeTempWav(STREAM_CHANNELS, kBroadcastRateHz, STREAM_FRAMES, SF_FORMAT_FLAC | SF_FORMAT_PCM_16)};
    std::vector<char> streamBytes{fileBytes(guard.path)};
    streamBytes.pop_back();
    const StdinRedirect stdinRedirect{pipeHolding(streamBytes)};
    const auto streamSource{rpitx::audio::makeStdinAudioSource()};
    ASSERT_NE(streamSource, nullptr);
    const StdinRedirect directoryRedirect{open(std::filesystem::temp_directory_path().c_str(), O_RDONLY | O_DIRECTORY)};
    std::vector<float> samples(static_cast<std::size_t>(STREAM_FRAMES * STREAM_CHANNELS), 0.0F);

    const std::size_t samplesRead{streamSource->read(samples)};

    EXPECT_EQ(samplesRead, 0U);
    EXPECT_TRUE(streamSource->error());
}

namespace {
    struct UnknownLengthTestCase {
        std::string_view name;
        int format{};
        sf_count_t sampleBytes{};
    };

    /**
     * @brief Render an unknown-length case as its name and the libsndfile format for gtest listings and failure
     *        messages.
     */
    void PrintTo(const UnknownLengthTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {format=0x" << std::hex << testCase.format << std::dec
            << ", sampleBytes=" << testCase.sampleBytes << "}";
    }

    /**
     * @brief The encodings of WAV whose samples all have one width, 24 bits in WAVE_FORMAT_EXTENSIBLE as ffmpeg
     *        writes them, and 16 bits in a big-endian RIFX file.
     */
    std::vector<UnknownLengthTestCase> makeUnknownLengthTestCases() {
        return {
            UnknownLengthTestCase{.name = "Unsigned8", .format = SF_FORMAT_WAV | SF_FORMAT_PCM_U8, .sampleBytes = 1},
            UnknownLengthTestCase{.name = "Signed16", .format = SF_FORMAT_WAV | SF_FORMAT_PCM_16, .sampleBytes = 2},
            UnknownLengthTestCase{
                .name = "Signed24Extensible", .format = SF_FORMAT_WAVEX | SF_FORMAT_PCM_24, .sampleBytes = 3},
            UnknownLengthTestCase{.name = "Signed32", .format = SF_FORMAT_WAV | SF_FORMAT_PCM_32, .sampleBytes = 4},
            UnknownLengthTestCase{.name = "Float32", .format = SF_FORMAT_WAV | SF_FORMAT_FLOAT, .sampleBytes = 4},
            UnknownLengthTestCase{.name = "Float64", .format = SF_FORMAT_WAV | SF_FORMAT_DOUBLE, .sampleBytes = 8},
            UnknownLengthTestCase{.name = "MuLaw", .format = SF_FORMAT_WAV | SF_FORMAT_ULAW, .sampleBytes = 1},
            UnknownLengthTestCase{.name = "ALaw", .format = SF_FORMAT_WAV | SF_FORMAT_ALAW, .sampleBytes = 1},
            UnknownLengthTestCase{.name        = "Signed16BigEndian",
                                  .format      = SF_FORMAT_WAV | SF_ENDIAN_BIG | SF_FORMAT_PCM_16,
                                  .sampleBytes = 2},
        };
    }
}  // namespace

class MakeStdinAudioSourceUnknownLengthTest : public ::testing::TestWithParam<UnknownLengthTestCase> {};

/**
 * @brief A WAV stream on stdin whose header states the data size of a stream of unknown length is read to its end.
 *
 * ffmpeg writes such a header, sizes of 0xFFFFFFFF, to a pipe, and libsndfile ends a pipe after as many bytes,
 * 4 GiB, so the source reads the samples behind the header as raw samples of the encoding it states. 4 GiB are
 * beyond the reach of a unit test, so the test checks first that libsndfile states them for the stream: the source
 * recognizes the stream by them. The stream holds a WAV file of STREAM_FRAMES stereo frames with the sizes of its
 * header replaced, on a pipe in the place of stdin: from the first one to the last, its samples must equal those
 * the file decodes to, which a wrong encoding, byte order or start of the raw samples would change, and the end of
 * the stream must be a clean one.
 */
TEST_P(MakeStdinAudioSourceUnknownLengthTest, DecodesTheStreamToItsEnd) {
    const auto& testCase{GetParam()};
    TempFileGuard guard{writeTempWav(STREAM_CHANNELS, kBroadcastRateHz, STREAM_FRAMES, testCase.format)};
    const auto fileSource{rpitx::audio::makeFileAudioSource(guard.path)};
    ASSERT_NE(fileSource, nullptr);
    const std::vector<float> fileSamples{readToEnd(*fileSource)};
    const std::vector<char> streamBytes{withUnknownLength(fileBytes(guard.path))};
    ASSERT_GE(statedFrames(streamBytes), UNKNOWN_DATA_SIZE / (testCase.sampleBytes * STREAM_CHANNELS));
    const StdinRedirect stdinRedirect{pipeHolding(streamBytes)};

    const auto streamSource{rpitx::audio::makeStdinAudioSource()};

    ASSERT_NE(streamSource, nullptr);
    EXPECT_EQ(fileSamples.size(), static_cast<std::size_t>(STREAM_FRAMES * STREAM_CHANNELS));
    EXPECT_EQ(readToEnd(*streamSource), fileSamples);
    EXPECT_FALSE(streamSource->error());
}

INSTANTIATE_TEST_SUITE_P(WavEncodings, MakeStdinAudioSourceUnknownLengthTest,
                         ::testing::ValuesIn(makeUnknownLengthTestCases()),
                         [](const ::testing::TestParamInfo<UnknownLengthTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Frames of the audio that the damaged MP3 fixture is written from: one second of mono audio.
     */
    constexpr int DAMAGED_MP3_FRAMES{kCdAudioRateHz};

    /**
     * @brief Write an MP3 file with 4096 zero bytes in its middle to a unique temp path.
     *
     * The zero bytes are more than the MPEG decoder skips, so libsndfile fails the read that reaches them.
     *
     * @throws std::runtime_error When a file cannot be written or read.
     */
    [[nodiscard]] std::string writeTempDamagedMp3() {
        constexpr std::size_t undecodableBytes{4096};
        TempFileGuard audioGuard{
            writeTempWav(1, kCdAudioRateHz, DAMAGED_MP3_FRAMES, SF_FORMAT_MPEG | SF_FORMAT_MPEG_LAYER_III)};
        std::vector<char> damagedBytes{fileBytes(audioGuard.path)};
        damagedBytes.insert(damagedBytes.begin() + (std::ssize(damagedBytes) / 2), undecodableBytes, '\0');
        return writeTempBytes(damagedBytes);
    }
}  // namespace

class MakeFileAudioSourceUndecodableDataTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A read that fails on data the decoder cannot read ends the audio without an error, with one warning.
 *
 * The source must deliver the audio in front of the zero bytes of the damaged MP3 file and report no error, so that
 * a loop goes on: a second pass behind a rewind delivers as many samples and error() stays false. That pass is read
 * in blocks of another size, so that it ends inside a block: the source ends it in front of the zero bytes by
 * itself, and neither the warning nor a message of the decoder comes again - the warning ends the output. The
 * samples of the passes are not compared: the MPEG decoder rounds some of them differently behind a seek.
 */
TEST_F(MakeFileAudioSourceUndecodableDataTest, EndsTheAudioInFrontOfIt) {
    constexpr std::size_t secondPassBlockFrames{15};
    constexpr std::string_view warning{
        "[WARNING] The audio input cannot be decoded any further; the audio ends there.\n"};
    TempFileGuard damagedGuard{writeTempDamagedMp3()};
    const auto damagedSource{rpitx::audio::makeFileAudioSource(damagedGuard.path)};
    ASSERT_NE(damagedSource, nullptr);

    const std::vector<float> firstPass{readToEnd(*damagedSource)};
    const bool errorAfterFirstPass{damagedSource->error()};
    const bool rewound{damagedSource->rewind()};
    const std::vector<float> secondPass{readToEnd(*damagedSource, secondPassBlockFrames)};

    EXPECT_FALSE(errorAfterFirstPass);
    EXPECT_TRUE(rewound);
    EXPECT_FALSE(damagedSource->error());
    EXPECT_GT(firstPass.size(), 0U);
    EXPECT_LT(firstPass.size(), static_cast<std::size_t>(DAMAGED_MP3_FRAMES));
    EXPECT_EQ(secondPass.size(), firstPass.size());
    const std::size_t firstWarning{capturedStderr().find(warning)};
    ASSERT_NE(firstWarning, std::string::npos);
    EXPECT_EQ(firstWarning + warning.size(), capturedStderr().size());
}

/**
 * @brief A read that fails before the source has delivered a frame fails the source.
 *
 * One block as long as the audio of the damaged MP3 file reaches its zero bytes in the first read, and libsndfile
 * delivers no frame of a read that it fails. Audio that never starts does not end: the source must deliver nothing
 * and report the error, without the warning.
 */
TEST_F(MakeFileAudioSourceUndecodableDataTest, FailsWithoutAudioInFrontOfIt) {
    TempFileGuard damagedGuard{writeTempDamagedMp3()};
    const auto damagedSource{rpitx::audio::makeFileAudioSource(damagedGuard.path)};
    ASSERT_NE(damagedSource, nullptr);
    std::vector<float> samples(static_cast<std::size_t>(DAMAGED_MP3_FRAMES), 0.0F);

    const std::size_t samplesRead{damagedSource->read(samples)};

    EXPECT_EQ(samplesRead, 0U);
    EXPECT_TRUE(damagedSource->error());
    EXPECT_EQ(capturedStderr().find("[WARNING]"), std::string::npos);
}
