/**
 * @file pimorse.cpp
 * @brief Morse code CW OOK transmitter implementation.
 *
 * Converts a text message to Morse code and transmits it as on-off keying (OOK)
 * at the specified RF frequency and words-per-minute rate. Transmission ends with
 * the message, or after the character in progress on a stop signal.
 *
 * @note Usage: pimorse --freq <Hz> [--ppm <ppm>] --wpm <value> --message "<text>" [-h | --help]
 *   - --freq      Carrier frequency in Hz
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --wpm       Speed in words per minute (1 - 200)
 *   - --message   Message to encode and transmit in the characters of the Morse code table (quote multi-word strings)
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pimorse.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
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

namespace pimorse {
    namespace {
        /**
         * @brief Samples by which every DMA chain of ookburst after the first starts late.
         *
         * The pacing FIFO still holds PCM_FIFO_DEPTH samples of the previous chain, and the
         * fill block of the new one adds one.
         */
        constexpr std::size_t CHAIN_START_SAMPLES{rpitx::dma::PCM_FIFO_DEPTH + 1};
        static_assert(CHAIN_START_SAMPLES <= OOK_UPSAMPLE,
                      "the trimmed samples must lie in the silent last symbol of a character");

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

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PimorseParameters& params) {
        CLI::App app{"Morse code CW OOK transmitter"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        app.add_option("--wpm", params.wpm, "Speed in words per minute")
            ->required()
            ->check(rpitx::cli::validators::positiveFiniteFloat())
            ->check(CLI::Range(MIN_WPM, MAX_WPM));
        app.add_option(
               "--message",
               params.message,
               "Message to encode and transmit (quote multi-word strings, e.g. --message \"CQ CQ DE RPITX-UI\") in "
               "the characters of the Morse code table: Latin letters, digits, space and "
               "! \" ' ( ) + , - . / : ; = ? @")
            ->required();

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        if (params.message.empty()) {
            std::cerr << "[ERROR] --message must not be empty!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (std::ranges::any_of(params.message,
                                [](char ch) { return rpitx::morse::charToMorse(ch) == std::nullopt; })) {
            std::cerr << "[ERROR] --message must contain only characters of the Morse code table!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    std::vector<std::string> encodeMessage(std::string_view message) {
        std::vector<std::string> characters;
        for (std::size_t i{0}; i < message.size(); ++i) {
            const auto morse{rpitx::morse::charToMorse(message[i]).value()};
            auto cw{rpitx::morse::morseToCw(morse)};
            std::cout << "pimorse: message[" << std::setw(2) << std::setfill('0') << i << "]=\""
                      << static_cast<char>(std::toupper(static_cast<unsigned char>(message[i]))) << "\", morse=\""
                      << morse << "\", cw=" << cw << std::endl;
            characters.push_back(std::move(cw));
        }

        return characters;
    }

    void renderCharacter(std::string_view cw, bool followed, std::vector<unsigned char>& samples) {
        samples.clear();
        for (const char c: cw) {
            samples.insert(samples.end(), OOK_UPSAMPLE, static_cast<unsigned char>(c != '0'));
        }
        // The chain of the next character starts late, so the gap behind this one is shortened by as much.
        if (followed) {
            samples.resize(samples.size() - CHAIN_START_SAMPLES);
        }
    }

    void sendCwOok(uint64_t transmissionFrequency, float symbolRate, const std::vector<std::string>& characters) {
        std::size_t longestCharacterSymbols{0};
        for (const auto& cw: characters) {
            longestCharacterSymbols = std::max(longestCharacterSymbols, cw.size());
        }
        if (longestCharacterSymbols == 0) {
            return;
        }

        // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
        rpitx::clock::checkCarrierPll(transmissionFrequency);
        // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
        const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
        // ookburst keys every value for one sample (upsample 1); renderCharacter renders the samples of a character.
        const std::size_t maxSamples{longestCharacterSymbols * OOK_UPSAMPLE};
        ookburst ook{transmissionFrequency, pacingRate(symbolRate), DMA_CHANNEL, static_cast<uint32_t>(maxSamples)};

        // One DMA chain per character: SetSymbols returns once it is sent, so a stop request ends the message there.
        std::vector<unsigned char> samples;
        samples.reserve(maxSamples);
        // Guard process: releases the hardware when the transmitter is killed or crashes.
        const rpitx::runtime::TransmitterGuard guard{ook, loopGains};
        // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
        rpitx::runtime::reportTransmissionStart("pimorse");
        for (std::size_t index{0}; index < characters.size(); ++index) {
            if (running.load(std::memory_order_relaxed) == 0) {
                break;
            }
            renderCharacter(characters[index], index + 1 < characters.size(), samples);
            ook.SetSymbols(samples.data(), static_cast<uint32_t>(samples.size()));
        }
    }

    int run(int argc, char* argv[]) {
        PimorseParameters params;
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

        // Real-time scheduling: start the DMA chain of every character in time while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        std::cout << "pimorse: message=\"" << params.message << "\"" << std::endl;

        const auto characters{encodeMessage(params.message)};
        const auto symbolRate{params.wpm / rpitx::morse::WPM_TO_SYMBOL_RATE_DIVISOR};
        // On air every symbol lasts OOK_UPSAMPLE samples at the pacing rate, the late chain starts included.
        std::size_t symbolCount{0};
        for (const auto& cw: characters) {
            symbolCount += cw.size();
        }
        const double transmissionSeconds{static_cast<double>(symbolCount * OOK_UPSAMPLE) / pacingRate(symbolRate)};

        // Wrap the OOK setup in a try / catch: applyCrystalError refuses a
        // crystal error file it cannot use and checkCarrierPll a carrier without
        // a PLL setting with an exception. A stray throw escaping main would
        // terminate via std::terminate without the destructor of ookburst
        // stopping the clock generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pimorse: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, wpm=" << rpitx::cli::decimalText(params.wpm)
                      << ", transmission_time=" << rpitx::cli::secondsText(transmissionSeconds) << " s" << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            sendCwOok(params.transmissionFrequency, symbolRate, characters);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pimorse: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pimorse: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pimorse
