/**
 * @file audio_pipeline.cpp
 * @brief Shared audio pipeline helper implementations.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "audio_pipeline.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace rpitx::audio {
    namespace {
        /**
         * @brief Input blocks one read() may feed the rate converters before giving up.
         *
         * libsoxr holds back a few input blocks at most - six in a row at 8 kHz -> 228 kHz,
         * the largest supported ratio - so a converter that still asks for input after this
         * many of them is broken, and a real-time thread must not spin on it.
         */
        constexpr int MAX_INPUT_BLOCKS_PER_READ{32};
    }  // namespace

    bool validateAudioFormat(AudioFormat format, int minSampleRate, int maxSampleRate) {
        if (format.channels != 1 && format.channels != 2) {
            std::cerr << "[ERROR] Input must be mono or stereo, got " << format.channels << " channels." << std::endl;
            return false;
        }

        if (format.sampleRate < minSampleRate || format.sampleRate > maxSampleRate) {
            std::cerr << "[ERROR] Input sample rate " << format.sampleRate << " Hz is outside the supported range ["
                      << minSampleRate << ", " << maxSampleRate << "]." << std::endl;
            return false;
        }

        return true;
    }

    bool validateLoopSupport(const AudioSource& source, bool loopRequested) {
        if (loopRequested && source.seekable() == false) {
            std::cerr << "[ERROR] Audio source is not seekable; Loop is unsupported on this input." << std::endl;
            return false;
        }
        return true;
    }

    AudioPipeline::AudioBlockReader::AudioBlockReader(AudioSource& source, int channels,
                                                      const AudioPipelineConfig& config)
        : source_{source},
          channels_{channels},
          loop_{config.loop},
          crossfade_{config.loopCrossfade},
          clamp_{config.clampToFullScale} {
        if (channels <= 0) {
            throw std::invalid_argument{"AudioBlockReader: channels must be positive, got " + std::to_string(channels)};
        }
        if (loop_ && crossfade_) {
            crossfadeBuffer_.assign(kCrossfadeFrames * static_cast<std::size_t>(channels_), 0.0F);
        }
    }

    std::size_t AudioPipeline::AudioBlockReader::readSource(std::span<float> dst) {
        const std::size_t samplesRead{source_.read(dst)};
        if (clamp_) {
            for (float& sample: dst.first(samplesRead)) {
                sample = std::clamp(sample, -1.0F, 1.0F);
            }
        }
        return samplesRead;
    }

    AudioPipelineStatus AudioPipeline::AudioBlockReader::read(std::span<float> dst) {
        // Caller contract: dst must be a non-empty whole number of frames.
        // Surface as throw (consistent with downmixInterleavedToMono and the
        // ctors below) so a programmer error never silently degrades to a
        // runtime status code.
        if (dst.empty() || dst.size() % static_cast<std::size_t>(channels_) != 0) {
            throw std::invalid_argument{
                "AudioBlockReader::read: dst must be a non-empty whole number of frames (size " +
                std::to_string(dst.size()) + ", channels " + std::to_string(channels_) + ")"};
        }

        std::size_t filledSamples{0};
        bool rewoundSinceProgress{false};

        while (filledSamples < dst.size()) {
            const std::size_t samplesRead{readSource(dst.subspan(filledSamples))};

            if (samplesRead > 0) {
                if (samplesRead % static_cast<std::size_t>(channels_) != 0) {
                    throw std::logic_error{"AudioBlockReader::read: source returned a partial frame (" +
                                           std::to_string(samplesRead) + " samples, channels " +
                                           std::to_string(channels_) + ")"};
                }
                filledSamples += samplesRead;
                rewoundSinceProgress = false;
                if (source_.error()) {
                    return AudioPipelineStatus::Error;
                }
                continue;
            }

            if (source_.error()) {
                return AudioPipelineStatus::Error;
            }

            // EOF in non-loop mode is terminal.
            if (loop_ == false) {
                if (filledSamples == 0) {
                    return AudioPipelineStatus::End;
                }
                std::fill(dst.begin() + static_cast<std::ptrdiff_t>(filledSamples), dst.end(), 0.0F);
                return AudioPipelineStatus::Ok;
            }

            // Loop mode: rewind in place to keep the loop boundary gap-free.
            // A short crossfade smooths the seam when pre-rewind tail is
            // present in the buffer; on a block-aligned EOF there is no tail
            // and the block simply continues with the start of the file.
            if (rewoundSinceProgress) {
                // Source produced nothing after a rewind: it is empty.
                if (filledSamples == 0) {
                    return AudioPipelineStatus::End;
                }
                // Tail of the block holds pre-rewind data plus a zero pad.
                std::fill(dst.begin() + static_cast<std::ptrdiff_t>(filledSamples), dst.end(), 0.0F);
                return AudioPipelineStatus::Ok;
            }

            const std::size_t chCount{static_cast<std::size_t>(channels_)};
            const std::size_t blendFrames{crossfade_ ? std::min(kCrossfadeFrames, filledSamples / chCount) : 0};

            if (source_.rewind() == false) {
                return AudioPipelineStatus::Error;
            }
            rewoundSinceProgress = true;

            if (blendFrames < 2) {
                // Block-aligned boundary, or pre-tail too short to blend.
                continue;
            }

            // Pull blendFrames of post-rewind audio into scratch (handle short reads).
            const std::size_t blendSamples{blendFrames * chCount};
            std::size_t headFilled{0};
            while (headFilled < blendSamples) {
                const std::size_t got{
                    readSource(std::span<float>{crossfadeBuffer_.data() + headFilled, blendSamples - headFilled})};
                if (source_.error()) {
                    return AudioPipelineStatus::Error;
                }
                if (got == 0) {
                    break;
                }
                if (got % chCount != 0) {
                    throw std::logic_error{
                        "AudioBlockReader::read: source returned a partial frame during crossfade (" +
                        std::to_string(got) + " samples, channels " + std::to_string(channels_) + ")"};
                }
                headFilled += got;
            }

            if (headFilled < blendSamples) {
                // File shorter than the crossfade window: append what we got
                // and let the outer loop hit EOF again.
                std::copy(crossfadeBuffer_.begin(),
                          crossfadeBuffer_.begin() + static_cast<std::ptrdiff_t>(headFilled),
                          dst.begin() + static_cast<std::ptrdiff_t>(filledSamples));
                filledSamples += headFilled;
                if (headFilled > 0) {
                    rewoundSinceProgress = false;
                }
                continue;
            }

            // Linear crossfade in place over the trailing blendFrames of dst:
            // w goes 0 -> 1 per frame, so the seam matches both surrounding
            // sides without a discontinuity.
            const std::size_t blendStart{filledSamples - blendSamples};
            const float invDenom{1.0F / static_cast<float>(blendFrames - 1)};
            std::size_t dstIdx{blendStart};
            std::size_t srcIdx{0};
            for (std::size_t f{0}; f < blendFrames; ++f) {
                const float w{static_cast<float>(f) * invDenom};
                const float invW{1.0F - w};
                for (std::size_t c{0}; c < chCount; ++c) {
                    dst[dstIdx] = (dst[dstIdx] * invW) + (crossfadeBuffer_[srcIdx] * w);
                    ++dstIdx;
                    ++srcIdx;
                }
            }
            // Source is now at frame blendFrames of the rewound file; the
            // outer loop fills the remainder. Reset the empty-source guard
            // since post-head data was successfully consumed.
            rewoundSinceProgress = false;
        }

        return AudioPipelineStatus::Ok;
    }

    namespace {
        void downmixInterleavedToMono(std::span<const float> interleaved, int channels, std::span<float> mono) {
            if (channels <= 0) {
                throw std::invalid_argument{"downmixInterleavedToMono: channels must be positive, got " +
                                            std::to_string(channels)};
            }
            const auto chCount{static_cast<std::size_t>(channels)};
            if (interleaved.size() != mono.size() * chCount) {
                throw std::invalid_argument{"downmixInterleavedToMono: interleaved size (" +
                                            std::to_string(interleaved.size()) + ") must equal mono size (" +
                                            std::to_string(mono.size()) + ") * channels (" + std::to_string(channels) +
                                            ")"};
            }
            if (channels == 1) {
                std::copy(interleaved.begin(), interleaved.end(), mono.begin());
                return;
            }

            const float scale{1.0F / static_cast<float>(channels)};
            for (std::size_t i{0}; i < mono.size(); ++i) {
                float sum{0.0F};
                for (std::size_t c{0}; c < chCount; ++c) {
                    sum += interleaved[(i * chCount) + c];
                }
                mono[i] = sum * scale;
            }
        }
    }  // namespace

    AudioPipeline::AudioPipeline(AudioSource& source, AudioPipelineConfig config)
        : sourceFormat_{source.format()},
          config_{std::move(config)},
          outputChannels_{config_.channelMode == AudioChannelMode::Mono ? 1 : sourceFormat_.channels} {
        if (sourceFormat_.channels <= 0) {
            throw std::invalid_argument{"AudioPipeline: source channel count must be positive, got " +
                                        std::to_string(sourceFormat_.channels)};
        }
        // outputChannels_ is derived from sourceFormat_.channels (or fixed at 1
        // for the Mono mode) and is therefore positive whenever the source check
        // above passes - no separate guard required.

        rateConverters_.reserve(static_cast<std::size_t>(outputChannels_));
        for (int c{0}; c < outputChannels_; ++c) {
            rateConverters_.emplace_back(
                sourceFormat_.sampleRate, config_.targetSampleRate, config_.targetOutputFrames);
        }

        // Per-channel converters are configured identically and start their
        // Bresenham accumulators from the same value, so any one of them is
        // representative of the whole channel array.
        maxInputFrames_ = rateConverters_.front().maxInputFrames();
        outputFrames_   = rateConverters_.front().outputFrames();
        reader_.emplace(source, sourceFormat_.channels, config_);

        // Buffers are sized for the worst-case input block. The actual per-call
        // read uses the converter's peekNextInputFrames(), which never exceeds
        // maxInputFrames_, and the surplus capacity is simply unused that call.
        interleavedInput_.assign(maxInputFrames_ * static_cast<std::size_t>(sourceFormat_.channels), 0.0F);
        channelInput_.assign(static_cast<std::size_t>(outputChannels_), std::vector<float>(maxInputFrames_, 0.0F));
        channelOutput_.assign(static_cast<std::size_t>(outputChannels_), std::vector<float>(outputFrames_, 0.0F));
    }

    AudioPipelineStatus AudioPipeline::read(std::span<float> out) {
        // Caller contract: output buffer must match the block size declared at
        // construction, and the pipeline must have been fully initialised.
        if (reader_ == std::nullopt) {
            throw std::logic_error{"AudioPipeline::read: pipeline is not initialised"};
        }
        if (out.size() != outputSamplesPerBlock()) {
            throw std::invalid_argument{"AudioPipeline::read: out.size() (" + std::to_string(out.size()) +
                                        ") must equal outputSamplesPerBlock() (" +
                                        std::to_string(outputSamplesPerBlock()) + ")"};
        }
        if (drained_) {
            return AudioPipelineStatus::End;
        }
        if (draining_) {
            return drainBlock(out);
        }

        // One input block yields one output block once the converters hold
        // their start-up reserve; until then they ask for a further input block
        // instead of padding the output.
        AudioRateConverterStatus converted{AudioRateConverterStatus::NeedsInput};
        for (int inputBlocks{0}; converted == AudioRateConverterStatus::NeedsInput; ++inputBlocks) {
            if (inputBlocks == MAX_INPUT_BLOCKS_PER_READ) {
                throw std::logic_error{"AudioPipeline::read: rate converters still need input after " +
                                       std::to_string(MAX_INPUT_BLOCKS_PER_READ) + " input blocks"};
            }
            // All converters share the same rate parameters and Bresenham state so
            // they require the same input frame count on every call; query just one.
            const std::size_t inputFramesThisCall{rateConverters_.front().peekNextInputFrames()};
            const std::size_t interleavedSize{inputFramesThisCall * static_cast<std::size_t>(sourceFormat_.channels)};
            // Internal invariant: AudioRateConverter must never request more than
            // maxInputFrames_ per call, which is exactly what interleavedInput_ is
            // sized for. A future contract drift would be a logic bug, not a
            // runtime IO failure - surface it as such.
            if (interleavedSize > interleavedInput_.size()) {
                throw std::logic_error{
                    "AudioPipeline::read: rate converter requested " + std::to_string(interleavedSize) +
                    " interleaved samples, exceeding buffer capacity " + std::to_string(interleavedInput_.size())};
            }

            const auto status{reader_->read({interleavedInput_.data(), interleavedSize})};
            if (status == AudioPipelineStatus::Error) {
                return AudioPipelineStatus::Error;
            }
            if (status == AudioPipelineStatus::End) {
                // Source ran out before yielding any new samples. Switch to drain
                // mode so the converter tails surface in subsequent calls instead
                // of being discarded together with the input stream.
                draining_ = true;
                return drainBlock(out);
            }

            if (config_.channelMode == AudioChannelMode::Mono) {
                downmixInterleavedToMono(std::span<const float>{interleavedInput_.data(), interleavedSize},
                                         sourceFormat_.channels,
                                         std::span<float>{channelInput_[0].data(), inputFramesThisCall});
            } else {
                for (int c{0}; c < outputChannels_; ++c) {
                    auto& channel{channelInput_[static_cast<std::size_t>(c)]};
                    for (std::size_t i{0}; i < inputFramesThisCall; ++i) {
                        channel[i] = interleavedInput_[(i * static_cast<std::size_t>(sourceFormat_.channels)) +
                                                       static_cast<std::size_t>(c)];
                    }
                }
            }

            // Identical converters fed the same frame counts answer alike; a
            // channel that differs would be a logic bug, not a runtime failure.
            for (int c{0}; c < outputChannels_; ++c) {
                const AudioRateConverterStatus channelStatus{rateConverters_[static_cast<std::size_t>(c)].process(
                    std::span<const float>{channelInput_[static_cast<std::size_t>(c)].data(), inputFramesThisCall},
                    std::span<float>{channelOutput_[static_cast<std::size_t>(c)].data(), outputFrames_})};
                if (channelStatus == AudioRateConverterStatus::Error) {
                    return AudioPipelineStatus::Error;
                }
                if (c > 0 && channelStatus != converted) {
                    throw std::logic_error{"AudioPipeline::read: rate converters are out of step"};
                }
                converted = channelStatus;
            }
        }

        if (outputChannels_ == 1) {
            std::copy(channelOutput_[0].begin(), channelOutput_[0].end(), out.begin());
        } else {
            for (std::size_t i{0}; i < outputFrames_; ++i) {
                for (int c{0}; c < outputChannels_; ++c) {
                    out[(i * static_cast<std::size_t>(outputChannels_)) + static_cast<std::size_t>(c)] =
                        channelOutput_[static_cast<std::size_t>(c)][i];
                }
            }
        }

        return AudioPipelineStatus::Ok;
    }

    AudioPipelineStatus AudioPipeline::drainBlock(std::span<float> out) {
        // Pull each converter's tail (queued samples plus libsoxr filter
        // residue) into its channel buffer and zero-pad the unused slots so
        // the interleave step below treats every channel uniformly. All
        // converters share the same filter geometry and processed history, so
        // they always drain the same per-block sample count - tracking just
        // one channel's count is sufficient to decide when we are fully done.
        std::size_t producedAnyChannel{0};
        for (int c{0}; c < outputChannels_; ++c) {
            auto& channel{channelOutput_[static_cast<std::size_t>(c)]};
            const auto produced{
                rateConverters_[static_cast<std::size_t>(c)].drain(std::span<float>{channel.data(), outputFrames_})};
            if (produced == std::nullopt) {
                return AudioPipelineStatus::Error;
            }
            const std::size_t produced_n{produced.value()};
            if (produced_n > producedAnyChannel) {
                producedAnyChannel = produced_n;
            }
            if (produced_n < outputFrames_) {
                std::fill(channel.begin() + static_cast<std::ptrdiff_t>(produced_n), channel.end(), 0.0F);
            }
        }

        if (producedAnyChannel == 0) {
            drained_ = true;
            return AudioPipelineStatus::End;
        }

        if (outputChannels_ == 1) {
            std::copy(channelOutput_[0].begin(), channelOutput_[0].end(), out.begin());
        } else {
            for (std::size_t i{0}; i < outputFrames_; ++i) {
                for (int c{0}; c < outputChannels_; ++c) {
                    out[(i * static_cast<std::size_t>(outputChannels_)) + static_cast<std::size_t>(c)] =
                        channelOutput_[static_cast<std::size_t>(c)][i];
                }
            }
        }

        return AudioPipelineStatus::Ok;
    }
}  // namespace rpitx::audio
