/**
 * @file cli_crystal_error.cpp
 * @brief Implementation of the crystal error of the board as text.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 23.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "cli_crystal_error.h"

#include <cmath>

#include "cli_decimal_text.h"

namespace rpitx::cli {
    std::optional<double> parseCrystalError(std::string_view text) noexcept {
        const auto crystalError{parseDecimalNumber(text)};
        if (crystalError == std::nullopt || std::abs(*crystalError) > MAX_CRYSTAL_ERROR_PPM) {
            return std::nullopt;
        }
        return crystalError;
    }

    std::string crystalErrorRangeText() {
        const std::string limit{decimalText(MAX_CRYSTAL_ERROR_PPM)};
        return "[-" + limit + ", " + limit + "] ppm";
    }
}  // namespace rpitx::cli
