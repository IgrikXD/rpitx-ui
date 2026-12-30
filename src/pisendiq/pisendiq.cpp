/**
 * @file pisendiq.cpp
 * @brief IQ transmitter implementation.
 *
 * Transmits a stream of IQ samples around the requested carrier frequency. The
 * samples are read from a stereo sound file (I in the left, Q in the right
 * channel; any format libsndfile supports) or as raw interleaved I / Q samples,
 * from a file or from stdin, resampled when their rate exceeds MAX_DMA_RATE,
 * converted into the frequency deviation and the amplitude level of every
 * sample and handed to librpitx::iqdmasync. Transmission runs until the input
 * ends (or forever when --loop is set), or until a stop signal.
 *
 * @note Usage: pisendiq --freq <Hz> [--ppm <ppm>] (--iq <path> | --stdin) [--format wav|u8|s16|f32|f64]
 *               [--sample-rate <Hz>] [--gain <dB>] [--loop] [-h | --help]
 *   - --freq         Carrier frequency in Hz, the 0 Hz of the IQ samples
 *   - --ppm          Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --iq           Path to the IQ file
 *   - --stdin        Read the IQ samples from stdin (pipe-friendly; --loop unsupported)
 *   - --format       Format of the input: wav (default, a stereo sound file) | u8 | s16 | f32 | f64 (raw samples)
 *   - --sample-rate  Sample rate of raw IQ samples in Hz (a sound file states its own)
 *   - --gain         Gain applied to the IQ samples in dB (0 by default)
 *   - --loop         Loop the IQ file (replay from the start on EOF)
 *   - -h, --help     Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pisendiq.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "audio_pipeline.h"
#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "flush_to_zero.h"
#include "pll_loop_gains.h"
#include "pll_step_feedback.h"
#include "polar_converter.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pisendiq {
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
         * @brief Level of a magnitude in dB relative to full scale, rounded to a tenth.
         */
        [[nodiscard]] double decibels(float magnitude) {
            return std::round(200.0 * std::log10(magnitude)) / 10.0;
        }
    }  // namespace

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SendIqParameters& params) {
        CLI::App app{"IQ transmitter (IQ samples -> librpitx iqdmasync)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz, the 0 Hz of the IQ samples")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        // --iq and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "IQ input source (exactly one is required)")};
        inputGroup->add_option("--iq", params.iqPath, "Input IQ file path")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag(
            "--stdin", params.useStdin, "Read the IQ samples from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Loop the input on EOF (requires --iq)");

        // The --format values come from the format table.
        std::vector<std::string> formatNames;
        std::string formatList;
        for (const IqFormat& format: IQ_FORMATS) {
            formatNames.emplace_back(format.name);
            formatList += (formatList.empty() ? "" : " | ") + formatNames.back();
        }
        std::string formatName{params.format->name};
        // The description of IsMember is overridden because the option description already lists the values.
        app.add_option("--format",
                       formatName,
                       "Format of the input, " + formatName + " by default: " + formatList +
                           " (wav - a stereo sound file in a libsndfile-supported format, I in the left and Q in the "
                           "right channel; the others - raw interleaved I / Q samples, little-endian)")
            ->transform(CLI::IsMember(formatNames, CLI::ignore_case).description(""));
        const auto* sampleRateOption{
            app.add_option("--sample-rate",
                           params.sampleRate,
                           "Sample rate of raw IQ samples in Hz, required with them (a sound file states its own)")
                ->transform(rpitx::cli::validators::decimalDigits())
                ->check(CLI::Range(MIN_INPUT_RATE, MAX_INPUT_RATE))};
        std::string gainText;
        const auto* gainOption{app.add_option(
            "--gain",
            gainText,
            "Gain applied to the IQ samples in dB, 0 by default (a sample at full scale or above it drives the output "
            "at full strength, one below 1/16 of full scale switches the carrier off)")};

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop rewinds the input at EOF, which stdin cannot do.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        if (gainOption->count() > 0) {
            const auto gain{rpitx::cli::parseDecimalNumber(gainText)};
            if (gain == std::nullopt || std::abs(gain.value()) > MAX_GAIN_DB) {
                std::cerr << "[ERROR] --gain must be a decimal number within [" << -MAX_GAIN_DB << ", " << MAX_GAIN_DB
                          << "] dB!" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
            params.gain = gain.value();
        }

        params.format = &*std::ranges::find(IQ_FORMATS, formatName, &IqFormat::name);
        // Only raw samples need their rate stated: the header of a sound file carries it.
        const bool rawSamples{params.format->rawSampleFormat != std::nullopt};
        if (rawSamples && sampleRateOption->count() == 0) {
            std::cerr << "[ERROR] --format " << formatName << " requires --sample-rate <Hz>!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }
        if (rawSamples == false && sampleRateOption->count() > 0) {
            std::cerr << "[ERROR] --sample-rate is only valid with a format of raw samples!" << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        return rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency);
    }

    int run(int argc, char* argv[]) {
        SendIqParameters params;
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

        // Flush-to-zero: keep silent passages out of slow subnormal arithmetic.
        rpitx::runtime::enableFlushToZero();
        // Real-time scheduling: keep the DMA buffer fed while other processes load the CPU.
        rpitx::runtime::enableRealtimeScheduling();

        std::optional<rpitx::audio::RawAudioFormat> rawFormat;
        if (params.format->rawSampleFormat != std::nullopt) {
            rawFormat = rpitx::audio::RawAudioFormat{
                .sampleFormat = params.format->rawSampleFormat.value(),
                .format       = {.channels = IQ_CHANNELS, .sampleRate = params.sampleRate},
            };
        }
        auto source{rpitx::audio::makeAudioSource(params.useStdin, params.iqPath, rawFormat)};
        if (source == nullptr) {
            return 1;
        }
        if (rpitx::audio::validateLoopSupport(*source, params.loop) == false) {
            return 1;
        }

        const auto fmt{source->format()};
        if (fmt.channels != IQ_CHANNELS) {
            std::cerr << "[ERROR] IQ input must have two channels (I and Q), got " << fmt.channels << "." << std::endl;
            return 1;
        }
        if (rpitx::audio::validateAudioFormat(fmt, MIN_INPUT_RATE, MAX_INPUT_RATE) == false) {
            return 1;
        }

        // The engine runs at the rate of the input, up to MAX_DMA_RATE.
        const int dmaRate{std::min(fmt.sampleRate, MAX_DMA_RATE)};
        const auto fifoSize{static_cast<uint32_t>(dmaRate / DMA_FIFO_RATE_DIVISOR)};
        // Highest frequency deviation two IQ samples stand for, to either side of the carrier.
        const float halfRate{static_cast<float>(dmaRate) / 2.0F};

        // Wrap resource construction and the streaming loop in a try / catch:
        // AudioPipeline (libsoxr handle creation), applyCrystalError (crystal
        // error file it cannot use), checkCarrierPll, fitCarrierPll and
        // PllStepFeedback all surface fatal failures as exceptions. A stray
        // throw escaping main would terminate via std::terminate without the
        // destructor of iqdmasync stopping the DMA engine and the clock
        // generator.
        try {
            // I and Q are not clamped: the converter limits the magnitude above full scale and keeps the phase.
            // The zero offset goes to the samples of the input alone: the zeros behind its end keep the carrier off.
            rpitx::audio::AudioPipeline iq{*source,
                                           {
                                               .loop               = params.loop,
                                               .targetSampleRate   = dmaRate,
                                               .targetOutputFrames = fifoSize / DMA_FIFO_BLOCKS,
                                               .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                               .clampToFullScale   = false,
                                               .sourceOffset       = params.format->zeroOffset,
                                           }};

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pisendiq: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, iq_rate=" << fmt.sampleRate << " Hz, dma_rate=" << dmaRate
                      << " Hz, format=" << source->description() << ", gain=" << rpitx::cli::decimalText(params.gain)
                      << " dB, loop=" << (params.loop ? "yes" : "no") << std::endl;

            PolarConverter converter{dmaRate, static_cast<float>(std::pow(10.0, params.gain / 20.0))};

            // AudioPipeline owns the input buffers, loop-aware EOF handling and
            // the rate conversion of both channels. Each I / Q pair becomes one
            // frequency / amplitude sample before being handed to DMA.
            std::vector<float> iqBuf(iq.outputSamplesPerBlock());
            std::vector<float> deviations(iq.outputFrames());
            std::vector<std::complex<float>> polarBuf(iq.outputFrames(), CARRIER_OFF_SAMPLE);
            // The first block is awaited before the DMA is set up, so an input without one never reaches the hardware.
            if (rpitx::audio::readFirstBlock(iq, iqBuf) == false) {
                return 1;
            }

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            iqdmasync dma{
                params.transmissionFrequency, static_cast<uint32_t>(dmaRate), DMA_CHANNEL, fifoSize, MODE_FREQ_A};
            // Where an integer step lies in the modulated band, choose the PLL divider for the band.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, halfRate);
            // A fit of its own for the margin of the feedback: a single fit for both would refuse more carriers.
            rpitx::clock::fitCarrierPll(dma,
                                        params.transmissionFrequency,
                                        halfRate + rpitx::clock::PllStepFeedback<clkgpio>::requestMarginHz(dma));
            // The engine rounds every sample to the frequency step of the PLL; the rounding is carried into the next.
            rpitx::clock::PllStepFeedback<clkgpio> stepFeedback{dma, halfRate, -halfRate};
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Slot 0 and the start-up burst of the engine get carrier-off samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, static_cast<uint32_t>(dmaRate), CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC);

            // The first block is in the buffer: a block is queued in the engine, then the next one is read.
            auto status{rpitx::audio::AudioPipelineStatus::Ok};
            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == rpitx::audio::AudioPipelineStatus::End) {
                    break;
                }
                if (status == rpitx::audio::AudioPipelineStatus::Error) {
                    std::cerr << "[ERROR] pisendiq: failed to read IQ block; aborting." << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }

                for (std::size_t i{0}; i < polarBuf.size(); ++i) {
                    const PolarSample polar{converter.convert({iqBuf[IQ_CHANNELS * i], iqBuf[(IQ_CHANNELS * i) + 1]})};
                    deviations[i] = polar.deviation;
                    polarBuf[i].imag(polar.level);
                }
                // The part of a deviation the PLL cannot express is carried into the next sample.
                stepFeedback.apply(deviations);
                for (std::size_t i{0}; i < polarBuf.size(); ++i) {
                    polarBuf[i].real(deviations[i]);
                }
                // The signal starts with the first sample that keys the carrier.
                if (converter.peak() >= CARRIER_ON_MAGNITUDE) {
                    rpitx::runtime::reportTransmissionStart("pisendiq");
                }
                dma.SetIQSamples(polarBuf.data(), polarBuf.size(), DEFAULT_HARMONIC);
                // A stop request ends a waiting read like the end of the input: the loop looks at the stop flag first.
                status = iq.read(iqBuf);
            }

            // The queued blocks are transmitted when the input ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, CARRIER_OFF_SAMPLE, DEFAULT_HARMONIC, inputEnded);

            if (inputEnded && converter.peak() == 0.0F) {
                std::cerr << "[WARNING] pisendiq: nothing was transmitted: the input holds no signal." << std::endl;
            } else if (inputEnded && converter.peak() < CARRIER_ON_MAGNITUDE) {
                std::cerr << "[WARNING] pisendiq: nothing was transmitted: the samples peaked at "
                          << decibels(converter.peak()) << " dBFS, gain included, below the "
                          << decibels(CARRIER_ON_MAGNITUDE) << " dBFS that key the carrier (see --gain)." << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pisendiq: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pisendiq: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pisendiq
