/**
 * @file cli_decimal_text.h
 * @brief Decimal text of the numbers that the transmitters print on the console.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <string>

namespace rpitx::cli {
    /**
     * @brief Shortest decimal text without an exponent that reads back as value: 1500000, 0.1 or 123456.7.
     *
     * The default format of a stream writes 1.5e+06 for 1500000 and rounds to six significant digits.
     */
    [[nodiscard]] std::string decimalText(float value);

    /**
     * @copydoc decimalText(float)
     */
    [[nodiscard]] std::string decimalText(double value);

    /**
     * @brief Decimal text of a time in seconds rounded to the millisecond, without trailing zeros: 0.42, 12.64 or 30.
     */
    [[nodiscard]] std::string secondsText(double seconds);
}  // namespace rpitx::cli
