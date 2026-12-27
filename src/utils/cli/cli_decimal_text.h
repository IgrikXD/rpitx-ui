/**
 * @file cli_decimal_text.h
 * @brief Decimal text of the numbers that the transmitters print on the console, and the parser of a decimal number.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.12.2026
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
     * @brief Shortest decimal text without an exponent that reads back as value: 1500000, 0.1 or 123456.7.
     */
    [[nodiscard]] std::string decimalText(float value);

    /**
     * @copydoc decimalText(float)
     */
    [[nodiscard]] std::string decimalText(double value);

    /**
     * @brief Decimal text of a time in seconds rounded to the millisecond, an exact tie to the even digit, without the
     *        zeros at the end of its fraction: 0.42, 12.64 or 30.
     */
    [[nodiscard]] std::string secondsText(double seconds);

    /**
     * @brief Parse a number written in decimal or scientific notation.
     *
     * A plus sign may stand in front of it, as in +6. Hexadecimal numbers, digit separators, white space and an
     * empty text are refused.
     *
     * @param text Textual number.
     * @return The number, or std::nullopt if text is not one finite number in decimal or scientific notation.
     */
    [[nodiscard]] std::optional<double> parseDecimalNumber(std::string_view text) noexcept;
}  // namespace rpitx::cli
