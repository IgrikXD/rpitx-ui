/**
 * @file pichirp.cpp
 * @brief Sinusoidal FM chirp transmitter implementation.
 *
 * Emits a sinusoidal frequency sweep centered on the requested carrier,
 * with a peak deviation of bandwidth / 2 and one full cycle every
 * sweep_time seconds. Transmission runs until a stop signal (the
 * rpitx-ui launcher stops the process centrally via killall when the
 * user dismisses the dialog).
 *
 * @note Usage: pichirp --freq <Hz> --bandwidth <Hz> --sweep-time <seconds> [-h | --help]
 *   - --freq         Carrier frequency in Hz
 *   - --bandwidth    RF bandwidth in Hz (peak deviation = bandwidth / 2)
 *   - --sweep-time   Sweep time in seconds
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "pichirp.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <string>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_validators.h"
#include "dma_transmission.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"

namespace pichirp {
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
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], ChirpParameters& params) {
        CLI::App app{"Sinusoidal FM chirp transmitter"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option("--bandwidth", params.bandwidth, "RF bandwidth in Hz (peak deviation = bandwidth / 2)")
            ->required()
            ->check(rpitx::cli::validators::positiveFiniteFloat());
        app.add_option("--sweep-time", params.sweepTime, "Sweep time in seconds")
            ->required()
            ->check(rpitx::cli::validators::positiveFiniteFloat());

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        if (const auto result{rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency)};
            result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // Compute the sweep period in double to avoid float overflow / precision loss
        // for large sweep_time values, and reject anything outside the supported range.
        // This guards the int cast against UB and rules out degenerate period-of-one-sample
        // inputs that would produce a silent carrier.
        const double samplesPerCycle{static_cast<double>(params.sweepTime) * static_cast<double>(SAMPLE_RATE)};
        if (samplesPerCycle < static_cast<double>(MIN_PERIOD_SAMPLES) ||
            samplesPerCycle > static_cast<double>(MAX_PERIOD_SAMPLES)) {
            std::cerr << "[ERROR] --sweep-time (" << params.sweepTime << " s) must yield [" << MIN_PERIOD_SAMPLES
                      << ", " << MAX_PERIOD_SAMPLES << "] samples at " << SAMPLE_RATE << " Hz!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        params.periodSamples = static_cast<int>(samplesPerCycle);

        // Nyquist: peak frequency deviation is bandwidth/2, which must fit strictly
        // within sampleRate/2. Equivalently, bandwidth must stay below sampleRate;
        // equality sits exactly on the aliasing boundary and is disallowed.
        if (params.bandwidth >= static_cast<double>(SAMPLE_RATE)) {
            std::cerr << "[ERROR] --bandwidth (" << params.bandwidth << " Hz) must be below sample rate ("
                      << SAMPLE_RATE << " Hz) - Nyquist limit!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        return rpitx::cli::ParseResult::Ok;
    }

    int run(int argc, char* argv[]) {
        ChirpParameters params;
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

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::realtime::enableRealtimeScheduling();

        // Wrap DMA construction and the streaming loop in a try / catch:
        // checkCarrierPll refuses the PLL settings the board cannot run and
        // checkCarrierBand a carrier whose band crosses an integer step of the
        // PLL multiplier. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ngfmdmasync stopping the
        // DMA engine and the clock generator.
        try {
            std::cout << "pichirp: center=" << params.transmissionFrequency << " Hz, bandwidth=" << params.bandwidth
                      << " Hz, sweep_time=" << params.sweepTime << " s" << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::realtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency, SAMPLE_RATE);
            ngfmdmasync dma{params.transmissionFrequency, SAMPLE_RATE, DMA_CHANNEL, DMA_FIFO_SIZE};
            // Refuse the carriers at which the modulated band crosses an integer step of the PLL multiplier.
            rpitx::clock::checkCarrierBand(dma, params.transmissionFrequency, params.bandwidth / 2.0);
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, SAMPLE_RATE, IDLE_DEVIATION_HZ);

            // Peak frequency deviation in Hz (half the requested bandwidth, symmetric around carrier).
            const float deviation{params.bandwidth * 0.5F};
            // Phase math stays in double so that count -> angle retains full precision even for
            // long sweeps (float loses integer precision above 2^24 ~= 16.8 M).
            const double phaseStep{2.0 * std::numbers::pi_v<double> / static_cast<double>(params.periodSamples)};

            // SetFrequencySamples blocks until the whole block is in the DMA FIFO
            // (see ngfmdmasync.cpp upstream), so no manual usleep / GetBufferAvailable
            // pacing is needed here.
            std::vector<float> sampleBuf(DMA_BLOCK_SAMPLES);
            int count{0};

            while (running.load(std::memory_order_relaxed) != 0) {
                for (auto& sample: sampleBuf) {
                    sample = static_cast<float>(deviation * std::sin(phaseStep * count));
                    if (++count >= params.periodSamples) {
                        count = 0;
                    }
                }
                dma.SetFrequencySamples(sampleBuf.data(), sampleBuf.size());
            }

            dma.stop();
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pichirp: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pichirp: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pichirp

int main(int argc, char* argv[]) {
    try {
        return pichirp::run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] pichirp: " << e.what() << std::endl;
        return 1;
    }
}
