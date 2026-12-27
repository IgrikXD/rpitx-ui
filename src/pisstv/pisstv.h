/**
 * @file pisstv.h
 * @brief CLI/runtime declarations for the slow-scan television (SSTV) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 13.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "cli_parse_result.h"
#include "pnm_reader.h"
#include "sstv_mode.h"

namespace pisstv {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{8192};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz.
     */
    inline constexpr uint32_t SAMPLE_RATE{48'000};

    /**
     * @brief Largest number of tone samples queued per librpitx::SetFrequencySamples call (~21 ms at 48 kHz).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{1024};

    /**
     * @brief Frequency deviation of the idle samples around the pictures: the unmodulated carrier.
     */
    inline constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Duration of the unmodulated carrier that follows every picture, in milliseconds.
     *
     * At least one DMA ring: the engine repeats its ring while the next picture is awaited,
     * and after the gap every slot of it holds the unmodulated carrier.
     */
    inline constexpr double PICTURE_GAP_MS{500.0};
    static_assert(PICTURE_GAP_MS * SAMPLE_RATE / 1000.0 >= DMA_FIFO_SIZE,
                  "the gap between two pictures must fill the DMA ring");

    /**
     * @brief SSTV parameters extracted from argv.
     */
    struct SstvParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        const SstvMode* mode{&SSTV_MODES.front()};  ///< Default to Martin M1, the mode of the upstream binary.
        std::string imagePath;
        bool useStdin{false};
        bool loop{false};
    };

    /**
     * @brief Stop signal handler, installed by installStopSignalHandlers.
     * @param sig Signal number.
     */
    void handleSignal(int sig);

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], SstvParameters& params);

    /**
     * @brief Read the header of the next picture of the input and check its size against mode.
     * @return Ok when a picture of the picture size of mode follows, End at the end of the
     *         input, Error after a diagnostic has been printed.
     */
    [[nodiscard]] rpitx::image::PnmReadStatus readPictureHeader(rpitx::image::PnmReader& reader, const SstvMode& mode);

    /**
     * @brief Read the header of the next picture as readPictureHeader does; at the end of a looped input,
     *        rewind it and read the header of its first picture.
     * @return As readPictureHeader; Error also when the input cannot be rewound, after a diagnostic.
     */
    [[nodiscard]] rpitx::image::PnmReadStatus readNextPictureHeader(rpitx::image::PnmReader& reader,
                                                                    const SstvMode& mode, bool loop);

    /**
     * @brief Run the SSTV transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pisstv
