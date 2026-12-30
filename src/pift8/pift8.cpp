/**
 * @file pift8.cpp
 * @brief FT8 transmitter implementation.
 *
 * Transmits a message in FT8, the weak-signal mode of WSJT-X: its 77 bits are sent as 79
 * symbols of 0.16 s on 8 tones 6.25 Hz apart, with Gaussian-smoothed steps between the tones,
 * in a transmission of 12.64 s that starts 0.5 s into a 15 s period of the system clock -
 * the even periods from 0 and 30 s of every minute, the odd ones from 15 and 45 s, or every
 * period. FT8 is a sequence of audio tones sent over single sideband, so the tones are
 * transmitted as the carrier shifted above the requested frequency: a receiver tuned to it in
 * USB mode hears the signal at the audio offset, where FT8 decoders look for it. The DMA
 * engine runs from the start of pift8 to its end, the carrier off between the transmissions.
 * Transmission ends with the message (or runs in every period when --loop is set), or on a
 * stop signal.
 *
 * @note Usage: pift8 --freq <Hz> [--ppm <ppm>] --message "<text>" [--offset <Hz>] [--slot even|odd|any] [--loop]
 *               [-h | --help]
 *   - --freq      Frequency in Hz a receiver is tuned to in USB mode (the dial frequency)
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --message   Message to transmit (quote multi-word strings)
 *   - --offset    Audio frequency of the lowest tone in Hz, 200 - 3000 (1500 by default)
 *   - --slot      Periods to transmit in: even (default) | odd | any
 *   - --loop      Transmit the message in every period of --slot
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pift8.h"

#include <librpitx/librpitx.h>
#include <sys/timex.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "ft8_encoder.h"
#include "pll_loop_gains.h"
#include "pll_step_feedback.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pift8 {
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
         * @brief Length of a transmission in seconds.
         */
        constexpr double TRANSMISSION_SECONDS{static_cast<double>(SYMBOL_COUNT * SYMBOL_SAMPLES) / SAMPLE_RATE};

        /**
         * @brief Number of periods of a minute.
         */
        constexpr int PERIODS_PER_MINUTE{static_cast<int>(std::chrono::minutes{1} / PERIOD)};

        /**
         * @brief How queueing carrier-off samples up to the start of a transmission ended.
         */
        enum class Wait : uint8_t {
            Reached,      ///< The next sample queued is played at the start.
            Passed,       ///< The start was already among the queued samples.
            SteppedBack,  ///< The start lies farther ahead than any start of the slot: the clock stepped back.
            Stopped,      ///< A stop was requested.
        };

        /**
         * @brief Queue carrier-off samples on the engine up to start.
         *
         * Their count is taken anew before every block from the system clock and the samples still queued ahead of
         * the engine, so a step of the clock moves the start with it. longestWait is the farthest a start of the
         * slot lies ahead when it is chosen.
         */
        [[nodiscard]] Wait queueIdleUntil(iqdmasync& dma, std::chrono::system_clock::time_point start,
                                          std::chrono::system_clock::duration longestWait) {
            std::vector<std::complex<float>> block(DMA_BLOCK_SAMPLES, CARRIER_OFF_SAMPLE);
            while (running.load(std::memory_order_relaxed) != 0) {
                const auto ahead{start - std::chrono::system_clock::now()};
                if (ahead > longestWait) {
                    return Wait::SteppedBack;
                }
                const int64_t queued{int64_t{DMA_FIFO_SIZE} - dma.GetBufferAvailable()};
                const int64_t remaining{std::llround(std::chrono::duration<double>(ahead).count() * SAMPLE_RATE) -
                                        queued};
                if (remaining < 0) {
                    return Wait::Passed;
                }
                const int64_t count{std::min<int64_t>(remaining, static_cast<int64_t>(block.size()))};
                // SetIQSamples blocks until the block is in the ring, so the loop runs at the pace of the engine.
                dma.SetIQSamples(block.data(), static_cast<std::size_t>(count), DEFAULT_HARMONIC);
                if (count == remaining) {
                    return Wait::Reached;
                }
            }
            return Wait::Stopped;
        }

        /**
         * @brief Queue the waveform at the full pad drive, block by block, until a stop is requested.
         * @return False if a stop was requested.
         */
        [[nodiscard]] bool queueWaveform(iqdmasync& dma, rpitx::clock::PllStepFeedback<clkgpio>& stepFeedback,
                                         const std::vector<float>& waveform, uint32_t offset) {
            std::vector<float> deviations(DMA_BLOCK_SAMPLES);
            std::vector<std::complex<float>> block(DMA_BLOCK_SAMPLES);
            for (std::size_t first{0}; first < waveform.size() && running.load(std::memory_order_relaxed) != 0;
                 first += DMA_BLOCK_SAMPLES) {
                const std::size_t count{std::min(DMA_BLOCK_SAMPLES, waveform.size() - first)};
                for (std::size_t i{0}; i < count; ++i) {
                    deviations[i] = static_cast<float>(offset) + waveform[first + i];
                }
                stepFeedback.apply(std::span{deviations.data(), count});
                for (std::size_t i{0}; i < count; ++i) {
                    block[i] = {deviations[i], CARRIER_ON_LEVEL};
                }
                dma.SetIQSamples(block.data(), count, DEFAULT_HARMONIC);
            }
            return running.load(std::memory_order_relaxed) != 0;
        }

        /**
         * @brief Time of day of time in UTC, as HH:MM:SS.mmm.
         */
        [[nodiscard]] std::string utcTimeOfDay(std::chrono::system_clock::time_point time) {
            const std::chrono::hh_mm_ss timeOfDay{
                std::chrono::floor<std::chrono::milliseconds>(time - std::chrono::floor<std::chrono::days>(time))};
            std::ostringstream text;
            text << std::setfill('0') << std::setw(2) << timeOfDay.hours().count() << ':' << std::setw(2)
                 << timeOfDay.minutes().count() << ':' << std::setw(2) << timeOfDay.seconds().count() << '.'
                 << std::setw(3) << timeOfDay.subseconds().count();
            return text.str();
        }

        /**
         * @brief Starts of the periods of slot within a minute, in seconds (e.g. "0 and 30 s").
         */
        [[nodiscard]] std::string slotSeconds(const TimeSlot& slot) {
            std::string seconds;
            for (int period{slot.phase}; period < PERIODS_PER_MINUTE; period += slot.interval) {
                if (seconds.empty() == false) {
                    seconds += period + slot.interval >= PERIODS_PER_MINUTE ? " and " : ", ";
                }
                seconds += std::to_string(period * static_cast<int>(PERIOD.count()));
            }
            return seconds + " s";
        }

    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
    }

    std::chrono::system_clock::time_point nextStart(const TimeSlot& slot,
                                                    std::chrono::system_clock::time_point earliest) {
        // Periods of the system clock, which counts UTC from 00:00:00 of 1 January 1970.
        const auto sinceStart{earliest.time_since_epoch() - START_DELAY};
        auto period{sinceStart / PERIOD};
        if (period * PERIOD < sinceStart) {
            ++period;
        }
        period += (slot.phase - (period % slot.interval) + slot.interval) % slot.interval;
        return std::chrono::system_clock::time_point{
            std::chrono::duration_cast<std::chrono::system_clock::duration>(period * PERIOD + START_DELAY)};
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], Ft8Parameters& params) {
        CLI::App app{"FT8 transmitter (text message -> librpitx iqdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq",
                       transmissionFrequencyText,
                       "Frequency in Hz a receiver is tuned to in USB mode: the dial frequency, e.g. 14074000")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        std::string message;
        app.add_option(
               "--message",
               message,
               "Message to transmit (quote multi-word strings, e.g. --message \"CQ Q0CAL JN06\"), letters are sent "
               "in upper case: two callsigns with or without /P or /R, or CQ (also followed by three digits or up "
               "to four letters, e.g. CQ DX), DE or QRZ and such a callsign, then a 4-character grid with or "
               "without R, a report from -50 to +50 with or without R in front (e.g. -05, R+10), RRR, RR73, 73 or "
               "nothing; a callsign of up to 11 characters and one in angle brackets, which is sent as its hash "
               "and printed once receivers know it, then RRR, RR73, 73 or nothing; CQ and a callsign of up to 11 "
               "characters; up to 18 hexadecimal digits (telemetry); or free text of up to " +
                   std::to_string(MAX_FREE_TEXT_LENGTH) +
                   " letters, digits, spaces and + - . / ?. A message receivers would not print as written is "
                   "refused")
            ->required();
        app.add_option("--offset",
                       params.offset,
                       "Audio frequency in Hz of the lowest tone, at which a receiver in USB mode hears the signal, " +
                           std::to_string(params.offset) + " by default")
            ->transform(rpitx::cli::validators::decimalDigits())
            ->check(CLI::Range(MIN_OFFSET_HZ, MAX_OFFSET_HZ));

        // The --slot values and the starts of their periods come from the slot table.
        std::vector<std::string> slotNames;
        std::string slotList;
        for (const TimeSlot& slot: TIME_SLOTS) {
            slotNames.emplace_back(slot.name);
            slotList += (slotList.empty() ? "" : " | ") + slotNames.back() + " (" + slotSeconds(slot) + ")";
        }
        std::string slotName{params.slot->name};
        // IsMember replaces the value with the spelling of the table; its description is
        // overridden because the option description already lists the values.
        app.add_option("--slot",
                       slotName,
                       "Periods of " + std::to_string(PERIOD.count()) +
                           " s of every minute of the system clock to transmit in, " + slotName +
                           " by default: " + slotList)
            ->transform(CLI::IsMember(slotNames, CLI::ignore_case).description(""));
        app.add_flag("--loop", params.loop, "Transmit the message in every period of --slot until a stop signal");

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        params.message = normalizeMessage(message);
        if (params.message.empty()) {
            std::cerr << "[ERROR] --message must not be empty!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        params.packed = packMessage(params.message);
        if (params.packed.received.empty()) {
            std::cerr << "[ERROR] --message is not a message FT8 receivers can print!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (params.packed.received != params.message) {
            std::cerr << "[ERROR] --message would be received as \"" << params.packed.received << "\"!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        params.slot = &*std::ranges::find(TIME_SLOTS, slotName, &TimeSlot::name);
        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        Ft8Parameters params;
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

        // Wrap the encoding, DMA construction and the transmission loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use,
        // checkCarrierPll a carrier without a PLL setting and
        // PllStepFeedback a carrier whose tones cross an integer step of the
        // PLL multiplier. A stray throw escaping main would terminate via
        // std::terminate without the destructor of iqdmasync stopping the
        // DMA engine and the clock generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pift8: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, offset=" << params.offset << " Hz, slot=" << params.slot->name << ", message=\""
                      << params.message << "\", type=" << typeName(params.packed.type)
                      << ", transmission_time=" << rpitx::cli::secondsText(TRANSMISSION_SECONDS)
                      << " s, loop=" << (params.loop ? "yes" : "no") << std::endl;

            // The transmissions start at the times of the system clock, which FT8 expects to keep UTC.
            timex clockState{};
            if (ntp_adjtime(&clockState) == TIME_ERROR) {
                std::cerr << "[WARNING] pift8: the system clock is not synchronized, FT8 needs it within 1 s of UTC."
                          << std::endl;
            }

            const std::vector<float> waveform{frequencyWaveform(encodeTones(params.packed.payload))};
            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};

            // One engine for the whole run, its carrier off between the transmissions: the carrier frequency moves
            // for seconds after the clock generator starts.
            iqdmasync dma{params.transmissionFrequency, SAMPLE_RATE, DMA_CHANNEL, DMA_FIFO_SIZE, MODE_FREQ_A};
            // The engine rounds every sample to the frequency step of the PLL; the rounding is carried into the next.
            rpitx::clock::PllStepFeedback<clkgpio> stepFeedback{dma,
                                                                static_cast<float>(params.offset) + MAX_WAVEFORM_HZ};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Slot 0 and the start-up burst of the engine get carrier-off samples.
            rpitx::dma::startTransmission(dma, SAMPLE_RATE, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC);

            // The farthest a start of the slot lies ahead when it is chosen.
            const auto longestWait{params.slot->interval * PERIOD + SETUP_TIME};
            bool sent{false};
            do {
                const auto start{nextStart(*params.slot, std::chrono::system_clock::now() + SETUP_TIME)};
                std::cout << "pift8: next transmission at " << utcTimeOfDay(start) << " UTC" << std::endl;
                const Wait wait{queueIdleUntil(dma, start, longestWait)};
                if (wait == Wait::Stopped) {
                    break;
                }
                // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
                if (wait == Wait::Reached) {
                    rpitx::runtime::reportTransmissionStart("pift8");
                }
                // A step of the system clock, a stopped process or an output that blocks moves the start: the next
                // period is chosen anew.
                if (wait == Wait::Passed || std::chrono::system_clock::now() > start) {
                    std::cerr << "[WARNING] pift8: the start has passed during the wait, the next period is used."
                              << std::endl;
                    continue;
                }
                if (wait == Wait::SteppedBack) {
                    std::cerr << "[WARNING] pift8: the system clock has stepped back during the wait, the next "
                                 "period is used."
                              << std::endl;
                    continue;
                }
                if (queueWaveform(dma, stepFeedback, waveform, params.offset) == false) {
                    break;
                }
                sent = true;
            } while ((params.loop || !sent) && running.load(std::memory_order_relaxed) != 0);

            // The queued samples are transmitted when the message ended, discarded on a stop request.
            rpitx::dma::stopTransmission(
                dma, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC, running.load(std::memory_order_relaxed) != 0);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pift8: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pift8: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pift8
