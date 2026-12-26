/**
 * @file libsndfile_audio_source.cpp
 * @brief libsndfile-backed AudioSource implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "libsndfile_audio_source.h"

#include <fcntl.h>
#include <sndfile.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace rpitx::audio {
    namespace {
        [[nodiscard]] float sanitizeDecodedSample(float sample) noexcept {
            return std::isfinite(sample) ? sample : 0.0F;
        }

        /**
         * @brief libsndfile subtype of a raw sample encoding.
         */
        [[nodiscard]] constexpr int rawSubtype(RawSampleFormat sampleFormat) noexcept {
            switch (sampleFormat) {
                case RawSampleFormat::Unsigned8:
                    return SF_FORMAT_PCM_U8;
                case RawSampleFormat::Signed16:
                    return SF_FORMAT_PCM_16;
                case RawSampleFormat::Float32:
                    return SF_FORMAT_FLOAT;
                case RawSampleFormat::Float64:
                    return SF_FORMAT_DOUBLE;
            }
            return 0;
        }

        /**
         * @brief Data size that the header of a WAV stream of unknown length states, as ffmpeg writes it to a pipe.
         */
        constexpr sf_count_t UNKNOWN_WAV_DATA_SIZE{0xFFFF'FFFF};

        /**
         * @brief Bytes per sample of a libsndfile subtype whose samples all have one width, 0 for another subtype.
         */
        [[nodiscard]] constexpr sf_count_t sampleBytes(int subtype) noexcept {
            switch (subtype) {
                case SF_FORMAT_PCM_U8:
                case SF_FORMAT_ULAW:
                case SF_FORMAT_ALAW:
                    return 1;
                case SF_FORMAT_PCM_16:
                    return 2;
                case SF_FORMAT_PCM_24:
                    return 3;
                case SF_FORMAT_PCM_32:
                case SF_FORMAT_FLOAT:
                    return 4;
                case SF_FORMAT_DOUBLE:
                    return 8;
                default:
                    return 0;
            }
        }

        /**
         * @brief Whether info is that of a WAV stream of samples of one width whose header states the data size of a
         *        stream of unknown length.
         *
         * libsndfile reads a stream that cannot seek only as far as its header says, so such a stream would end
         * after 4 GiB.
         */
        [[nodiscard]] bool hasUnknownWavLength(const SF_INFO& info) noexcept {
            const int container{info.format & SF_FORMAT_TYPEMASK};
            const sf_count_t frameBytes{sampleBytes(info.format & SF_FORMAT_SUBMASK) * info.channels};
            return (container == SF_FORMAT_WAV || container == SF_FORMAT_WAVEX) && info.seekable == 0 &&
                   frameBytes > 0 && info.frames >= UNKNOWN_WAV_DATA_SIZE / frameBytes;
        }

        /**
         * @brief SF_INFO to open an input with: empty for libsndfile to fill from the header, the stated
         *        format for raw samples.
         */
        [[nodiscard]] SF_INFO openInfo(const std::optional<RawAudioFormat>& rawFormat) {
            SF_INFO info{};
            if (rawFormat != std::nullopt) {
                info.samplerate = rawFormat.value().format.sampleRate;
                info.channels   = rawFormat.value().format.channels;
                info.format     = SF_FORMAT_RAW | SF_ENDIAN_LITTLE | rawSubtype(rawFormat.value().sampleFormat);
            }
            return info;
        }

        /**
         * @brief Build a "MAJOR / SUBTYPE" description from a libsndfile SF_INFO.
         *
         * Two SFC_GET_FORMAT_INFO queries: one against the major-format mask
         * (WAV, FLAC, ...) and one against the subtype mask (PCM_16, PCM_24,
         * FLOAT, ...). Both are global queries (sf_command on a null handle),
         * so they can run before or after the SNDFILE handle is closed.
         *
         * @param info Source SF_INFO populated by sf_open / sf_open_virtual.
         * @return One-line description; "unknown" if both queries fail.
         */
        [[nodiscard]] std::string formatDescription(const SF_INFO& info) {
            SF_FORMAT_INFO mainInfo{};
            mainInfo.format = info.format & SF_FORMAT_TYPEMASK;
            const int mainOk{sf_command(nullptr, SFC_GET_FORMAT_INFO, &mainInfo, sizeof(mainInfo))};

            SF_FORMAT_INFO subInfo{};
            subInfo.format = info.format & SF_FORMAT_SUBMASK;
            const int subOk{sf_command(nullptr, SFC_GET_FORMAT_INFO, &subInfo, sizeof(subInfo))};

            std::string result;
            if (mainOk == 0 && mainInfo.name != nullptr) {
                result += mainInfo.name;
            }
            if (subOk == 0 && subInfo.name != nullptr) {
                if (result.empty() == false) {
                    result += " / ";
                }
                result += subInfo.name;
            }
            if (result.empty()) {
                result = "unknown";
            }
            return result;
        }

        /**
         * @brief Open libsndfile handle that sf_close closes.
         */
        using OwnedSndfile = std::unique_ptr<SNDFILE, decltype(&sf_close)>;

        /**
         * @brief FLAC stream in a pipe on stdin, read through the virtual I/O of libsndfile.
         *
         * libsndfile finds the format in the first bytes of a stream and goes back to them for the FLAC decoder,
         * which it cannot do on a pipe. They are kept here, so the decoder gets the stream from its first byte on.
         */
        class FlacPipe {
        public:
            /**
             * @brief Whether a FLAC stream waits in a pipe on stdin, by the bytes of its marker that have arrived.
             *        Blocks until the first byte arrives and takes nothing out of the pipe.
             */
            [[nodiscard]] static bool waitsOnStdin() {
                constexpr std::string_view marker{"fLaC"};
                std::array<char, marker.size()> start{};
                std::array<int, 2> copyEnds{};
                if (pipe(copyEnds.data()) != 0) {
                    return false;
                }
                // tee() copies and leaves the bytes where they are; the copy stays empty when stdin is no pipe.
                tee(STDIN_FILENO, copyEnds[1], start.size(), 0);
                close(copyEnds[1]);
                const ssize_t arrived{::read(copyEnds[0], start.data(), start.size())};
                close(copyEnds[0]);
                return arrived > 0 &&
                       marker.starts_with(std::string_view{start.data(), static_cast<std::size_t>(arrived)});
            }

            /**
             * @brief Open the stream with libsndfile. The stream must outlive the returned handle.
             */
            [[nodiscard]] SNDFILE* open(SF_INFO& info) {
                SF_VIRTUAL_IO callbacks{
                    .get_filelen = [](void* /*stream*/) -> sf_count_t { return SF_COUNT_MAX; },
                    .seek        = [](sf_count_t offset, int /*whence*/, void* stream) -> sf_count_t {
                        // Back to the start for the decoder; behind damaged data it seeks again, but reads no more.
                        static_cast<FlacPipe*>(stream)->position_ = offset;
                        return offset;
                    },
                    .read = [](void* destination, sf_count_t count, void* stream) -> sf_count_t {
                        return static_cast<FlacPipe*>(stream)->read(static_cast<char*>(destination), count);
                    },
                    .write = nullptr,
                    .tell  = [](void* stream) -> sf_count_t { return static_cast<FlacPipe*>(stream)->position_; },
                };
                return sf_open_virtual(&callbacks, SFM_READ, &info, this);
            }

            /**
             * @brief Whether a system error has failed a read of the pipe. For libsndfile the stream ends there: the
             *        virtual I/O cannot report an error.
             */
            [[nodiscard]] bool readFailed() const noexcept {
                return readFailed_;
            }

        private:
            [[nodiscard]] sf_count_t read(char* destination, sf_count_t count) {
                // libsndfile needs the format bytes in one read, the pipe may hold them in parts.
                while (kept_ < std::ssize(start_)) {
                    const sf_count_t bytesRead{readPipe(&start_[kept_], std::ssize(start_) - kept_)};
                    if (bytesRead == 0) {
                        break;
                    }
                    kept_ += bytesRead;
                }
                if (position_ < kept_) {
                    count = std::min(count, kept_ - position_);
                    std::copy_n(&start_[position_], count, destination);
                } else {
                    count = readPipe(destination, count);
                }
                position_ += count;
                return count;
            }

            /**
             * @brief Read from the pipe, again after a signal; 0 at the end of the stream and on a system error.
             */
            [[nodiscard]] sf_count_t readPipe(char* destination, sf_count_t count) {
                ssize_t bytesRead{};
                do {
                    bytesRead = ::read(STDIN_FILENO, destination, count);
                } while (bytesRead < 0 && errno == EINTR);
                if (bytesRead < 0) {
                    readFailed_ = true;
                    return 0;
                }
                return bytesRead;
            }

            std::array<char, 12> start_{};  ///< The bytes libsndfile finds the format in.
            sf_count_t kept_{0};            ///< Bytes of start_ read so far.
            sf_count_t position_{0};
            bool readFailed_{false};
        };

        /**
         * @brief AudioSource backed by libsndfile.
         *
         * Hidden implementation returned through the AudioSource interface by
         * makeFileAudioSource().
         */
        class LibsndfileAudioSource final : public AudioSource {
        public:
            /**
             * @brief Construct from an open backend handle.
             *
             * Takes ownership of handle. The format, seekable flag, and
             * description are captured at construction time.
             *
             * @param handle      Open backend handle (must be non-null).
             * @param info        Format metadata populated by the backend.
             * @param seekable    Whether the source can seek back to the start.
             * @param description Human-readable format description.
             * @param flacPipe    Stream the handle reads, when it reads one through the virtual I/O.
             */
            LibsndfileAudioSource(OwnedSndfile handle, const SF_INFO& info, bool seekable, std::string description,
                                  std::unique_ptr<FlacPipe> flacPipe = nullptr)
                : flacPipe_{std::move(flacPipe)},
                  handle_{std::move(handle)},
                  format_{.channels = info.channels, .sampleRate = info.samplerate},
                  seekable_{seekable},
                  description_{std::move(description)} {
                // The factories reject a null handle.
            }

            /**
             * @brief Return channel count and sample rate captured at open time.
             */
            [[nodiscard]] AudioFormat format() const override {
                return format_;
            }

            /**
             * @brief Return the human-readable format description captured at open time.
             */
            [[nodiscard]] std::string_view description() const override {
                return description_;
            }

            /**
             * @brief Read interleaved float samples into dst.
             *
             * dst.size() must be a multiple of format().channels. Non-finite
             * samples returned by the backend are replaced with silence. A read
             * that fails with a system error makes error() sticky, and so does
             * any failed read before the stream has delivered a frame since its
             * start or its last rewind. Any other failed read is a short read
             * that leaves error() false and prints a warning on stderr: the
             * stream ends in front of it, also after a rewind, so the decoder
             * meets the data it cannot read once. libsndfile can report an I/O
             * error of an MP3 input as such a read.
             *
             * @param dst Destination sample buffer.
             * @return Number of float samples written; 0 on EOF, prior error, or
             *         immediate read failure. A system error after a partial read
             *         may return a positive count and set error().
             */
            [[nodiscard]] std::size_t read(std::span<float> dst) override {
                const auto channels{static_cast<std::size_t>(format_.channels)};
                // Surface caller contract violations as throw, matching
                // AudioBlockReader::read and downmixInterleavedToMono: a
                // misaligned dst is a programmer error, not a runtime
                // condition, so degrading silently to a sticky error_ would
                // hide the real fault under generic "source failed" telemetry.
                if (channels == 0 || dst.empty() || dst.size() % channels != 0) {
                    throw std::invalid_argument{
                        "LibsndfileAudioSource::read: dst must be a non-empty whole number of frames (size " +
                        std::to_string(dst.size()) + ", channels " + std::to_string(channels) + ")"};
                }

                if (error_ || framesInPass_ == decodableFrames_) {
                    return 0;
                }

                const sf_count_t framesRequested{
                    std::min(static_cast<sf_count_t>(dst.size() / channels), decodableFrames_ - framesInPass_)};
                const sf_count_t framesRead{sf_readf_float(handle_.get(), dst.data(), framesRequested)};
                if (framesRead < 0) {
                    error_ = true;
                    return 0;
                }
                framesInPass_ += framesRead;

                // A system error fails the source, as does a decoder that fails before any audio of the pass; any
                // other failed read ends the audio there as the end of the stream does.
                if (framesRead < framesRequested) {
                    const int readError{sf_error(handle_.get())};
                    const bool systemError{readError == SF_ERR_SYSTEM ||
                                           (flacPipe_ != nullptr && flacPipe_->readFailed())};
                    if (systemError || (readError != SF_ERR_NO_ERROR && framesInPass_ == 0)) {
                        error_ = true;
                    } else if (readError != SF_ERR_NO_ERROR) {
                        decodableFrames_ = framesInPass_;
                        std::cerr << "[WARNING] The audio input cannot be decoded any further; the audio ends there."
                                  << std::endl;
                    }
                }

                const std::size_t samplesRead{static_cast<std::size_t>(framesRead) * channels};
                for (float& sample: dst.first(samplesRead)) {
                    sample = sanitizeDecodedSample(sample);
                }
                return samplesRead;
            }

            /**
             * @brief Seek back to the start of the stream.
             *
             * @return false if the source is not seekable or the backend seek fails.
             */
            [[nodiscard]] bool rewind() override {
                if (seekable_ == false) {
                    return false;
                }
                if (sf_seek(handle_.get(), 0, SEEK_SET) < 0) {
                    error_ = true;
                    return false;
                }
                framesInPass_ = 0;
                return true;
            }

            /**
             * @brief Report whether the backend marked this source as seekable at open time.
             */
            [[nodiscard]] bool seekable() const override {
                return seekable_;
            }

            /**
             * @brief Report whether a fatal read or seek error has occurred.
             */
            [[nodiscard]] bool error() const override {
                return error_;
            }

        private:
            std::unique_ptr<FlacPipe> flacPipe_;  ///< Declared in front of the handle, which is closed first.
            OwnedSndfile handle_;
            AudioFormat format_;
            bool seekable_;
            bool error_{false};
            sf_count_t framesInPass_{0};  ///< Frames delivered since the start of the stream or its last rewind.
            /// Frames in front of data the decoder cannot read; no limit until a read has failed on such data.
            sf_count_t decodableFrames_{std::numeric_limits<sf_count_t>::max()};
            std::string description_;
        };
    }  // namespace

    std::unique_ptr<AudioSource> makeFileAudioSource(const std::string& path,
                                                     const std::optional<RawAudioFormat>& rawFormat) {
        SF_INFO info{openInfo(rawFormat)};
        OwnedSndfile handle{sf_open(path.c_str(), SFM_READ, &info), sf_close};
        if (handle == nullptr) {
            std::cerr << "[ERROR] Failed to open audio file '" << path << "': " << sf_strerror(nullptr) << std::endl;
            return nullptr;
        }

        return std::make_unique<LibsndfileAudioSource>(
            std::move(handle), info, info.seekable != 0, formatDescription(info));
    }

    std::unique_ptr<AudioSource> makeStdinAudioSource(const std::optional<RawAudioFormat>& rawFormat) {
        SF_INFO info{openInfo(rawFormat)};
        // Raw samples may start with any bytes, those of a FLAC stream included.
        const bool isFlac{rawFormat == std::nullopt && FlacPipe::waitsOnStdin()};
        auto flacPipe{isFlac ? std::make_unique<FlacPipe>() : nullptr};
        // close_desc = SF_FALSE: stdin is owned by the runtime, libsndfile must
        // not close fd 0 on sf_close. The factory still owns the SNDFILE handle
        // itself and releases it through sf_close as usual on destruction.
        OwnedSndfile handle{
            flacPipe != nullptr ? flacPipe->open(info) : sf_open_fd(fileno(stdin), SFM_READ, &info, SF_FALSE),
            sf_close};
        // libsndfile has read such a stream up to its first sample, so the rest is read as raw samples to its end.
        if (handle != nullptr && hasUnknownWavLength(info)) {
            const int endianness{(info.format & SF_FORMAT_ENDMASK) == SF_ENDIAN_BIG ? SF_ENDIAN_BIG : SF_ENDIAN_LITTLE};
            SF_INFO samplesInfo{};
            samplesInfo.samplerate = info.samplerate;
            samplesInfo.channels   = info.channels;
            samplesInfo.format     = SF_FORMAT_RAW | endianness | (info.format & SF_FORMAT_SUBMASK);
            handle.reset();
            handle.reset(sf_open_fd(fileno(stdin), SFM_READ, &samplesInfo, SF_FALSE));
        }
        if (handle == nullptr) {
            std::cerr << "[ERROR] Failed to open stdin as audio source: " << sf_strerror(nullptr) << std::endl;
            return nullptr;
        }

        // Force seekable=false even when libsndfile reports otherwise (e.g. when
        // stdin happens to be a redirected regular file). Pipe / FIFO inputs are
        // the common case for --stdin, and treating the source uniformly as a
        // stream lets validateLoopSupport() reject --loop with a single,
        // consistent diagnostic instead of one that depends on how stdin was
        // wired up at the shell.
        return std::make_unique<LibsndfileAudioSource>(
            std::move(handle), info, false, "stdin / " + formatDescription(info), std::move(flacPipe));
    }

    std::unique_ptr<AudioSource> makeAudioSource(bool useStdin, const std::string& path,
                                                 const std::optional<RawAudioFormat>& rawFormat) {
        if (useStdin) {
            return makeStdinAudioSource(rawFormat);
        }
        return makeFileAudioSource(path, rawFormat);
    }
}  // namespace rpitx::audio
