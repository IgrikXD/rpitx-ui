/**
 * @file spectrum_painter.h
 * @brief Pixel-row to frequency / amplitude sample mapping for spectrum painting.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 09.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

namespace pispectrumpaint {
    /**
     * @brief Number of carrier amplitude steps above "off": the drive strengths of the GPIO pads.
     */
    inline constexpr int AMPLITUDE_LEVELS{8};

    /**
     * @brief Largest 8-bit gray value (white).
     */
    inline constexpr int GRAY_MAX{255};

    /**
     * @brief Darkest gray value painted with the carrier on; the noise of black areas lies below it.
     */
    inline constexpr int DARKEST_PAINTED_GRAY{32};

    /**
     * @brief Sample that switches the carrier off at the centre frequency.
     */
    inline constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};

    /**
     * @brief Map an 8-bit gray value to the amplitude value of an iqdmasync MODE_FREQ_A sample.
     *
     * Rounds (gray / 255)^2 * AMPLITUDE_LEVELS to the nearest step, at least 1; only
     * the grays below DARKEST_PAINTED_GRAY switch the carrier off. iqdmasync turns
     * an amplitude value of 0 into "pin off" and a value of n + 1 into pad drive
     * strength n. A waterfall shows the amplitude in dB, where equal steps of it
     * would bring the middle grays close to white; the square corrects that.
     */
    [[nodiscard]] constexpr float amplitudeLevel(std::uint8_t gray) noexcept {
        if (gray < DARKEST_PAINTED_GRAY) {
            return 0.0F;
        }
        constexpr int WHITE_SQUARED{GRAY_MAX * GRAY_MAX};
        const int level{((gray * gray * AMPLITUDE_LEVELS) + (WHITE_SQUARED / 2)) / WHITE_SQUARED};
        return static_cast<float>(std::max(level, 1));
    }

    /**
     * @brief Frequency offset of a pixel column relative to the carrier, in Hz.
     *
     * Pixel centres are spread symmetrically over [-bandwidth / 2, +bandwidth / 2]:
     * column 0 lies half a step above the lower edge and the last column half a
     * step below the upper edge.
     */
    [[nodiscard]] constexpr float frequencyOffset(std::size_t column, std::size_t width, float bandwidth) noexcept {
        return ((static_cast<float>(column) + 0.5F) * (bandwidth / static_cast<float>(width))) - (bandwidth * 0.5F);
    }

    /**
     * @brief Convert one picture row into the frequency / amplitude samples of iqdmasync MODE_FREQ_A.
     * @param row       Gray values of the row, one per pixel column.
     * @param bandwidth Painted RF bandwidth in Hz.
     * @param samples   Destination: real part = frequency offset in Hz, imaginary part = amplitude level.
     *
     * @throws std::invalid_argument when row is empty or samples.size() differs from row.size().
     */
    inline void paintRow(std::span<const std::uint8_t> row, float bandwidth, std::span<std::complex<float>> samples) {
        if (row.empty() || samples.size() != row.size()) {
            throw std::invalid_argument{"paintRow: samples size " + std::to_string(samples.size()) +
                                        " must match a non-empty row of " + std::to_string(row.size()) + " pixels"};
        }
        for (std::size_t column{0}; column < row.size(); ++column) {
            samples[column] = {frequencyOffset(column, row.size(), bandwidth), amplitudeLevel(row[column])};
        }
    }
}  // namespace pispectrumpaint
