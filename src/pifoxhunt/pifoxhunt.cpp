/**
 * @file pifoxhunt.cpp
 * @brief Amateur radio direction finding (fox hunting) transmitter implementation.
 *
 * Transmits the code of a transmitter of the classic competition of the IARU ARDF rules
 * in Morse code: the finish beacon sends MO continuously, transmitters 1 - 5 send MOE,
 * MOI, MOS, MOH or MO5 in their minute of every five minutes of the system clock, so
 * transmitters with synchronised clocks take turns. The code is keyed at 8 - 15 WPM as a
 * keyed carrier (A1A) or as a keyed carrier modulated by a 1000 Hz tone (A2A) and
 * repeated until a stop signal. With a callsign, DE and the callsign follow the last
 * code of every minute the transmitter operates in, every minute of the system clock for
 * the finish beacon.
 *
 * @note Usage: pifoxhunt --freq <Hz> [--ppm <ppm>] [--code <code>] [--mode <mode>] [--wpm <value>]
 *               [--callsign <callsign>] [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --code      Transmitter code: MO (finish beacon, default) | MOE | MOI | MOS | MOH | MO5 (transmitters 1 - 5)
 *   - --mode      Emission mode: A1A (keyed carrier, default) | A2A (keyed carrier modulated by a 1000 Hz tone)
 *   - --wpm       Keying speed in words per minute (8 - 15, 8 by default)
 *   - --callsign  Callsign sent as DE <callsign> at the end of every minute of operation (1 - 15 letters, digits or /)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pifoxhunt.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <exception>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "morse_encoder.h"
#include "pll_loop_gains.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pifoxhunt {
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

        static_assert(
            (DMA_FIFO_SIZE / 4) + DMA_BLOCK_SAMPLES <= 7 * samplesPerSymbol(MAX_WPM),
            "the samples queued ahead of a code may delay it by no more than the 7 silent symbols that end it");

        /**
         * @brief Time the DMA engine takes to transmit samples.
         */
        [[nodiscard]] std::chrono::system_clock::duration sendingTime(const std::vector<std::complex<float>>& samples) {
            return std::chrono::duration_cast<std::chrono::system_clock::duration>(
                std::chrono::duration<double>{static_cast<double>(samples.size()) / SAMPLE_RATE});
        }

        /**
         * @brief Emission mode as the start-up line shows it: the name, with the AF tone of a tone-modulated mode.
         */
        [[nodiscard]] std::string modeText(const EmissionMode& mode) {
            if (isToneModulated(mode)) {
                return std::string{mode.name} + " (" + std::to_string(AF_TONE_HZ) + " Hz tone)";
            }
            return std::string{mode.name};
        }

        /**
         * @brief Schedule of a transmitter as the start-up line shows it.
         */
        [[nodiscard]] std::string scheduleText(const FoxTransmitter& transmitter) {
            if (transmitter.minute == 0) {
                return "continuous";
            }
            return "minute " + std::to_string(transmitter.minute) + " of " + std::to_string(CYCLE.count());
        }

        /**
         * @brief Whether callsign is 1 - MAX_CALLSIGN_LENGTH letters, digits or /.
         */
        [[nodiscard]] bool isCallsign(std::string_view callsign) {
            return callsign.empty() == false && callsign.size() <= MAX_CALLSIGN_LENGTH &&
                   std::ranges::all_of(callsign, [](char ch) {
                       return std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '/';
                   });
        }
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
    }

    std::vector<std::complex<float>> renderCode(std::string_view text, const EmissionMode& mode,
                                                std::size_t symbolSamples) {
        std::vector<std::complex<float>> samples;
        std::size_t elementSamples{0};
        for (const char character: std::string{text} + ' ') {
            for (const char symbol: rpitx::morse::morseToCw(rpitx::morse::charToMorse(character).value())) {
                if (symbol == '0') {
                    elementSamples = 0;
                    samples.insert(samples.end(), symbolSamples, CARRIER_OFF_SAMPLE);
                    continue;
                }
                for (std::size_t n{0}; n < symbolSamples; ++n) {
                    const bool firstHalf{elementSamples / TONE_HALF_PERIOD % 2 == 0};
                    samples.emplace_back(0.0F,
                                         static_cast<float>(firstHalf ? mode.firstHalfLevel : mode.secondHalfLevel));
                    ++elementSamples;
                }
            }
        }
        return samples;
    }

    std::chrono::system_clock::time_point operatingPeriodStart(const FoxTransmitter& transmitter,
                                                               std::chrono::system_clock::time_point now) {
        if (transmitter.minute == 0) {
            return now - now.time_since_epoch() % OPERATING_PERIOD;
        }
        const auto cycleStart{now - now.time_since_epoch() % CYCLE};
        const auto periodStart{cycleStart + (transmitter.minute - 1) * OPERATING_PERIOD};
        return now < periodStart + OPERATING_PERIOD ? periodStart : periodStart + CYCLE;
    }

    CodeSlot codeSlot(const FoxTransmitter& transmitter, std::chrono::system_clock::time_point now,
                      std::chrono::system_clock::duration codeDuration,
                      std::chrono::system_clock::duration idDuration) {
        const auto periodStart{operatingPeriodStart(transmitter, now)};
        const auto periodEnd{periodStart + OPERATING_PERIOD};
        if (now < periodStart) {
            return {.fits = false, .last = false, .nextPeriod = periodStart};
        }
        if (now + codeDuration + idDuration > periodEnd) {
            return {.fits = false, .last = false, .nextPeriod = operatingPeriodStart(transmitter, periodEnd)};
        }
        return {.fits       = true,
                .last       = now + 2 * codeDuration + idDuration + NEXT_CODE_TOLERANCE > periodEnd,
                .nextPeriod = {}};
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], FoxhuntParameters& params) {
        CLI::App app{
            "Amateur radio direction finding (fox hunting) transmitter (transmitter code -> librpitx iqdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());

        // The --code values and the operating period of every transmitter come from the transmitter table.
        std::vector<std::string> codes;
        std::string codeList;
        for (const FoxTransmitter& transmitter: FOX_TRANSMITTERS) {
            codes.emplace_back(transmitter.code);
            codeList +=
                (codeList.empty() ? "" : " | ") + codes.back() +
                (transmitter.minute == 0 ? " (continuously)" : " (minute " + std::to_string(transmitter.minute) + ")");
        }
        std::string code{params.transmitter->code};
        // IsMember replaces the value with the spelling of the table; its description is
        // overridden because the option description already lists the values.
        app.add_option("--code",
                       code,
                       "Transmitter code, sent in Morse code: the finish beacon transmits continuously, transmitters "
                       "1 - 5 in their minute of every " +
                           std::to_string(CYCLE.count()) + " minutes of the system clock, " + code +
                           " by default: " + codeList)
            ->transform(CLI::IsMember(codes, CLI::ignore_case).description(""));

        // The --mode values come from the mode table.
        std::vector<std::string> modeNames;
        std::string modeList;
        for (const EmissionMode& mode: EMISSION_MODES) {
            modeNames.emplace_back(mode.name);
            modeList +=
                (modeList.empty() ? "" : " | ") + modeNames.back() +
                (isToneModulated(mode) ? " (keyed carrier modulated by a " + std::to_string(AF_TONE_HZ) + " Hz tone)"
                                       : " (keyed carrier)");
        }
        std::string modeName{params.mode->name};
        app.add_option("--mode", modeName, "Emission mode, " + modeName + " by default: " + modeList)
            ->transform(CLI::IsMember(modeNames, CLI::ignore_case).description(""));

        app.add_option("--wpm",
                       params.wpm,
                       "Keying speed in words per minute, " + std::to_string(std::lround(params.wpm)) + " by default")
            ->check(rpitx::cli::validators::positiveFiniteFloat())
            ->check(CLI::Range(MIN_WPM, MAX_WPM));

        const auto* callsignOption{app.add_option(
            "--callsign",
            params.callsign,
            "Callsign sent as DE <callsign> behind the last code of every minute the transmitter operates in, every "
            "minute for the finish beacon: 1 - " +
                std::to_string(MAX_CALLSIGN_LENGTH) +
                " letters, digits or /, letters are sent in upper case; no identification by default")};

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        if (callsignOption->count() > 0 && isCallsign(params.callsign) == false) {
            std::cerr << "[ERROR] --callsign must be 1 - " << MAX_CALLSIGN_LENGTH << " letters, digits or /!"
                      << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        std::ranges::transform(params.callsign, params.callsign.begin(), [](char ch) {
            return static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        });

        params.transmitter = &*std::ranges::find(FOX_TRANSMITTERS, code, &FoxTransmitter::code);
        params.mode        = &*std::ranges::find(EMISSION_MODES, modeName, &EmissionMode::name);
        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        FoxhuntParameters params;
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

        const FoxTransmitter& transmitter{*params.transmitter};
        const EmissionMode& mode{*params.mode};

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        // Wrap the rendering, DMA construction and the transmission loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use and checkCarrierPll
        // a carrier without a PLL setting with an exception. A stray throw escaping main
        // would terminate via std::terminate without the destructor of iqdmasync stopping
        // the DMA engine and the clock generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pifoxhunt: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, code=" << transmitter.code << ", mode=" << modeText(mode)
                      << ", wpm=" << rpitx::cli::decimalText(params.wpm) << ", schedule=" << scheduleText(transmitter)
                      << (params.callsign.empty() ? "" : ", callsign=" + params.callsign) << std::endl;

            const std::size_t symbolSamples{samplesPerSymbol(params.wpm)};
            auto codeSamples{renderCode(transmitter.code, mode, symbolSamples)};
            auto idSamples{params.callsign.empty() ? std::vector<std::complex<float>>{}
                                                   : renderCode("DE " + params.callsign, mode, symbolSamples)};
            const auto codeDuration{sendingTime(codeSamples)};
            const auto idDuration{sendingTime(idSamples)};
            // The finish beacon without identification transmits without a break, the others in their periods.
            const bool scheduled{transmitter.minute != 0 || idSamples.empty() == false};

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // The first code is awaited before the DMA is set up: until then the PLL, core and SD clocks and DMA
            // channel stay untouched.
            while (scheduled && running.load(std::memory_order_relaxed) != 0) {
                const auto now{std::chrono::system_clock::now()};
                const CodeSlot slot{codeSlot(transmitter, now, codeDuration, idDuration)};
                if (slot.fits) {
                    break;
                }
                std::this_thread::sleep_for(
                    std::min<std::chrono::system_clock::duration>(slot.nextPeriod - now, STOP_CHECK_INTERVAL));
            }
            // A stop request ahead of the first code ends the transmitter as one during a transmission does.
            if (running.load(std::memory_order_relaxed) == 0) {
                std::cout << "pifoxhunt: transmission stopped." << std::endl;
                return 0;
            }
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            iqdmasync dma{params.transmissionFrequency, SAMPLE_RATE, DMA_CHANNEL, DMA_FIFO_SIZE, MODE_FREQ_A};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pifoxhunt");
            // Slot 0 and the start-up burst of the engine get carrier-off samples, so the first symbol reaches the air.
            rpitx::dma::startTransmission(dma, SAMPLE_RATE, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC);

            // Queue samples in the DMA engine block by block, until a stop is requested.
            const auto send{[&dma](std::vector<std::complex<float>>& samples) {
                for (std::size_t first{0}; first < samples.size() && running.load(std::memory_order_relaxed) != 0;
                     first += DMA_BLOCK_SAMPLES) {
                    // SetIQSamples blocks until the block is in the DMA FIFO (see
                    // iqdmasync.cpp upstream), so no manual pacing is needed here.
                    dma.SetIQSamples(
                        samples.data() + first, std::min(DMA_BLOCK_SAMPLES, samples.size() - first), DEFAULT_HARMONIC);
                }
            }};
            std::vector<std::complex<float>> idleBlock(DMA_BLOCK_SAMPLES, CARRIER_OFF_SAMPLE);

            // Send the code over and over: continuously, or while it and the identification fit into the period.
            while (running.load(std::memory_order_relaxed) != 0) {
                bool lastCode{false};
                if (scheduled) {
                    const auto now{std::chrono::system_clock::now()};
                    const CodeSlot slot{codeSlot(transmitter, now, codeDuration, idDuration)};
                    if (slot.fits == false) {
                        // The engine keeps the carrier off between the operating periods.
                        send(idleBlock);
                        continue;
                    }
                    // The identification follows the last code of the period.
                    lastCode = slot.last;
                }
                send(codeSamples);
                if (lastCode) {
                    send(idSamples);
                }
            }

            // The transmission ends only on a stop request, so the queued samples are discarded.
            rpitx::dma::stopTransmission(dma, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC, false);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pifoxhunt: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pifoxhunt: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pifoxhunt
