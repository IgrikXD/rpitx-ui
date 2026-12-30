/**
 * @file pisstv.cpp
 * @brief Slow-scan television (SSTV) transmitter implementation.
 *
 * Transmits a color picture in one of the Martin M1 / M2, Scottie S1 / S2,
 * Robot 36 / 72 and PD-90 / 120 / 180 modes. The picture is read as a binary
 * PPM (P6) image of the picture size of the mode from a file or from stdin.
 * SSTV is a sequence of audio tones sent over single sideband, so every tone
 * is transmitted as the carrier shifted above the requested frequency by the
 * frequency of the tone: the tones drive librpitx::ngfmdmasync directly, and
 * a receiver tuned to the requested frequency in USB mode gets them back.
 * Transmission ends with the picture (or runs forever when --loop is set), or
 * on a stop signal.
 *
 * @note Usage: pisstv --freq <Hz> [--ppm <ppm>] (--image <path> | --stdin) [--mode <name>] [--loop] [-h | --help]
 *   - --freq      Carrier frequency in Hz, the frequency a receiver is tuned to in USB mode
 *   - --ppm       Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --image     Path to the picture (binary PPM, P6)
 *   - --stdin     Read the picture from stdin (pipe-friendly; --loop unsupported)
 *   - --mode      SSTV mode: martin-m1 (default) | martin-m2 | scottie-s1 | scottie-s2 |
 *                 robot-36 | robot-72 | pd-90 | pd-120 | pd-180
 *   - --loop      Retransmit the picture on EOF
 *   - -h, --help  Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 13.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pisstv.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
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
#include "pll_step_feedback.h"
#include "pnm_reader.h"
#include "realtime_scheduling.h"
#include "sstv_encoder.h"
#include "stop_signals.h"
#include "tone_sampler.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pisstv {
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
         * @brief Read the picture rows of one pass of the timing sequence, rowSize bytes each.
         * @return Ok, or the status of the first row that could not be read.
         */
        [[nodiscard]] rpitx::image::PnmReadStatus readSequenceRows(rpitx::image::PnmReader& reader,
                                                                   std::span<std::uint8_t> rows, std::size_t rowSize) {
            for (std::size_t offset{0}; offset < rows.size(); offset += rowSize) {
                const auto status{reader.readRow(rows.subspan(offset, rowSize))};
                if (status != rpitx::image::PnmReadStatus::Ok) {
                    return status;
                }
            }
            return rpitx::image::PnmReadStatus::Ok;
        }

        /**
         * @brief Send the rows of the picture that are left, one pass of the timing sequence at a time, until a stop
         *        is requested.
         * @param transmit Queues the tones in the DMA engine and empties the list.
         * @return false when a row cannot be read.
         */
        template <typename Transmit>
        [[nodiscard]] bool sendPictureRows(rpitx::image::PnmReader& reader, const SstvMode& mode,
                                           std::span<std::uint8_t> rows, std::size_t rowSize, std::vector<Tone>& tones,
                                           const Transmit& transmit) {
            while (reader.rowsRemaining() > 0 && running.load(std::memory_order_relaxed) != 0) {
                if (readSequenceRows(reader, rows, rowSize) != rpitx::image::PnmReadStatus::Ok) {
                    // A stop request may have ended a read that waited for its producer.
                    return running.load(std::memory_order_relaxed) == 0;
                }
                appendSequence(mode, rows, tones);
                transmit();
            }
            return true;
        }
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::image::PnmReadStatus readPictureHeader(rpitx::image::PnmReader& reader, const SstvMode& mode) {
        const auto status{reader.readHeader()};
        if (status == rpitx::image::PnmReadStatus::Error) {
            std::cerr << "[ERROR] pisstv: " << reader.lastError() << std::endl;
            return status;
        }

        const rpitx::image::PnmHeader& header{reader.header()};
        if (status == rpitx::image::PnmReadStatus::Ok && (header.width != mode.width || header.height != mode.height)) {
            std::cerr << "[ERROR] pisstv: the picture is " << header.width << "x" << header.height << ", --mode "
                      << mode.name << " transmits " << mode.width << "x" << mode.height << " pictures." << std::endl;
            return rpitx::image::PnmReadStatus::Error;
        }
        return status;
    }

    rpitx::image::PnmReadStatus readNextPictureHeader(rpitx::image::PnmReader& reader, const SstvMode& mode,
                                                      bool loop) {
        const auto status{readPictureHeader(reader, mode)};
        if (status != rpitx::image::PnmReadStatus::End || loop == false) {
            return status;
        }
        if (reader.rewind() == false) {
            std::cerr << "[ERROR] pisstv: " << reader.lastError() << std::endl;
            return rpitx::image::PnmReadStatus::Error;
        }
        return readPictureHeader(reader, mode);
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SstvParameters& params) {
        CLI::App app{"Slow-scan television transmitter (PPM picture -> librpitx ngfmdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq",
                       transmissionFrequencyText,
                       "Carrier frequency in Hz, the frequency a receiver is tuned to in USB mode")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        // --image and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "Picture input source (exactly one is required)")};
        inputGroup
            ->add_option(
                "--image", params.imagePath, "Input picture path (binary PPM, P6, of the picture size of the mode)")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag(
            "--stdin", params.useStdin, "Read the picture from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Retransmit the picture on EOF (requires --image)");

        // The --mode values and the picture size of every mode come from the mode table.
        std::vector<std::string> modeNames;
        std::string modeList;
        for (const SstvMode& mode: SSTV_MODES) {
            modeNames.emplace_back(mode.name);
            modeList += (modeList.empty() ? "" : " | ") + modeNames.back() + " (" + std::to_string(mode.width) + "x" +
                        std::to_string(mode.height) + ")";
        }
        std::string modeName{params.mode->name};
        // IsMember replaces the value with the spelling of the table; its description is
        // overridden because the option description already lists the values.
        app.add_option("--mode", modeName, "SSTV mode and its picture size, " + modeName + " by default: " + modeList)
            ->transform(CLI::IsMember(modeNames, CLI::ignore_case).description(""));

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop rewinds the input at EOF, which stdin cannot do.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        params.mode = &*std::ranges::find(SSTV_MODES, modeName, &SstvMode::name);
        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        SstvParameters params;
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

        const SstvMode& mode{*params.mode};

        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        auto reader{rpitx::image::makePnmReader(rpitx::image::PnmFormat::Pixmap, params.useStdin, params.imagePath)};
        if (reader == nullptr) {
            return 1;
        }
        if (params.loop && reader->seekable() == false) {
            std::cerr << "[ERROR] Image source is not seekable; Loop is unsupported on this input." << std::endl;
            return 1;
        }

        // The first header is read before the DMA is set up, so a bad picture never reaches the hardware.
        auto status{readPictureHeader(*reader, mode)};
        if (status == rpitx::image::PnmReadStatus::End) {
            std::cerr << "[ERROR] pisstv: no PPM image found in the input." << std::endl;
        }
        if (status != rpitx::image::PnmReadStatus::Ok) {
            return 1;
        }

        // Wrap DMA construction and the transmission loop in a try / catch:
        // applyCrystalError refuses a crystal error file it cannot use,
        // checkCarrierPll a carrier without a PLL setting,
        // PllStepFeedback a carrier whose tones cross an integer step of the
        // PLL multiplier, and appendSequence / PnmReader throw on contract
        // violations. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ngfmdmasync stopping the
        // DMA engine and the clock generator.
        try {
            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pisstv: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError) << " ppm, mode=" << mode.name
                      << ", format=" << reader->description()
                      << ", picture_time=" << rpitx::cli::secondsText(pictureTimeMs(mode) / 1000.0)
                      << " s, loop=" << (params.loop ? "yes" : "no") << std::endl;

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            ngfmdmasync dma{params.transmissionFrequency, SAMPLE_RATE, DMA_CHANNEL, DMA_FIFO_SIZE};
            // The engine rounds every sample to the frequency step of the PLL; the rounding is carried into the next.
            rpitx::clock::PllStepFeedback<clkgpio> stepFeedback{dma, WHITE_HZ};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pisstv");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, SAMPLE_RATE, IDLE_DEVIATION_HZ);

            ToneSampler sampler{SAMPLE_RATE};
            std::vector<Tone> tones;
            std::vector<float> samples;
            const std::size_t rowSize{static_cast<std::size_t>(mode.width) * reader->samplesPerPixel()};
            std::vector<std::uint8_t> rows(rowSize * static_cast<std::size_t>(rowsPerSequence(mode)));

            // Queue the tones in the DMA engine block by block, until a stop is requested, and empty the list.
            const auto transmit{[&dma, &sampler, &stepFeedback, &tones, &samples] {
                samples.clear();
                sampler.append(tones, samples);
                tones.clear();
                for (std::size_t offset{0}; offset < samples.size() && running.load(std::memory_order_relaxed) != 0;
                     offset += DMA_BLOCK_SAMPLES) {
                    const auto block{
                        std::span{samples}.subspan(offset, std::min(DMA_BLOCK_SAMPLES, samples.size() - offset))};
                    stepFeedback.apply(block);
                    // SetFrequencySamples blocks until the block is in the DMA FIFO (see
                    // ngfmdmasync.cpp upstream), so no manual pacing is needed here.
                    dma.SetFrequencySamples(block.data(), block.size());
                }
            }};

            while (status == rpitx::image::PnmReadStatus::Ok && running.load(std::memory_order_relaxed) != 0) {
                appendCalibrationHeader(mode, tones);
                transmit();

                if (sendPictureRows(*reader, mode, rows, rowSize, tones, transmit) == false) {
                    std::cerr << "[ERROR] pisstv: " << reader->lastError() << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }

                // The carrier is unmodulated between two pictures, also while the next one is awaited.
                tones.push_back({.frequency = IDLE_DEVIATION_HZ, .durationMs = PICTURE_GAP_MS});
                transmit();

                // Stop before the next header: reading it could block on stdin.
                if (running.load(std::memory_order_relaxed) == 0) {
                    break;
                }
                status = readNextPictureHeader(*reader, mode, params.loop);
            }
            if (status == rpitx::image::PnmReadStatus::Error) {
                rpitx::dma::stopEngine(dma);
                return 1;
            }

            // The queued tones are transmitted when the input ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, IDLE_DEVIATION_HZ, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pisstv: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pisstv: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pisstv
