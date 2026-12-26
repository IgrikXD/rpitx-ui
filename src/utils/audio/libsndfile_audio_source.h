/**
 * @file libsndfile_audio_source.h
 * @brief libsndfile-backed AudioSource factory function.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "audio_source.h"

namespace rpitx::audio {
    /**
     * @brief Sample encoding of raw audio, little-endian.
     */
    enum class RawSampleFormat : uint8_t {
        Unsigned8,  ///< Unsigned 8-bit integers.
        Signed16,   ///< Signed 16-bit integers.
        Float32,    ///< 32-bit floats.
        Float64,    ///< 64-bit floats.
    };

    /**
     * @brief Format of raw audio: interleaved samples without a header that would state it.
     */
    struct RawAudioFormat {
        RawSampleFormat sampleFormat{};
        AudioFormat format;  ///< Channel count and sample rate, as a header would state them.
    };

    /**
     * @brief Open a file-backed audio source via libsndfile.
     *
     * Accepts any format libsndfile is built with: WAV / AIFF / FLAC / OGG /
     * Opus / etc. Output samples are finite floats normalized to full scale
     * regardless of on-disk encoding (PCM_16, PCM_24, FLOAT, ...); a float
     * encoding or a lossy codec (Vorbis, Opus) may deliver samples beyond it.
     * Rewind support is taken from libsndfile metadata, so regular files can
     * loop while FIFO / device paths fail loop validation.
     *
     * On failure prints a diagnostic to stderr and returns nullptr.
     *
     * @param path      Path to the audio file.
     * @param rawFormat Format of a file of raw samples; std::nullopt for a file whose header states its format.
     * @return Owning pointer to the source on success, nullptr on failure.
     */
    [[nodiscard]] std::unique_ptr<AudioSource> makeFileAudioSource(
        const std::string& path, const std::optional<RawAudioFormat>& rawFormat = std::nullopt);

    /**
     * @brief Open stdin as an audio source via libsndfile.
     *
     * Wraps `fileno(stdin)` through `sf_open_fd` with `close_desc=SF_FALSE`,
     * a FLAC stream on a pipe through `sf_open_virtual`, so libsndfile never
     * closes the inherited stdin file descriptor on us. The resulting source is
     * always reported as non-seekable, regardless of what libsndfile's metadata
     * claims about the underlying fd: a pipe or terminal cannot be rewound, and
     * even a redirected regular file is treated as a stream so that `--loop`
     * consistently fails fast through validateLoopSupport() instead of
     * intermittently working only when stdin happens to be a file.
     *
     * Practical formats: WAV / AIFF / FLAC / Ogg / MP3 streams work over a
     * pipe, except FLAC with an ID3v2 tag and MP3 with one larger than 50 KiB,
     * e.g. with a cover picture. Containers that require seeking back may fail
     * at open time with a libsndfile diagnostic, open without delivering a
     * sample (CAF) or lose their first samples (RF64); rerun with
     * `--audio <path>` in that case. A WAV stream of PCM, float, mu-law or
     * A-law samples whose header states the data size of a stream of unknown
     * length, as ffmpeg writes it to a pipe, is read to its end instead of the
     * 4 GiB it states.
     *
     * On failure prints a diagnostic to stderr and returns nullptr.
     *
     * @param rawFormat Format of a stream of raw samples; std::nullopt for a stream whose header states its format.
     * @return Owning pointer to the source on success, nullptr on failure.
     */
    [[nodiscard]] std::unique_ptr<AudioSource> makeStdinAudioSource(
        const std::optional<RawAudioFormat>& rawFormat = std::nullopt);

    /**
     * @brief Open either stdin or a file as an audio source, based on a flag.
     *
     * Thin dispatcher over makeStdinAudioSource() and makeFileAudioSource() so
     * each transmitter binary can resolve its `--stdin` / `--audio` choice in a
     * single call instead of repeating the same if/else at every call site.
     *
     * @param useStdin  When true, open stdin and ignore path.
     * @param path      Audio file path (used only when useStdin is false).
     * @param rawFormat Format of raw samples; std::nullopt for an input whose header states its format.
     * @return Owning pointer to the source on success, nullptr on failure.
     */
    [[nodiscard]] std::unique_ptr<AudioSource> makeAudioSource(
        bool useStdin, const std::string& path, const std::optional<RawAudioFormat>& rawFormat = std::nullopt);
}  // namespace rpitx::audio
