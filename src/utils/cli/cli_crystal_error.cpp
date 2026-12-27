/**
 * @file cli_crystal_error.cpp
 * @brief Implementation of the crystal error of the board as text.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 23.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "cli_crystal_error.h"

#include <cmath>

#include "cli_decimal_text.h"

namespace rpitx::cli {
    std::optional<double> parseCrystalError(std::string_view text) {
        const auto crystalError{parseDecimalNumber(text)};
        if (crystalError == std::nullopt || std::abs(crystalError.value()) > MAX_CRYSTAL_ERROR_PPM) {
            return std::nullopt;
        }
        return crystalError;
    }

    std::string crystalErrorRangeText() {
        const std::string limit{decimalText(MAX_CRYSTAL_ERROR_PPM)};
        return "[-" + limit + ", " + limit + "] ppm";
    }
}  // namespace rpitx::cli
