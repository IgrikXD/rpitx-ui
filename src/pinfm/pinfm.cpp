/**
 * @file pinfm.cpp
 * @brief Narrow-band FM (NBFM) transmitter implementation.
 *
 * Reads audio from a file (any format libsndfile supports) or from stdin,
 * downmixes to mono, resamples to 48 kHz if needed, produces a per-sample
 * frequency-deviation stream (+-2.5 kHz narrow or +-5 kHz wide peak), and
 * drives librpitx::ngfmdmasync directly at the requested carrier frequency.
 * Replaces the legacy csdr-based pipeline, which routed audio through an
 * IQ pipe and gave no bandwidth containment or level control.
 * Transmission runs until the audio ends (or forever when --loop is set),
 * or until a stop signal.
 *
 * @note Usage: pinfm --freq <Hz> [--ppm <ppm>] (--audio <path> | --stdin) [--loop] [--mode narrow|wide] [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --audio     Path to the audio file (libsndfile-supported format)
 *   - --stdin     Read audio from stdin (pipe-friendly; --loop unsupported)
 *   - --loop      Loop the audio file (replay from the start on EOF)
 *   - --mode      NBFM deviation mode: narrow (+-2.5 kHz) | wide (+-5 kHz, default)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pinfm.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "audio_pipeline.h"
#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "flush_to_zero.h"
#include "libsndfile_audio_source.h"
#include "nfm_processor.h"
#include "pll_loop_gains.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pinfm {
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

    float peakDeviationFor(NfmMode mode) {
        switch (mode) {
            case NfmMode::Narrow:
                return 2'500.0F;
            case NfmMode::Wide:
                return 5'000.0F;
        }
        // Closed enum + -Wswitch guarantees this is unreachable; return 0 only
        // to silence "control reaches end of non-void function" on old toolchains.
        return 0.0F;
    }

    const char* modeName(NfmMode mode) {
        switch (mode) {
            case NfmMode::Narrow:
                return "narrow";
            case NfmMode::Wide:
                return "wide";
        }
        return "unknown";
    }

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], NfmParameters& params) {
        CLI::App app{"Narrow-band FM transmitter (audio file -> librpitx ngfmdmasync)"};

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

        const std::map<std::string, NfmMode> modeMap{
            {"narrow", NfmMode::Narrow},
            {"wide", NfmMode::Wide},
        };
        // Override CheckedTransformer's auto-description: enum class values stream as empty,
        // which would otherwise render as "ENUM:value in {narrow->,wide->} OR {,}" in --help.
        app.add_option("--mode", params.mode, "NBFM deviation mode: narrow (+-2.5 kHz) | wide (+-5 kHz, default)")
            ->transform(CLI::CheckedTransformer(modeMap, CLI::ignore_case).description("narrow|wide"));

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
        NfmParameters params;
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

        const float peakDeviation{peakDeviationFor(params.mode)};

        // Wrap resource construction and the streaming loop in a try / catch:
        // AudioPipeline (libsoxr handle creation), applyCrystalError (crystal
        // error file it cannot use), NfmProcessor (AGC configuration check),
        // checkCarrierPll and fitCarrierPll all surface fatal failures as
        // exceptions. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ngfmdmasync stopping the
        // DMA engine and the clock generator.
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
            std::cout << "pinfm: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, audio_rate=" << fmt.sampleRate << " Hz, dma_rate=" << TARGET_SAMPLE_RATE
                      << " Hz, channels=" << fmt.channels << ", format=" << source->description()
                      << ", mode=" << modeName(params.mode) << " (+-" << peakDeviation
                      << " Hz), loop=" << (params.loop ? "yes" : "no") << std::endl;

            NfmProcessor nfm{static_cast<float>(TARGET_SAMPLE_RATE), peakDeviation};

            // AudioPipeline owns source-rate input buffers, downmixing, loop-aware
            // EOF handling, and source -> 48 kHz rate conversion. outputBuf is reused
            // for NBFM deviation samples in place before handing the block to DMA.
            std::vector<float> outputBuf(audio.outputSamplesPerBlock());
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
            ngfmdmasync dma{
                params.transmissionFrequency, static_cast<uint32_t>(TARGET_SAMPLE_RATE), DMA_CHANNEL, DMA_FIFO_SIZE};
            // Where an integer step lies in the modulated band, choose the PLL divider for the band.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, peakDeviation);
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pinfm");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, static_cast<uint32_t>(TARGET_SAMPLE_RATE), IDLE_DEVIATION_HZ);

            // The first block is in the buffer: a block is queued in the engine, then the next one is read.
            auto status{rpitx::audio::AudioPipelineStatus::Ok};
            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == rpitx::audio::AudioPipelineStatus::End) {
                    break;
                }
                if (status == rpitx::audio::AudioPipelineStatus::Error) {
                    std::cerr << "[ERROR] pinfm: failed to read audio block; aborting." << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }

                for (float& sample: outputBuf) {
                    sample = nfm.process(sample);
                }
                dma.SetFrequencySamples(outputBuf.data(), outputBuf.size());
                // A stop request ends a waiting read like the end of the input: the loop looks at the stop flag first.
                status = audio.read(outputBuf);
            }

            // The queued blocks are transmitted when the audio ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, IDLE_DEVIATION_HZ, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pinfm: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pinfm: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pinfm
