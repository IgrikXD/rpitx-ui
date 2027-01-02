/**
 * @file pipocsag.cpp
 * @brief POCSAG pager transmitter implementation.
 *
 * Calls a pager in the POCSAG code (ITU-R M.584-2, Radio-paging code No. 1): a
 * preamble and batches of codewords that carry the address of the pager and,
 * unless the call is tone-only, a numeric or an alphanumeric message. The bits
 * are sent as frequency shift keying at 512, 1200 or 2400 bit/s with the two
 * tones 4.5 kHz to either side of the requested frequency: a 0 above it and a
 * 1 below it, or the other way round with --invert. Transmission ends with the
 * last batch, or on a stop signal.
 *
 * @note Usage: pipocsag --freq <Hz> [--ppm <ppm>] --address <address> [--message "<text>"]
 *               [--type alphanumeric|numeric|tone-only] [--function a|b|c|d] [--mode 512|1200|2400]
 *               [--invert] [-h | --help]
 *   - --freq      Carrier frequency in Hz, the centre of the two tones
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --address   Pager address (RIC) in decimal notation
 *   - --message   Message to transmit (quote multi-word strings); none for a tone-only call
 *   - --type      Message type: alphanumeric (default) | numeric | tone-only
 *   - --function  Function A - D of the pager: a (default with --type numeric or tone-only) | b | c |
 *                 d (default with --type alphanumeric)
 *   - --mode      POCSAG mode, the bit rate in bit/s: 512 (default) | 1200 | 2400
 *   - --invert    Swap the two tones for a pager that decodes the inverted polarity
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pipocsag.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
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

namespace pipocsag {
    namespace {
        /**
         * @brief Parse a pager address written in decimal notation.
         *
         * Pager addresses are commonly written with leading zeros, which the integer
         * conversion of CLI11 would read as an octal prefix.
         *
         * @return Address, or std::nullopt if text is not a decimal number of 32 bits.
         */
        [[nodiscard]] std::optional<uint32_t> parseAddress(std::string_view text) noexcept {
            uint32_t address{};
            const auto* const last{text.data() + text.size()};
            if (const auto [ptr, ec]{std::from_chars(text.data(), last, address)}; ec != std::errc{} || ptr != last) {
                return std::nullopt;
            }
            return address;
        }

        /**
         * @brief Samples of a word at bitRate, the block in which a word goes to the DMA engine.
         */
        [[nodiscard]] constexpr std::size_t wordSamples(uint32_t bitRate) noexcept {
            return static_cast<std::size_t>(WORD_BITS) * (SAMPLE_RATE / bitRate);
        }

        // Before the start librpitx counts the whole ring as free, so a word must not wrap onto the lead.
        static_assert(std::ranges::all_of(POCSAG_MODES,
                                          [](const PocsagModeSpec& mode) {
                                              return wordSamples(mode.bitRate) <
                                                     DMA_FIFO_SIZE -
                                                         rpitx::dma::leadSamples(SAMPLE_RATE, DMA_FIFO_SIZE);
                                          }),
                      "a word must be shorter than the DMA ring without the lead");
    }  // namespace

    void modulateWord(uint32_t word, float oneDeviation, std::span<float> samples) {
        const auto bitSamples{static_cast<std::ptrdiff_t>(samples.size() / WORD_BITS)};
        auto sample{samples.begin()};
        for (int bit{WORD_BITS - 1}; bit >= 0; --bit) {
            sample = std::fill_n(sample, bitSamples, ((word >> bit) & 1U) != 0 ? oneDeviation : -oneDeviation);
        }
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], PocsagParameters& params) {
        CLI::App app{"POCSAG pager transmitter"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz, the centre of the two tones")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        // Addresses a pager can have, as --help and the diagnostic name them.
        const auto frameAddresses{[](uint32_t first) {
            return std::to_string(first) + " - " + std::to_string(first | ((1U << FRAME_BITS) - 1U));
        }};
        const std::string addressRange{"0 - " + std::to_string(MAX_ADDRESS) + ", except " +
                                       frameAddresses(IDLE_ADDRESS) + " and " + frameAddresses(SYNC_ADDRESS) +
                                       " (the addresses of the idle and of the synchronization codeword)"};
        std::string addressText;
        app.add_option("--address", addressText, "Pager address (RIC) in decimal notation: " + addressRange)
            ->required();
        const auto* messageOption{app.add_option(
            "--message",
            params.message,
            "Message to transmit (quote multi-word strings, e.g. --message \"Hello world\"): 7-bit ASCII with "
            "--type alphanumeric, digits, space, U, - and the brackets [ ] or ( ) with --type numeric, none with "
            "--type tone-only")};

        std::string typeName{rpitx::cli::rowOf(MESSAGE_TYPES, params.type).name};
        app.add_option("--type", typeName, "Message type: " + rpitx::cli::valueList(MESSAGE_TYPES, typeName))
            ->type_name("ENUM")
            ->transform(rpitx::cli::validators::nameIn(MESSAGE_TYPES));
        std::string functionName;
        // The default of --function depends on --type: the note of a function names the types it is the default of.
        const auto functionNote{[](const auto& function) {
            std::string types;
            for (const auto& type: MESSAGE_TYPES) {
                if (defaultFunction(type.value) == function.value) {
                    types += (types.empty() ? "default with --type " : " or ") + std::string{type.name};
                }
            }
            return types;
        }};
        const auto* functionOption{app.add_option("--function",
                                                  functionName,
                                                  "Function, the address A - D of the pager: " +
                                                      rpitx::cli::valueList(FUNCTIONS, "", functionNote))
                                       ->type_name("ENUM")
                                       ->transform(rpitx::cli::validators::nameIn(FUNCTIONS))};
        std::string modeName{rpitx::cli::rowOf(POCSAG_MODES, params.mode).name};
        app.add_option("--mode",
                       modeName,
                       "POCSAG mode, the bit rate in bit/s: " + rpitx::cli::valueList(POCSAG_MODES, modeName))
            ->type_name("ENUM")
            ->transform(rpitx::cli::validators::nameIn(POCSAG_MODES));
        app.add_flag("--invert",
                     params.invert,
                     "Swap the two tones (a 1 above the carrier, a 0 below it) for a pager that decodes the "
                     "inverted polarity");

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        const auto address{parseAddress(addressText)};
        if (address == std::nullopt || isPagerAddress(address.value()) == false) {
            std::cerr << "[ERROR] --address must be a pager address in decimal notation: " << addressRange << "!"
                      << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        params.address = address.value();

        params.mode = rpitx::cli::valueNamed(POCSAG_MODES, modeName);
        params.type = rpitx::cli::valueNamed(MESSAGE_TYPES, typeName);

        if (params.type == MessageType::ToneOnly) {
            // A tone-only call carries no message.
            if (messageOption->count() > 0) {
                std::cerr << "[ERROR] --message is not valid with --type tone-only!" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
        } else if (params.message.empty()) {
            std::cerr << "[ERROR] --type " << typeName << " requires a non-empty --message!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        } else if (isEncodable(params.type, params.message) == false) {
            std::cerr << "[ERROR] --message must contain only "
                      << (params.type == MessageType::Numeric ? "digits, spaces, U, - and brackets"
                                                              : "7-bit ASCII characters")
                      << " with --type " << typeName << "!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        params.function = functionOption->count() == 0 ? defaultFunction(params.type)
                                                       : rpitx::cli::valueNamed(FUNCTIONS, functionName);

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        PocsagParameters params;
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

        const PocsagModeSpec mode{rpitx::cli::rowOf(POCSAG_MODES, params.mode)};

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        // A tone-only call carries no message.
        if (params.type != MessageType::ToneOnly) {
            std::cout << "pipocsag: message=\"" << params.message << "\"" << std::endl;
        }

        // Wrap the encoding, DMA construction and the transmission loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use,
        // checkCarrierPll a carrier without a PLL setting and
        // fitCarrierPll a carrier whose tones cross an integer step of the
        // PLL multiplier. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ngfmdmasync stopping the
        // DMA engine and the clock generator.
        try {
            const auto words{encodeTransmission(params.address, params.function, params.type, params.message)};

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pipocsag: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError) << " ppm, mode=" << mode.name
                      << " bit/s, type=" << rpitx::cli::rowOf(MESSAGE_TYPES, params.type).name
                      << ", address=" << params.address
                      << ", function=" << rpitx::cli::rowOf(FUNCTIONS, params.function).name
                      << ", polarity=" << (params.invert ? "inverted" : "normal") << ", transmission_time="
                      << rpitx::cli::secondsText(static_cast<double>(words.size() * WORD_BITS) / mode.bitRate) << " s"
                      << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers();
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            ngfmdmasync dma{params.transmissionFrequency, SAMPLE_RATE, DMA_CHANNEL, DMA_FIFO_SIZE};
            // Where an integer step lies between the two tones, choose the PLL divider for them.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, DEVIATION_HZ);
            // The idle samples around the transmission are the tone of a 1: a word of ones is a message
            // codeword, a word of zeros an address codeword.
            const float oneDeviation{deviationOfOne(params.invert)};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pipocsag");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, SAMPLE_RATE, oneDeviation);

            // Queue the transmission in the DMA engine word by word, until a stop is requested.
            std::vector<float> samples(wordSamples(mode.bitRate));
            for (const uint32_t word: words) {
                if (rpitx::runtime::stopRequested()) {
                    break;
                }
                modulateWord(word, oneDeviation, samples);
                // SetFrequencySamples blocks until the samples are in the DMA FIFO (see
                // ngfmdmasync.cpp upstream), so no manual pacing is needed here.
                dma.SetFrequencySamples(samples.data(), samples.size());
            }

            // The queued words are transmitted when the transmission ended by itself, discarded on a stop request.
            const bool transmissionEnded{rpitx::runtime::stopRequested() == false};
            rpitx::dma::stopTransmission(dma, oneDeviation, transmissionEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pipocsag: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pipocsag: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pipocsag
