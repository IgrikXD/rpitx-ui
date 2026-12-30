/**
 * @file piam.cpp
 * @brief Amplitude-modulation (AM) transmitter implementation.
 *
 * Reads audio from a file (any format libsndfile supports) or from stdin,
 * downmixes to mono, resamples to 48 kHz if needed, forms the canonical
 * DSB-FC AM envelope, and drives librpitx::iqdmasync directly at the
 * requested carrier frequency. Transmission runs until the audio ends (or
 * forever when --loop is set), or until a stop signal.
 *
 * @note Usage: piam --freq <Hz> [--ppm <ppm>] (--audio <path> | --stdin) [--loop] [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --audio     Path to the audio file (libsndfile-supported format)
 *   - --stdin     Read audio from stdin (pipe-friendly; --loop unsupported)
 *   - --loop      Loop the audio file (replay from the start on EOF)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "piam.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <complex>
#include <cstddef>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include "am_processor.h"
#include "audio_pipeline.h"
#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "flush_to_zero.h"
#include "libsndfile_audio_source.h"
#include "pll_loop_gains.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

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
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], AmParameters& params) {
        CLI::App app{"AM transmitter (audio file -> librpitx iqdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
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

        // Refuse to start while another transmitter is active; the lock is held until the hardware is released.
        const rpitx::runtime::TransmitterLock transmitterLock;

        // Flush-to-zero: keep silent passages out of slow subnormal arithmetic.
        rpitx::runtime::enableFlushToZero();
        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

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
        // AudioPipeline (libsoxr handle creation), applyCrystalError (crystal
        // error file it cannot use), AmProcessor (AGC configuration check) and
        // checkCarrierPll all surface fatal failures as exceptions. A stray
        // throw escaping main would terminate via std::terminate without the
        // destructor of iqdmasync stopping the DMA engine and the clock
        // generator.
        try {
            rpitx::audio::AudioPipeline audio{*source,
                                              {
                                                  .loop               = params.loop,
                                                  .targetSampleRate   = TARGET_SAMPLE_RATE,
                                                  .targetOutputFrames = TARGET_OUTPUT_FRAMES,
                                                  .channelMode        = rpitx::audio::AudioChannelMode::Mono,
                                              }};

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "piam: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, audio_rate=" << fmt.sampleRate << " Hz, dma_rate=" << TARGET_SAMPLE_RATE
                      << " Hz, channels=" << fmt.channels << ", format=" << source->description()
                      << ", loop=" << (params.loop ? "yes" : "no") << std::endl;

            AmProcessor am{static_cast<float>(TARGET_SAMPLE_RATE)};

            // AudioPipeline owns source-rate input buffers, downmixing, loop-aware
            // EOF handling, and source -> 48 kHz rate conversion. The AM envelope of
            // each mono sample is handed to DMA as one frequency / amplitude sample.
            std::vector<float> outputBuf(audio.outputSamplesPerBlock());
            std::vector<std::complex<float>> samples(outputBuf.size());
            // The first block is awaited before the DMA is set up, so an input without one never reaches the hardware.
            if (rpitx::audio::readFirstBlock(audio, outputBuf) == false) {
                return 1;
            }

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            iqdmasync dma{params.transmissionFrequency,
                          static_cast<uint32_t>(TARGET_SAMPLE_RATE),
                          DMA_CHANNEL,
                          DMA_FIFO_SIZE,
                          MODE_FREQ_A};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Idle sample: the unmodulated carrier.
            constexpr std::complex<float> CARRIER_SAMPLE{0.0F, AmProcessor::CARRIER_ENVELOPE * AMPLITUDE_LEVELS};
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(
                dma, static_cast<uint32_t>(TARGET_SAMPLE_RATE), CARRIER_SAMPLE, DEFAULT_HARMONIC);

            // The first block is in the buffer: a block is queued in the engine, then the next one is read.
            auto status{rpitx::audio::AudioPipelineStatus::Ok};
            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == rpitx::audio::AudioPipelineStatus::End) {
                    break;
                }
                if (status == rpitx::audio::AudioPipelineStatus::Error) {
                    std::cerr << "[ERROR] piam: failed to read audio block; aborting." << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }

                for (std::size_t i{0}; i < samples.size(); ++i) {
                    samples[i] = std::complex<float>{0.0F, am.process(outputBuf[i]) * AMPLITUDE_LEVELS};
                }
                // The engine starts with the first blocks, which a producer on stdin may deliver late.
                rpitx::runtime::reportTransmissionStart("piam");
                dma.SetIQSamples(samples.data(), samples.size(), DEFAULT_HARMONIC);
                // A stop request ends a waiting read like the end of the input: the loop looks at the stop flag first.
                status = audio.read(outputBuf);
            }

            // The queued blocks are transmitted when the audio ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, CARRIER_SAMPLE, DEFAULT_HARMONIC, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] piam: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "piam: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace piam
