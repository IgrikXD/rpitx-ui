/**
 * @file pirfgen.cpp
 * @brief Wideband RF generator transmitter implementation for a user-defined bandwidth.
 *
 * Emits an RF waveform centered on the requested carrier frequency,
 * spread across the specified bandwidth. The waveform can be uniform
 * pseudo-random noise, a fast sawtooth sweep, or random multi-tone hopping.
 * Transmission runs until a stop signal.
 *
 * @note Usage: pirfgen --freq <Hz> [--ppm <ppm>] --bandwidth <Hz> [--sample-rate <Hz>]
 *               [--mode noise|sweep|multitone] [--tone-count <count>] [-h | --help]
 *   - --freq         Carrier frequency in Hz
 *   - --ppm          Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --bandwidth    RF bandwidth in Hz (at least 1, below --sample-rate)
 *   - --sample-rate  DMA sample rate in Hz (10000 - 500000, 500000 by default)
 *   - --mode         RF generator mode: noise (default) | sweep | multitone
 *   - --tone-count   Number of equidistant tones (only valid with --mode multitone)
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pirfgen.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "pll_loop_gains.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pirfgen {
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

    const char* modeName(RfGenMode mode) {
        switch (mode) {
            case RfGenMode::Noise:
                return "noise";
            case RfGenMode::Sweep:
                return "sweep";
            case RfGenMode::Multitone:
                return "multitone";
        }
        return "unknown";
    }

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], RfGenParameters& params) {
        CLI::App app{"Wideband RF generator (noise / sweep / multitone)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        app.add_option("--bandwidth", params.bandwidth, "RF bandwidth in Hz (must be below --sample-rate)")
            ->required()
            ->check(rpitx::cli::validators::positiveFiniteFloat())
            ->check(CLI::Range(MIN_BANDWIDTH, static_cast<float>(MAX_SAMPLE_RATE)));
        app.add_option("--sample-rate",
                       params.sampleRate,
                       "DMA sample rate in Hz, " + std::to_string(DEFAULT_SAMPLE_RATE) + " by default")
            ->transform(rpitx::cli::validators::decimalDigits())
            ->check(CLI::Range(MIN_SAMPLE_RATE, MAX_SAMPLE_RATE));

        const std::map<std::string, RfGenMode> modeMap{
            {"noise", RfGenMode::Noise},
            {"sweep", RfGenMode::Sweep},
            {"multitone", RfGenMode::Multitone},
        };
        // Override CheckedTransformer's auto-description: enum class values stream as empty,
        // which would otherwise render as "ENUM:value in {noise->,sweep->,multitone->} OR {,,}" in --help.
        app.add_option("--mode", params.mode, "RF generator mode: noise (default) | sweep | multitone")
            ->transform(CLI::CheckedTransformer(modeMap, CLI::ignore_case).description("noise|sweep|multitone"));

        // --tone-count is captured into a local optional so that "user did not
        // supply this option" stays distinguishable from "user supplied 0".
        // Only copied into params.toneCount after semantic validation succeeds,
        // so RfGenConfig never sees a stale value when a non-multitone mode
        // was paired with --tone-count.
        std::optional<int> toneCountOpt;
        app.add_option("--tone-count", toneCountOpt, "Number of equidistant tones for --mode multitone")
            ->transform(rpitx::cli::validators::decimalDigits())
            ->check(CLI::Range(MIN_TONE_COUNT, MAX_TONE_COUNT));

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        if (const auto result{rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency)};
            result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // Nyquist: peak frequency deviation is bandwidth/2, which must fit strictly
        // within sampleRate/2. Equivalently, bandwidth must stay below sampleRate;
        // equality sits exactly on the aliasing boundary and is disallowed.
        // Compared as double, which holds the int sample rate and the float bandwidth exactly.
        if (params.bandwidth >= static_cast<double>(params.sampleRate)) {
            std::cerr << "[ERROR] --bandwidth (" << rpitx::cli::decimalText(params.bandwidth)
                      << " Hz) must be below --sample-rate (" << params.sampleRate << " Hz) - Nyquist limit!"
                      << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        // --tone-count is meaningful only with --mode multitone. Reject (not warn)
        // when paired with another mode so the user does not silently transmit a
        // different waveform than they asked for.
        if (params.mode != RfGenMode::Multitone && toneCountOpt != std::nullopt) {
            std::cerr << "[ERROR] --tone-count is only valid with --mode multitone!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        // Multitone requires an explicit --tone-count value; there is no sensible
        // default (any fixed number would be arbitrary), and a single tone
        // degenerates to a plain carrier.
        if (params.mode == RfGenMode::Multitone && toneCountOpt == std::nullopt) {
            std::cerr << "[ERROR] --mode multitone requires --tone-count <count> in [" << MIN_TONE_COUNT << ", "
                      << MAX_TONE_COUNT << "]!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        params.toneCount = toneCountOpt;
        return rpitx::cli::ParseResult::Ok;
    }

    int run(int argc, char* argv[]) {
        RfGenParameters params;
        // No default branch: ParseResult is closed-set, so -Wswitch flags any future
        // enumerator that forgets to update this dispatch.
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

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        // Wrap RfGenProcessor and DMA construction plus the streaming loop in
        // a try / catch: applyCrystalError refuses a crystal error file it
        // cannot use, RfGenProcessor validates its config (and inner
        // generators may throw on bad parameters), and checkCarrierPll and
        // fitCarrierPll refuse a carrier with an exception. A stray throw
        // escaping main would terminate via std::terminate without the
        // destructor of ngfmdmasync stopping the DMA engine and the clock
        // generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pirfgen: center=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, bandwidth=" << rpitx::cli::decimalText(params.bandwidth)
                      << " Hz, mode=" << modeName(params.mode) << ", rate=" << params.sampleRate << " Hz";
            if (params.mode == RfGenMode::Multitone) {
                std::cout << ", tones=" << params.toneCount.value();
            }
            std::cout << std::endl;

            RfGenProcessor rfgen{{
                .mode       = params.mode,
                .bandwidth  = params.bandwidth,
                .sampleRate = params.sampleRate,
                // RfGenConfig::toneCount is ignored outside Multitone, so the 0 fallback
                // is inert there; Multitone guarantees the optional is engaged.
                .toneCount = params.toneCount.value_or(0),
            }};

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            ngfmdmasync dma{
                params.transmissionFrequency, static_cast<uint32_t>(params.sampleRate), DMA_CHANNEL, DMA_FIFO_SIZE};
            // Where an integer step lies in the modulated band, choose the PLL divider for the band.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, params.bandwidth / 2.0);
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pirfgen");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, static_cast<uint32_t>(params.sampleRate), IDLE_DEVIATION_HZ);

            // SetFrequencySamples blocks until the whole block is in the DMA FIFO
            // (see ngfmdmasync.cpp upstream), so no manual usleep / GetBufferAvailable
            // pacing is needed here.
            std::vector<float> sampleBuf(DMA_BLOCK_SAMPLES);

            while (running.load(std::memory_order_relaxed) != 0) {
                for (auto& sample: sampleBuf) {
                    sample = rfgen.nextSample();
                }
                dma.SetFrequencySamples(sampleBuf.data(), sampleBuf.size());
            }

            rpitx::dma::stopEngine(dma);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pirfgen: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pirfgen: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pirfgen
