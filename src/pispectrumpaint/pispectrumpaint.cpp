/**
 * @file pispectrumpaint.cpp
 * @brief Spectrum painting transmitter implementation.
 *
 * Paints a grayscale picture onto the waterfall of a receiver: every row of
 * the picture is transmitted as a sweep across the requested bandwidth, one
 * pixel per DMA sample, with the pixel brightness selecting the carrier
 * amplitude. The picture is read as a binary PGM (P5) image from a file or
 * from stdin and drives librpitx::iqdmasync in MODE_FREQ_A directly.
 * Transmission ends with the picture (or runs forever when --loop is set), or
 * on a stop signal.
 *
 * @note Usage: pispectrumpaint --freq <Hz> [--ppm <ppm>] --bandwidth <Hz> [--sample-rate <Hz>]
 *               (--image <path> | --stdin) [--loop] [-h | --help]
 *   - --freq         Carrier frequency in Hz
 *   - --ppm          Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --bandwidth    Painted RF bandwidth in Hz
 *   - --sample-rate  DMA sample rate in Hz, one pixel per sample, 10000 by default
 *   - --image        Path to the picture (binary PGM, P5)
 *   - --stdin        Read the picture from stdin (pipe-friendly; --loop unsupported)
 *   - --loop         Repaint the picture on EOF
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 09.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pispectrumpaint.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "pll_loop_gains.h"
#include "pnm_reader.h"
#include "realtime_scheduling.h"
#include "spectrum_painter.h"
#include "stop_signals.h"
#include "transmitter_lock.h"

namespace pispectrumpaint {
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
         * @brief Duration of one picture row in milliseconds.
         */
        [[nodiscard]] double lineTimeMs(int width, int sampleRate) {
            return static_cast<double>(width) * 1000.0 / static_cast<double>(sampleRate);
        }

        /**
         * @brief Rewind the input and read the header of its first picture.
         * @return Status of that header; std::nullopt after a diagnostic when the input cannot be rewound or holds
         *         no picture.
         */
        [[nodiscard]] std::optional<rpitx::image::PnmReadStatus> rewindInput(rpitx::image::PnmReader& reader) {
            if (reader.rewind() == false) {
                std::cerr << "[ERROR] pispectrumpaint: " << reader.lastError() << std::endl;
                return std::nullopt;
            }
            const auto status{reader.readHeader()};
            if (status == rpitx::image::PnmReadStatus::End) {
                std::cerr << "[ERROR] pispectrumpaint: no PGM image found after rewinding the input." << std::endl;
                return std::nullopt;
            }
            return status;
        }

        /**
         * @brief Paint the rows of the current picture that are left, until a stop is requested.
         * @param started Whether the start of the transmission has been reported, set with the first row.
         * @return false when a row cannot be read.
         */
        [[nodiscard]] bool paintRows(iqdmasync& dma, rpitx::image::PnmReader& reader, float bandwidth,
                                     std::span<std::uint8_t> row, std::span<std::complex<float>> rowSamples,
                                     bool& started) {
            // SetIQSamples blocks until the block is in the DMA FIFO (see
            // iqdmasync.cpp upstream), so no manual pacing is needed here.
            while (reader.rowsRemaining() > 0 && running.load(std::memory_order_relaxed) != 0) {
                if (reader.readRow(row) != rpitx::image::PnmReadStatus::Ok) {
                    // A stop request may have ended a read that waited for its producer.
                    return running.load(std::memory_order_relaxed) == 0;
                }
                if (started == false) {
                    std::cout << "pispectrumpaint: transmission started." << std::endl;
                    started = true;
                }
                paintRow(row, bandwidth, rowSamples);
                for (std::size_t offset{0}; offset < rowSamples.size() && running.load(std::memory_order_relaxed) != 0;
                     offset += DMA_BLOCK_SAMPLES) {
                    dma.SetIQSamples(rowSamples.data() + offset,
                                     std::min(DMA_BLOCK_SAMPLES, rowSamples.size() - offset),
                                     DEFAULT_HARMONIC);
                }
            }
            return true;
        }
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SpectrumPaintParameters& params) {
        CLI::App app{"Spectrum painting transmitter (PGM picture -> librpitx iqdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        app.add_option(
               "--bandwidth", params.bandwidth, "Painted RF bandwidth in Hz (the picture width is spread over it)")
            ->required()
            ->check(rpitx::cli::validators::positiveFiniteFloat());
        app.add_option("--sample-rate",
                       params.sampleRate,
                       "DMA sample rate in Hz, one picture pixel per sample, " + std::to_string(DEFAULT_SAMPLE_RATE) +
                           " by default")
            ->transform(rpitx::cli::validators::decimalDigits())
            ->check(CLI::Range(MIN_SAMPLE_RATE, MAX_SAMPLE_RATE));
        // --image and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "Picture input source (exactly one is required)")};
        inputGroup->add_option("--image", params.imagePath, "Input picture path (binary PGM, P5)")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag(
            "--stdin", params.useStdin, "Read the picture from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Repaint the picture on EOF (requires --image)");

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop rewinds the input at EOF, which stdin cannot do.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        if (params.bandwidth > static_cast<float>(MAX_BANDWIDTH)) {
            std::cerr << "[ERROR] --bandwidth (" << rpitx::cli::decimalText(params.bandwidth) << " Hz) must not exceed "
                      << MAX_BANDWIDTH << " Hz!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        if (const auto result{rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency)};
            result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // The painted band spans --freq +- bandwidth / 2 and has to stay above 0 Hz.
        if (params.bandwidth / 2.0 >= static_cast<double>(params.transmissionFrequency)) {
            std::cerr << "[ERROR] --bandwidth (" << rpitx::cli::decimalText(params.bandwidth)
                      << " Hz) must be below twice --freq (" << params.transmissionFrequency
                      << " Hz) so the painted band stays above 0 Hz!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        return rpitx::cli::ParseResult::Ok;
    }

    int run(int argc, char* argv[]) {
        SpectrumPaintParameters params;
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

        auto reader{rpitx::image::makePnmReader(rpitx::image::PnmFormat::Graymap, params.useStdin, params.imagePath)};
        if (reader == nullptr) {
            return 1;
        }
        if (params.loop && reader->seekable() == false) {
            std::cerr << "[ERROR] Image source is not seekable; Loop is unsupported on this input." << std::endl;
            return 1;
        }

        // The first header is read before the DMA is set up, so a bad picture never reaches the hardware.
        switch (reader->readHeader()) {
            case rpitx::image::PnmReadStatus::Ok:
                break;
            case rpitx::image::PnmReadStatus::End:
                std::cerr << "[ERROR] pispectrumpaint: no PGM image found in the input." << std::endl;
                return 1;
            case rpitx::image::PnmReadStatus::Error:
                std::cerr << "[ERROR] pispectrumpaint: " << reader->lastError() << std::endl;
                return 1;
        }

        rpitx::image::PnmHeader announcedHeader{reader->header()};

        // Wrap DMA construction and the painting loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use,
        // checkCarrierPll a carrier without a PLL setting, programCarrierPll
        // a carrier whose band crosses an integer step of the PLL multiplier,
        // and paintRow / PnmReader throw on contract violations. A stray throw
        // escaping main would terminate via std::terminate without the
        // destructor of iqdmasync stopping the DMA engine and the clock
        // generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pispectrumpaint: center=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, bandwidth=" << rpitx::cli::decimalText(params.bandwidth)
                      << " Hz, rate=" << params.sampleRate << " Hz, format=" << reader->description()
                      << ", line_time=" << lineTimeMs(announcedHeader.width, params.sampleRate)
                      << " ms, loop=" << (params.loop ? "yes" : "no") << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            iqdmasync dma{params.transmissionFrequency,
                          static_cast<uint32_t>(params.sampleRate),
                          DMA_CHANNEL,
                          DMA_FIFO_SIZE,
                          MODE_FREQ_A};
            // The constructor chose the PLL divider for the sample rate; the painted band is far wider.
            rpitx::clock::programCarrierPll(dma, params.transmissionFrequency, params.bandwidth / 2.0);

            // Slot 0 and the start-up burst of the engine get carrier-off samples, so the first pixel reaches the air.
            rpitx::dma::startTransmission(
                dma, static_cast<uint32_t>(params.sampleRate), CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC);

            std::vector<std::uint8_t> row;
            std::vector<std::complex<float>> rowSamples;
            auto status{rpitx::image::PnmReadStatus::Ok};
            // The signal starts with the first row, which a producer on stdin may deliver after the header.
            bool started{false};

            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == rpitx::image::PnmReadStatus::End) {
                    if (params.loop == false) {
                        break;
                    }
                    const auto rewound{rewindInput(*reader)};
                    if (rewound == std::nullopt) {
                        rpitx::dma::stopEngine(dma);
                        return 1;
                    }
                    status = *rewound;
                    continue;
                }
                if (status == rpitx::image::PnmReadStatus::Error) {
                    std::cerr << "[ERROR] pispectrumpaint: " << reader->lastError() << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }

                const rpitx::image::PnmHeader& header{reader->header()};
                if (header.width != announcedHeader.width || header.height != announcedHeader.height) {
                    announcedHeader = header;
                    std::cout << "pispectrumpaint: format=" << reader->description()
                              << ", line_time=" << lineTimeMs(header.width, params.sampleRate) << " ms" << std::endl;
                }
                row.resize(static_cast<std::size_t>(header.width));
                rowSamples.resize(static_cast<std::size_t>(header.width));

                if (paintRows(dma, *reader, params.bandwidth, row, rowSamples, started) == false) {
                    std::cerr << "[ERROR] pispectrumpaint: " << reader->lastError() << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }
                // Stop before the next header: skipping the rest of a picture could block on stdin.
                if (running.load(std::memory_order_relaxed) == 0) {
                    break;
                }
                status = reader->readHeader();
            }

            // The queued rows are transmitted when the picture ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pispectrumpaint: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pispectrumpaint: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pispectrumpaint
