/**
 * @file cli_crystal_error.h
 * @brief Crystal error of the board as text: the range the transmitters correct and the parser of a value.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 23.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace rpitx::cli {
    /**
     * @brief Largest crystal error of a board that the transmitters correct, in ppm to either side of 0.
     */
    inline constexpr double MAX_CRYSTAL_ERROR_PPM{200.0};

    /**
     * @brief Parse the crystal error of a board in ppm.
     *
     * @param text Crystal error as --ppm takes it and as the file of the board stores it.
     * @return Crystal error in ppm, or std::nullopt if text is not one number in decimal or scientific notation
     *         within MAX_CRYSTAL_ERROR_PPM of 0.
     */
    [[nodiscard]] std::optional<double> parseCrystalError(std::string_view text);

    /**
     * @brief Range of the crystal errors the transmitters correct, as a diagnostic names it: "[-200, 200] ppm".
     */
    [[nodiscard]] std::string crystalErrorRangeText();
}  // namespace rpitx::cli
