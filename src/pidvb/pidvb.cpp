/**
 * @file pidvb.cpp
 * @brief Digital television (DVB-S / DVB-S2) transmitter implementation.
 *
 * Transmits an MPEG transport stream in the QPSK modulation of DVB-S (EN 300 421)
 * or DVB-S2 (EN 302 307-1, short frames). The stream is read as 188-byte packets
 * from a file or from stdin; where stdin is late, null packets take the place of
 * its packets. The stream needs the bit rate that the symbol rate and the code
 * rate leave for it: the start-up line states it.
 *
 * The carrier is a clock output with a fixed amplitude, and its frequency is all
 * that librpitx::ngfmdmasync can set. Every symbol is therefore sent as one
 * frequency sample that turns the carrier by the phase step between two symbols,
 * so the DMA sample rate is the symbol rate.
 * Transmission ends with the input (or runs forever when --loop is set), or on a
 * stop signal.
 *
 * @note Usage: pidvb --freq <Hz> [--ppm <ppm>] (--ts <path> | --stdin) [--mode dvb-s|dvb-s2] [--fec <code rate>]
 *               [--symbol-rate <symbols/s>] [--loop] [-h | --help]
 *   - --freq         Carrier frequency in Hz, the centre of the signal
 *   - --ppm          Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --ts           Path to the MPEG transport stream (188-byte packets)
 *   - --stdin        Read the transport stream from stdin (pipe-friendly; --loop unsupported)
 *   - --mode         Standard: dvb-s (default) | dvb-s2 (QPSK, short frames)
 *   - --fec          Code rate of the error correction: 1/2 by default
 *   - --symbol-rate  Symbol rate in symbols per second: 125000 by default
 *   - --loop         Loop the file (replay from the start on EOF)
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pidvb.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "dvbs2_encoder.h"
#include "dvbs_encoder.h"
#include "pll_loop_gains.h"
#include "qpsk_modulator.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"
#include "ts_source.h"

namespace pidvb {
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
         * @brief Names of the code rates in codeRates, separated by " | ".
         */
        template <typename CodeRates>
        [[nodiscard]] std::string codeRateList(const CodeRates& codeRates) {
            std::string list;
            for (const auto& codeRate: codeRates) {
                list += (list.empty() ? "" : " | ") + std::string{codeRate.name};
            }
            return list;
        }

        /**
         * @brief Construct an encoder for the code rate named fec, or nullptr when codeRates does not have it.
         */
        template <typename Encoder, typename CodeRates>
        [[nodiscard]] std::unique_ptr<DvbEncoder> makeEncoderFor(const CodeRates& codeRates, std::string_view fec) {
            const auto* const codeRate{std::ranges::find(codeRates, fec, &CodeRates::value_type::name)};
            return codeRate == codeRates.end() ? nullptr : std::make_unique<Encoder>(*codeRate);
        }

        /**
         * @brief Construct the channel encoder of a mode for a code rate.
         * @param fec --fec value.
         * @return Encoder, or nullptr when the mode does not have the code rate.
         */
        [[nodiscard]] std::unique_ptr<DvbEncoder> makeEncoder(DvbMode mode, std::string_view fec) {
            // No default branch: DvbMode is closed-set, so -Wswitch flags any future
            // enumerator that forgets to update this dispatch.
            switch (mode) {
                case DvbMode::DvbS:
                    return makeEncoderFor<DvbsEncoder>(DVBS_CODE_RATES, fec);
                case DvbMode::DvbS2:
                    return makeEncoderFor<Dvbs2Encoder>(DVBS2_CODE_RATES, fec);
            }
            return nullptr;
        }

        /**
         * @brief Let the write of a frequency sample itself wait for the pacing FIFO instead of the write behind it.
         *
         * The engine feeds the FIFO behind every frequency sample and loads the control block of the next one only
         * then, so a slow memory access delays the sample. Every sample holds its frequency longer or shorter by that
         * delay, which leaves the carrier at a wrong phase for good. With the sample loaded ahead and only its write
         * waiting for the FIFO, the delay of an access costs no phase as long as it is shorter than a symbol.
         */
        void paceFrequencySamples(ngfmdmasync& dma) {
            constexpr uint32_t PACED_BY_FIFO{BCM2708_DMA_D_DREQ | BCM2708_DMA_PER_MAP(DREQ_PCM_TX)};
            for (std::size_t sample{0}; sample < dma.buffersize; ++sample) {
                // Control blocks of a sample: the write of the PLL fraction and the word for the pacing FIFO.
                dma.cbarray[2 * sample].info |= PACED_BY_FIFO;
                dma.cbarray[(2 * sample) + 1].info &= ~PACED_BY_FIFO;
            }
        }
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], DvbParameters& params) {
        CLI::App app{"Digital television transmitter (MPEG transport stream -> librpitx ngfmdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz, the centre of the signal")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        // --ts and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "Transport stream input source (exactly one is required)")};
        inputGroup->add_option("--ts", params.tsPath, "Input MPEG transport stream path (188-byte packets)")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag(
            "--stdin", params.useStdin, "Read the transport stream from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Loop the input on EOF (requires --ts)");

        // IsMember replaces the value with the spelling of the table; its description is
        // overridden because the option description already lists the values.
        const std::vector<std::string> modeNames{MODE_NAMES.begin(), MODE_NAMES.end()};
        std::string mode{modeName(params.mode)};
        app.add_option("--mode", mode, "Standard: dvb-s (default) | dvb-s2 (QPSK, short frames)")
            ->transform(CLI::IsMember(modeNames, CLI::ignore_case).description(""));
        app.add_option("--fec",
                       params.fec,
                       "Code rate of the error correction, " + params.fec + " by default; dvb-s: " +
                           codeRateList(DVBS_CODE_RATES) + "; dvb-s2: " + codeRateList(DVBS2_CODE_RATES));
        app.add_option("--symbol-rate",
                       params.symbolRate,
                       "Symbol rate in symbols per second, " + std::to_string(DEFAULT_SYMBOL_RATE) + " by default")
            ->transform(rpitx::cli::validators::decimalDigits())
            ->check(CLI::Range(MIN_SYMBOL_RATE, MAX_SYMBOL_RATE));

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop rewinds the input at EOF, which stdin cannot do.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        params.mode = static_cast<DvbMode>(std::ranges::find(modeNames, mode) - modeNames.begin());
        if (makeEncoder(params.mode, params.fec) == nullptr) {
            std::cerr << "[ERROR] --fec " << params.fec << " is not a code rate of " << mode << "!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        DvbParameters params;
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

        const auto symbolRate{static_cast<uint32_t>(params.symbolRate)};
        const uint32_t fifoSize{symbolRate / DMA_FIFO_RATE_DIVISOR};

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        const auto source{makeTsSource(params.useStdin, params.tsPath)};
        if (source == nullptr) {
            return 1;
        }
        // The first packet is awaited before the DMA is set up, so an input without one never reaches the hardware.
        TsPacket packet{};
        auto status{source->read(packet, true)};
        if (status == TsReadStatus::Error) {
            std::cerr << "[ERROR] pidvb: " << source->lastError() << std::endl;
            return 1;
        }
        if (status == TsReadStatus::End) {
            std::cerr << "[ERROR] pidvb: the input holds no transport stream packet." << std::endl;
            return 1;
        }

        // Wrap encoder and DMA construction and the transmission loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use, and
        // checkCarrierPll and fitCarrierPll refuse a carrier with an exception. A
        // stray throw escaping main would terminate via std::terminate without the
        // destructor of ngfmdmasync stopping the DMA engine and the clock generator.
        try {
            const auto encoder{makeEncoder(params.mode, params.fec)};
            QpskModulator modulator{symbolRate};

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pidvb: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, mode=" << modeName(params.mode) << ", fec=" << params.fec
                      << ", symbol_rate=" << symbolRate
                      << " symbols/s, bit_rate=" << std::lround(encoder->bitsPerSymbol() * symbolRate)
                      << " bit/s, format=" << (params.useStdin ? "stdin / " : "")
                      << "MPEG-TS, loop=" << (params.loop ? "yes" : "no") << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            ngfmdmasync dma{params.transmissionFrequency, symbolRate, DMA_CHANNEL, fifoSize};
            // Where an integer step lies in the modulated band, choose the PLL divider for the band.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, modulator.maxDeviation());
            paceFrequencySamples(dma);
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pidvb");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, symbolRate, IDLE_DEVIATION_HZ);

            std::vector<uint8_t> symbols;
            std::vector<float> deviations;
            // Queue the symbols a packet completes in the DMA engine block by block, until a stop is requested.
            const auto transmit{[&](const TsPacket& nextPacket) {
                symbols.clear();
                encoder->encode(nextPacket, symbols);
                deviations.clear();
                modulator.modulate(symbols, deviations);
                const std::size_t blockSize{fifoSize / DMA_FIFO_BLOCKS};
                for (std::size_t offset{0}; offset < deviations.size() && running.load(std::memory_order_relaxed) != 0;
                     offset += blockSize) {
                    // SetFrequencySamples blocks until the block is in the DMA FIFO (see
                    // ngfmdmasync.cpp upstream), so no manual pacing is needed here.
                    dma.SetFrequencySamples(deviations.data() + offset,
                                            std::min(blockSize, deviations.size() - offset));
                }
            }};

            // Fill at least a number of symbols with whole null packets, until a stop is requested.
            const auto transmitNullPackets{[&](double symbolCount) {
                const double packetSymbols{8.0 * TS_PACKET_SIZE / encoder->bitsPerSymbol()};
                const auto packets{static_cast<std::size_t>(std::ceil(symbolCount / packetSymbols))};
                for (std::size_t packet{0}; packet < packets && running.load(std::memory_order_relaxed) != 0;
                     ++packet) {
                    transmit(NULL_PACKET);
                }
            }};

            transmitNullPackets(params.mode == DvbMode::DvbS ? DVBS_LEAD_SYMBOLS : DVBS2_LEAD_SECONDS * symbolRate);
            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == TsReadStatus::End && params.loop && source->rewind()) {
                    status = source->read(packet);
                }
                // Also the end of a looped file that was emptied meanwhile.
                if (status == TsReadStatus::End) {
                    break;
                }
                if (status == TsReadStatus::Error) {
                    std::cerr << "[ERROR] pidvb: " << source->lastError() << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }
                transmit(status == TsReadStatus::Packet ? packet : NULL_PACKET);
                status = source->read(packet);
            }
            transmitNullPackets(TAIL_SYMBOLS);

            // The queued symbols are transmitted when the input ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, IDLE_DEVIATION_HZ, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pidvb: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pidvb: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pidvb
