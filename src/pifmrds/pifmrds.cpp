/**
 * @file pifmrds.cpp
 * @brief Wide-band FM with RDS broadcast transmitter implementation.
 *
 * Reads audio (mono or stereo, any rate / bit-depth supported by libsndfile)
 * from a file specified via --audio or from stdin via --stdin, builds the FM
 * broadcast MPX (audio + 19 kHz pilot + 38 kHz suppressed-carrier (L-R)
 * subcarrier when stereo + 57 kHz RDS subcarrier with EN 50067 PI / PS / RT /
 * CT data), and drives librpitx::ngfmdmasync at 228 kHz to produce the on-air
 * signal. Transmission runs until the audio ends (or forever when --loop is
 * set), or until a stop signal.
 *
 * @note Usage: pifmrds --freq <Hz> [--ppm <ppm>] (--audio <path> | --stdin) [--loop]
 *               [--rds-pi <hex>] [--rds-ps <text>] [--rds-rt <text>]
 *               [--pre-emphasis 50|75] [-h | --help]
 *   - --freq          Carrier frequency in Hz
 *   - --ppm           Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)
 *   - --audio         Path to the audio file (libsndfile-supported format)
 *   - --stdin         Read audio from stdin (pipe-friendly; --loop unsupported)
 *   - --loop          Loop the audio file (replay from the start on EOF)
 *   - --rds-pi        RDS Programme Identification, 1-4 hex digits with optional 0x prefix, 0x1234 by default
 *   - --rds-ps        RDS Programme Service name, 1-8 ASCII chars, "rpitx-ui" by default
 *   - --rds-rt        RDS RadioText, 1-64 ASCII chars
 *   - --pre-emphasis  FM pre-emphasis in microseconds: 50 (default) | 75
 *   - -h, --help      Print this help message and exit
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "pifmrds.h"

#include <librpitx/librpitx.h>

#include <CLI/CLI.hpp>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <exception>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "audio_pipeline.h"
#include "carrier_pll.h"
#include "cli_common.h"
#include "cli_decimal_text.h"
#include "cli_validators.h"
#include "crystal_correction.h"
#include "dma_transmission.h"
#include "flush_to_zero.h"
#include "fmrds_processor.h"
#include "libsndfile_audio_source.h"
#include "pll_loop_gains.h"
#include "rds_encoder.h"
#include "realtime_scheduling.h"
#include "stop_signals.h"
#include "transmission_report.h"
#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace pifmrds {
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
         * @brief Parse 1-4 hex digits (with optional 0x prefix) into uint16_t.
         *
         * Local to pifmrds - the RDS PI code format is unique to this binary
         * and not worth factoring into the shared validator layer.
         *
         * @param text Textual PI value from the command line.
         * @return Parsed PI on success, std::nullopt on failure.
         */
        [[nodiscard]] std::optional<uint16_t> parseRdsPi(std::string_view text) {
            if (text.starts_with("0x") || text.starts_with("0X")) {
                text.remove_prefix(2);
            }
            if (text.empty() || text.size() > 4) {
                return std::nullopt;
            }
            uint16_t value{};
            const auto* end{text.data() + text.size()};
            const auto result{std::from_chars(text.data(), end, value, 16)};
            if (result.ec != std::errc{} || result.ptr != end) {
                return std::nullopt;
            }
            return value;
        }

        /**
         * @brief Printable ASCII characters refused in RDS text.
         *
         * Figure E.1 of EN 50067:1998 annex E shows ^ ` ~ as other
         * characters and marks [ ] { } as missing from the EBU repertoire.
         */
        constexpr std::string_view RDS_REFUSED_CHARACTERS{"[]^`{}~"};

        /**
         * @brief Build a CLI11 validator for RDS PS / RT text fields.
         *
         * RDS PS/RT use the 8-bit code tables of EN 50067:1998 annex E (by
         * default figure E.1), not UTF-8: a multi-byte character would show
         * as other characters on receivers and overflow the fixed-length
         * PS/RT fields. Validating bytes consistently here keeps CLI behaviour
         * aligned with the bash UI's character checks once both sides agree
         * the input is ASCII.
         */
        [[nodiscard]] CLI::Validator makeRdsTextValidator(int maxBytes, std::string fieldName) {
            auto check{[maxBytes](const std::string& text) -> std::string {
                if (text.empty()) {
                    return "must not be empty";
                }
                if (text.size() > static_cast<std::size_t>(maxBytes)) {
                    return "must be at most " + std::to_string(maxBytes) + " ASCII characters";
                }
                for (const char ch: text) {
                    const auto byte{static_cast<unsigned char>(ch)};
                    if (byte < 0x20 || byte > 0x7E || RDS_REFUSED_CHARACTERS.find(ch) != std::string_view::npos) {
                        return "must contain only printable ASCII (0x20-0x7E) without [ ] ^ ` { } ~, "
                               "which RDS receivers show as other characters or may not show at all";
                    }
                }
                return {};
            }};
            auto description{"RDS " + fieldName + ", 1-" + std::to_string(maxBytes) +
                             " ASCII chars without [ ] ^ ` { } ~"};
            auto name{std::move(fieldName) + "_ASCII"};
            return CLI::Validator{std::move(check), std::move(description), std::move(name)};
        }
    }  // namespace

    float preEmphasisTauFor(PreEmphasisMode mode) {
        switch (mode) {
            case PreEmphasisMode::Eu50:
                return 50e-6F;
            case PreEmphasisMode::Us75:
                return 75e-6F;
        }
        return 0.0F;
    }

    const char* preEmphasisName(PreEmphasisMode mode) {
        switch (mode) {
            case PreEmphasisMode::Eu50:
                return "50";
            case PreEmphasisMode::Us75:
                return "75";
        }
        return "unknown";
    }

    void handleSignal([[maybe_unused]] int sig) {
        running.store(0, std::memory_order_relaxed);
        rpitx::runtime::endStdinInput();
    }

    rpitx::cli::ParseResult parseArgs(int argc, char* argv[], FmRdsParameters& params) {
        CLI::App app{"FM broadcast transmitter with RDS (audio file -> librpitx ngfmdmasync at 228 kHz)"};

        std::string transmissionFrequencyText;
        app.add_option("--freq", transmissionFrequencyText, "Carrier frequency in Hz")
            ->required()
            ->check(rpitx::cli::validators::frequencyHz());
        app.add_option(
               "--ppm",
               params.crystalError,
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(rpitx::cli::validators::crystalErrorPpm());
        // --audio and --stdin are mutually exclusive and exactly one is
        // required: an option group with require_option(1) lets CLI11 enforce
        // both invariants in one place and surfaces a clean diagnostic in
        // --help, instead of a manual post-parse check that would silently
        // accept neither or both.
        auto* inputGroup{app.add_option_group("input", "Audio input source (exactly one is required)")};
        inputGroup->add_option("--audio", params.audioPath, "Input audio file path (libsndfile-supported format)")
            ->check(rpitx::cli::validators::regularFile());
        inputGroup->add_flag("--stdin", params.useStdin, "Read audio from stdin (pipe-friendly; --loop unsupported)");
        inputGroup->require_option(1);
        app.add_flag("--loop", params.loop, "Loop the input on EOF (requires --audio)");

        std::string piText;
        std::ostringstream defaultPi;
        defaultPi << "0x" << std::hex << DEFAULT_RDS_PI;
        const auto* piOption{app.add_option("--rds-pi",
                                            piText,
                                            "RDS Programme Identification, 1-4 hex digits with optional 0x prefix, " +
                                                defaultPi.str() + " by default")};

        app.add_option("--rds-ps", params.ps, "RDS Programme Service name, \"" + params.ps + "\" by default")
            ->check(makeRdsTextValidator(RdsEncoder::PS_LENGTH, "PS"));
        app.add_option("--rds-rt", params.rt, "RDS RadioText, \"" + params.rt + "\" by default")
            ->check(makeRdsTextValidator(RdsEncoder::RT_LENGTH, "RT"));

        const std::map<std::string, PreEmphasisMode> preEmphMap{
            {"50", PreEmphasisMode::Eu50},
            {"75", PreEmphasisMode::Us75},
        };
        // Override CheckedTransformer's auto-description: enum class values stream as empty,
        // which would otherwise render as "ENUM:value in {50->,75->} OR {,}" in --help.
        app.add_option("--pre-emphasis", params.preEmph, "FM pre-emphasis in microseconds: 50 (default) | 75")
            ->transform(CLI::CheckedTransformer(preEmphMap).description("50|75"));

        if (const auto result{rpitx::cli::parseCliApp(app, argc, argv)}; result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --loop needs a seekable source to rewind on EOF; stdin is by
        // definition non-seekable. Reject this combination here with a
        // flag-specific message rather than letting validateLoopSupport()
        // surface a generic "source is not seekable" later.
        if (params.useStdin && params.loop) {
            std::cerr << "[ERROR] --loop is unsupported with --stdin." << std::endl;
            return rpitx::cli::ParseResult::Error;
        }

        if (const auto result{rpitx::cli::assignFrequencyHz(transmissionFrequencyText, params.transmissionFrequency)};
            result != rpitx::cli::ParseResult::Ok) {
            return result;
        }

        // --rds-pi was captured as a string so we can validate the hex format
        // with a meaningful diagnostic; the default is left in place when the
        // option is not supplied.
        if (piOption->count() > 0) {
            const auto parsed{parseRdsPi(piText)};
            if (parsed == std::nullopt) {
                std::cerr << "[ERROR] Invalid --rds-pi: '" << piText
                          << "' (expected 1-4 hex digits with optional 0x prefix)" << std::endl;
                return rpitx::cli::ParseResult::Error;
            }
            params.pi = parsed.value();
        }

        return rpitx::cli::ParseResult::Ok;
    }

    int run(int argc, char* argv[]) {
        FmRdsParameters params;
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

        auto source{rpitx::audio::makeAudioSource(params.useStdin, params.audioPath)};
        if (source == nullptr) {
            return 1;
        }
        if (rpitx::audio::validateLoopSupport(*source, params.loop) == false) {
            return 1;
        }

        const auto audioFormat{source->format()};
        if (rpitx::audio::validateAudioFormat(audioFormat, MIN_INPUT_RATE, MAX_INPUT_RATE) == false) {
            return 1;
        }

        // Wrap resource construction and the streaming loop in a try / catch:
        // AudioPipeline (libsoxr handle creation), applyCrystalError (crystal
        // error file it cannot use), FmRdsProcessor (config contract checks),
        // checkCarrierPll and fitCarrierPll all surface fatal failures as
        // exceptions. A stray throw escaping main would terminate via
        // std::terminate without the destructor of ngfmdmasync stopping the
        // DMA engine and the clock generator.
        try {
            rpitx::audio::AudioPipeline audio{*source,
                                              {
                                                  .loop               = params.loop,
                                                  .targetSampleRate   = MPX_SAMPLE_RATE,
                                                  .targetOutputFrames = TARGET_OUTPUT_FRAMES,
                                                  .channelMode        = rpitx::audio::AudioChannelMode::Preserve,
                                              }};

            // Correct the clocks for the crystal error of --ppm, else for the one stored for the board.
            const double crystalError{rpitx::clock::applyCrystalError(params.crystalError)};
            std::cout << "pifmrds: carrier=" << params.transmissionFrequency
                      << " Hz, crystal_error=" << rpitx::cli::decimalText(crystalError)
                      << " ppm, audio_rate=" << audioFormat.sampleRate << " Hz, channels=" << audioFormat.channels
                      << ", mpx_rate=" << MPX_SAMPLE_RATE << " Hz, format=" << source->description()
                      << ", loop=" << (params.loop ? "yes" : "no") << std::endl;
            std::cout << "pifmrds: PI=0x" << std::hex << params.pi << std::dec << ", PS=\"" << params.ps << "\", RT=\""
                      << params.rt << "\", pre-emph=" << preEmphasisName(params.preEmph) << " us" << std::endl;

            FmRdsProcessor proc{{
                .channels       = audio.outputChannels(),
                .mpxSampleRate  = MPX_SAMPLE_RATE,
                .peakDeviation  = PEAK_DEVIATION,
                .preEmphasisTau = preEmphasisTauFor(params.preEmph),
            }};
            proc.encoder().setPi(params.pi);
            proc.encoder().setPs(params.ps);
            proc.encoder().setRt(params.rt);
            // Time the clock-time group by its transmission, not by its computation.
            proc.encoder().setTransmissionDelay(MPX_OUTPUT_DELAY);

            // AudioPipeline owns source-rate input buffers, loop-aware EOF handling,
            // channel preservation, and source -> 228 kHz rate conversion. The FM-RDS
            // processor receives one already-rate-matched audio frame per MPX sample.
            std::vector<float> audioBuf(audio.outputSamplesPerBlock());
            std::vector<float> mpxBuf(audio.outputFrames());
            // The first block is awaited before the DMA is set up, so an input without one never reaches the hardware.
            if (rpitx::audio::readFirstBlock(audio, audioBuf) == false) {
                return 1;
            }

            // Stop signals: end the transmission cleanly, also when the terminal closes.
            rpitx::runtime::installStopSignalHandlers(handleSignal);
            // Refuse the carriers the board cannot run before the engine programs the PLL unguarded.
            rpitx::clock::checkCarrierPll(params.transmissionFrequency);
            // Loop gains of the carrier PLL for this transmission; the found ones are set again after the engine.
            const rpitx::clock::ScopedCarrierPllLoopGains loopGains{DMA_CHANNEL};
            ngfmdmasync dma{
                params.transmissionFrequency, static_cast<uint32_t>(MPX_SAMPLE_RATE), DMA_CHANNEL, DMA_FIFO_SIZE};
            // Where an integer step lies in the modulated band, choose the PLL divider for the band.
            rpitx::clock::fitCarrierPll(dma, params.transmissionFrequency, PEAK_DEVIATION);
            // Guard process: releases the hardware when the transmitter is killed or crashes.
            const rpitx::runtime::TransmitterGuard guard{dma, loopGains};
            // Report of the start: ahead of the signal, so that nothing is on the air while the output blocks.
            rpitx::runtime::reportTransmissionStart("pifmrds");
            // Slot 0 and the start-up burst of the engine get idle samples, so the first sample reaches the air.
            rpitx::dma::startTransmission(dma, static_cast<uint32_t>(MPX_SAMPLE_RATE), IDLE_DEVIATION_HZ);

            // The first block is in the buffer: a block is queued in the engine, then the next one is read.
            auto status{rpitx::audio::AudioPipelineStatus::Ok};
            while (running.load(std::memory_order_relaxed) != 0) {
                if (status == rpitx::audio::AudioPipelineStatus::End) {
                    break;
                }
                if (status == rpitx::audio::AudioPipelineStatus::Error) {
                    std::cerr << "[ERROR] pifmrds: failed to read audio block; aborting." << std::endl;
                    rpitx::dma::stopEngine(dma);
                    return 1;
                }
                proc.process({audioBuf.data(), audioBuf.size()}, {mpxBuf.data(), mpxBuf.size()});
                dma.SetFrequencySamples(mpxBuf.data(), mpxBuf.size());
                // A stop request ends a waiting read like the end of the input: the loop looks at the stop flag first.
                status = audio.read(audioBuf);
            }

            // The queued blocks are transmitted when the audio ended by itself, discarded on a stop request.
            const bool inputEnded{running.load(std::memory_order_relaxed) != 0};
            rpitx::dma::stopTransmission(dma, IDLE_DEVIATION_HZ, inputEnded);
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] pifmrds: " << e.what() << std::endl;
            return 1;
        }
        std::cout << "pifmrds: transmission stopped." << std::endl;
        return 0;
    }
}  // namespace pifmrds
