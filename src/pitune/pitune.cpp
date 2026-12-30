/**
 * @file pitune.cpp
 * @brief Unmodulated carrier transmitter implementation.
 *
 * Switches on a continuous unmodulated carrier at the requested frequency.
 * librpitx::clkgpio programs the carrier straight into the PLL that feeds
 * the clock generator of the carrier GPIO, so no DMA engine is started.
 * The carrier stays on until a stop signal.
 *
 * @note Usage: pitune --freq <Hz> [--ppm <ppm>] [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pitune.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <exception>
#include <iostream>
#include <string>
#include <thread>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "pll_loop_gains.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pitune {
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

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], TuneParameters& params) {
        CLI::App app{"Unmodulated carrier transmitter (librpitx clkgpio)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        TuneParameters params;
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

        // Wrap the carrier setup in a try / catch: applyCrystalError refuses a
        // crystal error file it cannot use and programCarrierPll a carrier without
        // a PLL setting with an exception, and a stray throw escaping main would
        // terminate via std::terminate without the destructor of clkgpio stopping
        // the clock generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pitune: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError) << " ppm" << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Stops a killed transmitter's engine and sets the loop gains of the carrier PLL until the carrier ends.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            clkgpio carrier;
            // The PLL multiplier is programmed directly, so this clock works in the advanced PLL mode too.
            carrier.SetAdvancedPllMode(true);
            // Programs the PLL and starts the clock generator; the carrier GPIO is still an input.
            rpitx::clock::programCarrierPll(carrier, params.transmissionFrequency, CARRIER_HALF_BANDWIDTH_HZ);
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{carrier, loopGains};

            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pitune");
            carrier.enableclk(CARRIER_GPIO);
            while (running.load(std::memory_order_relaxed) != 0) {
                std::this_thread::sleep_for(STOP_CHECK_INTERVAL);
            }
            carrier.disableclk(CARRIER_GPIO);
            // The destructor of clkgpio stops the clock generator.
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pitune: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pitune: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pitune
