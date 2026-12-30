/**
 * @file piook.cpp
 * @brief On-off keying (OOK) transmitter implementation.
 *
 * Keys the carrier on and off as the message states it. On-off keying is a modulation, not
 * a protocol: the message is the keying sequence itself - the pulses and the gaps between
 * them - written as a string of 1 and 0 with a symbol time or as the durations of the
 * pulses and gaps, so it can carry the frame of any protocol in any line code. The sequence
 * is sent the requested number of times with a pause between the repetitions, and the DMA
 * engine times the whole transmission on a grid of 10 us. Transmission ends with the last
 * repetition, or on a stop signal.
 *
 * @note Usage: piook --freq <Hz> [--ppm <ppm>] --message "<sequence>" [--type symbols|timings] [--symbol-time <us>]
 *               [--repeat <count>] [--pause <us>] [-h | --help]
 *   - --freq         Carrier frequency in Hz
 *   - --ppm          Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --message      Keying sequence of the carrier, written as --type says (quote it)
 *   - --type         Message type: symbols (default, 1 and 0) | timings (durations in microseconds)
 *   - --symbol-time  Duration of a symbol of --type symbols in microseconds
 *   - --repeat       Number of times the sequence is sent (1 by default)
 *   - --pause        Pause between the repetitions in microseconds (none by default)
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "piook.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "pll_loop_gains.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace piook {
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
         * @brief Carrier-off samples ahead of the transmission: the pacing of the DMA engine settles in them, so
         *        the first pulse has its whole length.
         */
        constexpr uint32_t LEAD_SAMPLES{rpitx::dma::PCM_FIFO_DEPTH};

        /**
         * @brief Longest transmission that is laid out, in microseconds: the whole DMA chain and one run more.
         *
         * The run limit of the layout decides whether a transmission fits; the run more leaves room for the rounding
         * of the edges and of the sums of the durations.
         */
        constexpr double MAX_LAYOUT_TIME_US{static_cast<double>(MAX_CHAIN_RUNS + 1) * MAX_RUN_SAMPLES * SAMPLE_TIME_US};

        /**
         * @brief Position of the function of the carrier GPIO in the GPFSEL0 register: three bits per pin.
         */
        constexpr uint32_t CARRIER_FUNCTION_SHIFT{3 * rpitx::dma::CARRIER_GPIO};

        /**
         * @brief librpitx ookburst whose DMA chain holds every run of equal samples in one control block pair.
         *
         * ookburst paces every sample with a control block of its own. Here the pacing block of a run writes
         * as many words as the run has samples, so the chain grows with the number of pulses and gaps, not
         * with the duration of the transmission. The chain starts with a run of its own, the lead.
         */
        class RunLengthOokBurst : public ookburst {
        public:
            /**
             * @param frequency Carrier frequency in Hz.
             * @param runs      Runs of the transmission, at most MAX_RUN_SAMPLES samples each.
             */
            RunLengthOokBurst(uint64_t frequency, const std::vector<KeyingRun>& runs)
                : ookburst{
                      frequency, static_cast<float>(SAMPLE_RATE), DMA_CHANNEL, static_cast<uint32_t>(runs.size() + 1)} {
                // Chain of ookburst: a block that fills the pacing FIFO, then per sample a keying and a pacing block.
                const uint32_t otherPins{Originfsel & ~(0b111U << CARRIER_FUNCTION_SHIFT)};
                const auto setRun{[&](std::size_t index, const KeyingRun& run) {
                    const uint32_t carrierFunction{run.carrierOn ? fsel_alt0 : fsel_input};
                    sampletab[index]                = otherPins | (carrierFunction << CARRIER_FUNCTION_SHIFT);
                    cbarray[(2 * index) + 2].length = sizeof(uint32_t) * run.samples;
                }};
                setRun(0, {.carrierOn = false, .samples = LEAD_SAMPLES});
                for (std::size_t index{0}; index < runs.size(); ++index) {
                    setRun(index + 1, runs[index]);
                }
            }
        };
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
    }

    std::vector<KeyingRun> keyingRuns(const std::vector<KeyingInterval>& sequence, uint32_t repeat, double pause) {
        const auto refuse{[] {
            throw std::runtime_error{"the transmission needs more than " + std::to_string(MAX_CHAIN_RUNS) +
                                     " runs of the DMA chain (one per pulse or gap, several for one longer than " +
                                     std::to_string(MAX_RUN_SAMPLES * SAMPLE_TIME_US) +
                                     " microseconds); use fewer repetitions, a shorter pause or a shorter "
                                     "sequence"};
        }};

        // A transmission longer than the chain and one run is refused, so the sample positions below stay in range.
        double transmissionTime{(repeat - 1) * pause};
        for (const KeyingInterval& interval: sequence) {
            transmissionTime += repeat * interval.duration;
        }
        if (transmissionTime > MAX_LAYOUT_TIME_US) {
            refuse();
        }

        std::vector<KeyingRun> runs;
        double time{0.0};      // Microseconds from the start of the first repetition.
        uint64_t position{0};  // Samples sent up to time.
        const auto append{[&](bool carrierOn, double duration) {
            time += duration;
            const auto end{static_cast<uint64_t>(std::llround(time / SAMPLE_TIME_US))};
            for (uint64_t samples{end - position}; samples > 0;) {
                if (runs.empty() || runs.back().carrierOn != carrierOn || runs.back().samples == MAX_RUN_SAMPLES) {
                    if (runs.size() == MAX_CHAIN_RUNS) {
                        refuse();
                    }
                    runs.push_back({.carrierOn = carrierOn, .samples = 0});
                }
                const auto added{std::min<uint64_t>(samples, MAX_RUN_SAMPLES - runs.back().samples)};
                runs.back().samples += static_cast<uint32_t>(added);
                samples -= added;
            }
            position = end;
        }};

        for (uint32_t repetition{0}; repetition < repeat; ++repetition) {
            if (repetition > 0) {
                append(false, pause);
            }
            for (const KeyingInterval& interval: sequence) {
                append(interval.carrierOn, interval.duration);
            }
        }
        return runs;
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], OokParameters& params) {
        CLI::App app{"On-off keying (OOK) transmitter (keying sequence -> librpitx ookburst)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        app.add_option("--message",
                       params.message,
                       "Keying sequence of the carrier, the pulses and gaps of a frame of any protocol, written as "
                       "--type says (quote it, e.g. --message \"1010 1100\")")
            ->required();
        // IsMember replaces the value with the spelling of the table; its description is
        // overridden because the option description already lists the values.
        const std::vector<std::string> typeNames{TYPE_NAMES.begin(), TYPE_NAMES.end()};
        std::string type{typeName(params.type)};
        // Shortest pulse, gap, symbol or pause in microseconds, as --help and the diagnostics name it.
        const std::string shortest{std::to_string(SAMPLE_TIME_US)};
        app.add_option("--type",
                       type,
                       "Message type: symbols (default, a string of 1 and 0 - the carrier is on or off for "
                       "--symbol-time each, white space is ignored) | timings (durations of at least " +
                           shortest +
                           " microseconds, separated by white space or commas - a pulse for a positive and a gap "
                           "for a negative one, or pulses and gaps in turn, starting with a pulse, when none is "
                           "negative)")
            ->transform(CLI::IsMember(typeNames, CLI::ignore_case).description(""));
        // The durations and the count are taken as text and read as decimal numbers below: the conversions of
        // CLI11 take an empty or a hexadecimal value, and the leading zero of a count for an octal prefix.
        std::string symbolTimeText;
        const auto* symbolTimeOption{app.add_option(
            "--symbol-time",
            symbolTimeText,
            "Duration of a symbol in microseconds, at least " + shortest + ", required with --type symbols")};
        std::string repeatText{std::to_string(params.repeat)};
        app.add_option("--repeat", repeatText, "Number of times the sequence is sent, " + repeatText + " by default");
        std::string pauseText;
        const auto* pauseOption{
            app.add_option("--pause",
                           pauseText,
                           "Pause between the repetitions in microseconds: 0 (none, default) or at least " + shortest)};

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        const char* const repeatEnd{repeatText.data() + repeatText.size()};
        if (const auto [end, error]{std::from_chars(repeatText.data(), repeatEnd, params.repeat)};
            error != std::errc{} || end != repeatEnd || params.repeat == 0) {
            std::cerr << "[ERROR] --repeat must be a whole decimal number from 1 to "
                      << std::numeric_limits<uint32_t>::max() << "!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (pauseOption->count() > 0) {
            const auto pause{parseDuration(pauseText)};
            // A pause is none or lasts at least a sample, as a gap of the message does.
            if (pause == std::nullopt || std::signbit(pause.value()) ||
                (pause.value() > 0.0 && pause.value() < SAMPLE_TIME_US)) {
                std::cerr << "[ERROR] --pause must be 0 or a decimal number of at least " << shortest
                          << " microseconds!" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
            params.pause = pause.value();
        }

        params.type = static_cast<MessageType>(std::ranges::find(typeNames, type) - typeNames.begin());
        // Only a message of symbols has a symbol time, and no symbol time fits every protocol.
        if (params.type == MessageType::Symbols) {
            if (symbolTimeOption->count() == 0) {
                std::cerr << "[ERROR] --type symbols requires --symbol-time <microseconds>!" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
            const auto symbolTime{parseDuration(symbolTimeText)};
            if (symbolTime == std::nullopt || symbolTime.value() < SAMPLE_TIME_US) {
                std::cerr << "[ERROR] --symbol-time must be a decimal number of at least " << shortest
                          << " microseconds!" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
            params.symbolTime = symbolTime.value();
        } else if (symbolTimeOption->count() > 0) {
            std::cerr << "[ERROR] --symbol-time is only valid with --type symbols!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        auto sequence{params.type == MessageType::Symbols ? parseSymbols(params.message, params.symbolTime)
                                                          : parseTimings(params.message)};
        if (sequence == std::nullopt) {
            std::cerr << "[ERROR] --message must contain only "
                      << (params.type == MessageType::Symbols
                              ? "1, 0 and white space"
                              : "decimal durations in microseconds, separated by white space or commas,")
                      << " with --type " << typeName(params.type) << "!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (std::ranges::none_of(sequence.value(), &KeyingInterval::carrierOn)) {
            std::cerr << "[ERROR] --message must key the carrier on at least once!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (std::ranges::any_of(sequence.value(),
                                [](const KeyingInterval& interval) { return interval.duration < SAMPLE_TIME_US; })) {
            std::cerr << "[ERROR] --message must have no pulse or gap shorter than " << shortest << " microseconds!"
                      << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        params.sequence = std::move(sequence.value());

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        OokParameters params;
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

        std::cout << "piook: message=\"" << params.message << "\"" << std::endl;

        // Wrap the DMA chain setup and the transmission in a try / catch: keyingRuns
        // refuses a transmission the DMA chain cannot hold, applyCrystalError a crystal
        // error file it cannot use and checkCarrierPll a carrier without a PLL setting
        // with an exception. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ookburst stopping the DMA engine and
        // the clock generator.
        try {
            const auto runs{keyingRuns(params.sequence, params.repeat, params.pause)};
            uint64_t transmissionSamples{0};
            for (const KeyingRun& run: runs) {
                transmissionSamples += run.samples;
            }

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "piook: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, type=" << typeName(params.type);
            if (params.type == MessageType::Symbols) {
                std::cout << ", symbol_time=" << rpitx::cli::decimalText(params.symbolTime) << " us";
            }
            std::cout << ", repeat=" << params.repeat << ", pause=" << rpitx::cli::decimalText(params.pause)
                      << " us, transmission_time="
                      << rpitx::cli::decimalText(static_cast<double>(transmissionSamples) / SAMPLE_RATE) << " s"
                      << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            RunLengthOokBurst burst{params.transmissionFrequency, runs};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{burst, loopGains};

            // The DMA engine times the whole chain by itself; wait for its end or for a stop request. A request
            // that came during the set-up leaves the chain unsent.
            if (running.load(std::memory_order_relaxed) != 0) {
                // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
                rpitx::runtime::reportTransmissionStart("piook");
                burst.start();
            }
            while (burst.isrunning() && running.load(std::memory_order_relaxed) != 0) {
                std::this_thread::sleep_for(STOP_CHECK_INTERVAL);
            }
            // A stop request ends the chain where it is: the carrier GPIO may be keyed there.
            rpitx::dma::stopEngine(burst);
            burst.disableclk(rpitx::dma::CARRIER_GPIO);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] piook: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "piook: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace piook
