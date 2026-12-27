/**
 * @file crystal_correction.h
 * @brief Correction of the carrier and the sample rate for the frequency error of the crystal of the board.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace rpitx::clock {
    /**
     * @brief File that stores the crystal error of the board in ppm.
     */
    inline constexpr std::string_view CRYSTAL_ERROR_FILE{"/etc/rpitx-ui-crystal-ppm"};

    /**
     * @brief Read the crystal error stored for the board, in ppm.
     *
     * @param crystalErrorFile Path of the file that holds the crystal error as one number, written as --ppm takes
     *                         it; white space and line ends may stand around the number.
     * @return The stored crystal error; 0 when the file does not exist.
     *
     * @throws std::system_error when the file exists and cannot be opened or read.
     * @throws std::runtime_error when the file holds anything but one such number.
     */
    [[nodiscard]] double readCrystalError(const std::string& crystalErrorFile);

    /**
     * @brief Correct the clocks of librpitx for the crystal error of the board.
     *
     * The carrier and the pace of the samples come from the crystal of the board, which librpitx takes at its
     * nominal frequency; with the crystal error set, both come out as requested. The correction holds for every
     * frequency that a clock or engine of librpitx in this process computes afterwards.
     *
     * @param crystalError     Crystal error of this transmission in ppm, above 0 for a crystal that runs fast
     *                         (--ppm); without one the crystal error stored for the board applies.
     * @param crystalErrorFile Path of the file that stores the crystal error of the board.
     * @return The crystal error applied, in ppm, for the start-up line of the transmitter.
     *
     * @throws std::system_error and std::runtime_error as readCrystalError() does.
     */
    [[nodiscard]] double applyCrystalError(std::optional<double> crystalError,
                                           const std::string& crystalErrorFile = std::string{CRYSTAL_ERROR_FILE});
}  // namespace rpitx::clock
