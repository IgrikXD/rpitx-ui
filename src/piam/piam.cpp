/**
 * @file piam.cpp
 * @brief Amplitude-modulation (AM) transmitter implementation.
 *
 * Reads audio from a file (any format libsndfile supports) or from stdin,
 * downmixes to mono, resamples to 48 kHz if needed, forms the canonical
 * DSB-FC AM envelope, and drives librpitx::amdmasync directly at the
 * requested carrier frequency. Transmission runs until the audio ends (or
 * forever when --loop is set), or until a stop signal (the rpitx-ui
 * launcher stops the process centrally via killall when the user dismisses
 * the dialog).
 *
 * @note Usage: piam --freq <Hz> (--audio <path> | --stdin) [--loop] [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --audio     Path to the audio file (libsndfile-supported format)
 *   - --stdin     Read audio from stdin (pipe-friendly; --loop unsupported)
 *   - --loop      Loop the audio file (replay from the start on EOF)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "piam.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include "am_processor.h"
#include "audio_pipeline.h"
#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_validators.h"
#include "dma_transmission.h"
#include "flush_to_zero.h"
#include "libsndfile_audio_source.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"

namespace piam {
    namespace {
        /**
         * @brief Atomic shutdown flag accessed from a signal handler.
         *
         * Uses int (not bool) because std::atomic<bool> is not always lock-free
         * on 32-bit ARMv6 (default Raspberry Pi OS 32-bit target). The
         * static_assert below fails fast on any platform where the chosen type
         * is not lock-free.
         */
        std::atomic<int> running{1};
        static_assert(std::atomic<int>::is_always_lock_free,
                      "std::atomic<int> must be lock-free for signal-handler access");

        /**
         * @brief librpitx amdmasync that changes the function of the carrier GPIO only.
         *
         * amdmasync writes the function register of GPIO 0 - 9 with every sample: the field of the carrier
         * GPIO from the sample, the other fields from a word that its constructor reads from the pad control
         * register instead of the function register. Here the word is read from the function register; the
         * destructor of amdmasync writes it into the pad control register without the password that register
         * requires, so that write changes nothing.
         */
        class FunctionKeepingAmDmaSync : public amdmasync {
        public:
            /**
             * @param frequency  Carrier frequency in Hz.
             * @param sampleRate Sample rate in Hz.
             * @param channel    Requested DMA channel.
             * @param fifoSize   Number of samples in the DMA ring.
             */
            FunctionKeepingAmDmaSync(uint64_t frequency, uint32_t sampleRate, int channel, uint32_t fifoSize)
                : amdmasync{frequency, sampleRate, channel, fifoSize} {
                Originfsel = clkgpio::gengpio.gpioreg[GPFSEL0];
            }
        };
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::realtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], AmParameters& params) {
        CLI::App app{"AM transmitter (audio file -> librpitx amdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        // --audio and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "Audio input source (exactly one is required)")};
        inputGroup->add_option("--audio", params.audioPath, "Input audio file path (libsndfile-supported format)")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag("--stdin", params.useStdin, "Read audio from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Loop the input on EOF (requires --audio)");

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop needs a seekable source to rewind on EOF; stdin is by
        // definition non-seekable. Reject this combination here with a
        // flag-specific message rather than letting validateLoopSupport()
        // surface a generic "source is not seekable" later.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        AmParameters params;
        switch (parseArgs(argc, argv, params)) {
            case rpitx::cli::ParseResult::Ok:
                break;
            case rpitx::cli::ParseResult::Help:
                return 0;
            case rpitx::cli::ParseResult::Error:
                return 1;
        }

        // Flush-to-zero: keep silent passages out of slow subnormal arithmetic.
        rpitx::realtime::enableFlushToZero();
        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::realtime::enableRealtimeScheduling();

        auto source{rpitx::audio::makeAudioSource(params.useStdin, params.audioPath)};
        if (source == nullptr) {
            return 1;
        }
        if (rpitx::audio::validateLoopSupport(*source, params.loop) == false) {
            return 1;
        }

        const auto fmt{source->format()};
        if (rpitx::audio::validateAudioFormat(fmt, MIN_INPUT_RATE, MAX_INPUT_RATE) == false) {
            return 1;
        }

        // Wrap resource construction and the streaming loop in a try / catch:
        // AudioPipeline (libsoxr handle creation), AmProcessor (AGC
        // configuration check) and checkCarrierPll all surface fatal failures
        // as exceptions. A stray throw escaping main would terminate via
        // std::terminate without the destructor of amdmasync stopping the DMA
        // engine and the clock generator.
        try {
            rpitx::audio::AudioPipeline audio{*source,
                                              {
                                                  .loop               = params.loop,
                                                  .targetSampleRate   = TARGET_SAMPLE_RATE,
                                                  .targetOutputFrames = TARGET_OUTPUT_FRAMES,
                                                  .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                              }};

            std::cout << "piam: carrier=" << params.transmissionFrequency << " Hz, audio_rate=" << fmt.sampleRate
                      << " Hz, dma_rate=" << TARGET_SAMPLE_RATE << " Hz, channels=" << fmt.channels
                      << ", format=" << source->description() << ", loop=" << (params.loop ? "yes" : "no") << std::endl;

            AmProcessor am{static_cast<float>(TARGET_SAMPLE_RATE)};
            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::realtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency, static_cast<uint32_t>(TARGET_SAMPLE_RATE));
            FunctionKeepingAmDmaSync dma{
                params.transmissionFrequency, static_cast<uint32_t>(TARGET_SAMPLE_RATE), DMA_CHANNEL, DMA_FIFO_SIZE};
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(
                dma, static_cast<uint32_t>(TARGET_SAMPLE_RATE), AmProcessor::CARRIER_ENVELOPE);

            // AudioPipeline owns source-rate input buffers, downmixing, loop-aware
            // EOF handling, and source -> 48 kHz rate conversion. outputBuf is reused
            // for the AM envelope in place before handing the block to DMA.
            std::vector<float> outputBuf(audio.outputSamplesPerBlock());

            while (running.load(std::memory_order_relaxed) != 0) {
                const auto status{audio.read(outputBuf)};
                // A stop request may have ended a read that waited for its producer.
                if (status == rpitx::audio::AudioPipelineStatus::End || running.load(std::memory_order_relaxed) == 0) {
                    break;
                }
                if (status == rpitx::audio::AudioPipelineStatus::Error) {
                    std::cerr << "[ERROR] piam: failed to read audio block; aborting." << std::endl;
                    dma.stop();
                    return 1;
                }

                for (float& sample: outputBuf) {
                    sample = am.process(sample);
                }
                dma.SetAmSamples(outputBuf.data(), outputBuf.size());
            }

            // The queued blocks are transmitted when the audio ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, AmProcessor::CARRIER_ENVELOPE, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] piam: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "piam: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace piam

int main(int argc, char* argv[]) {
    try {
        return piam::run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] piam: " << e.what() << std::endl;
        return 1;
    }
}
