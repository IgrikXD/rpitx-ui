/**
 * @file cli_decimal_text.cpp
 * @brief Implementation of the decimal text of the numbers on the console and of the parser of a decimal number.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 16.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "cli_decimal_text.h"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <system_error>

namespace rpitx::cli {
    namespace {
        /**
         * @brief Digits behind the point of a time in seconds to the millisecond.
         */
        constexpr int MILLISECOND_DIGITS{3};

        /**
         * @brief First size of the buffer of fixedText(), enough for the values the transmitters print.
         */
        constexpr std::size_t FIRST_TEXT_SIZE{32};

        /**
         * @brief Text of std::to_chars in fixed notation, in a buffer that grows until the text fits.
         */
        template <typename Real, typename... Precision>
        [[nodiscard]] std::string fixedText(Real value, Precision... precision) {
            std::string text(FIRST_TEXT_SIZE, '\0');
            while (true) {
                const auto [end, ec]{std::to_chars(
                    text.data(), text.data() + text.size(), value, std::chars_format::fixed, precision...)};
                if (ec == std::errc{}) {
                    text.resize(static_cast<std::size_t>(end - text.data()));
                    return text;
                }
                text.resize(2 * text.size());
            }
        }
    }  // namespace

    std::string decimalText(float value) {
        return fixedText(value);
    }

    std::string decimalText(double value) {
        return fixedText(value);
    }

    std::string secondsText(double seconds) {
        std::string text{fixedText(seconds, MILLISECOND_DIGITS)};
        // The text has digits behind its point: the zeros at their end go, and the point with them when none is left.
        text.erase(text.find_last_not_of('0') + 1);
        if (text.back() == '.') {
            text.pop_back();
        }
        return text;
    }

    std::optional<double> parseDecimalNumber(std::string_view text) noexcept {
        // std::from_chars reads no plus sign in front of a number; one is skipped unless a minus sign follows it.
        if (text.starts_with('+') && text.starts_with("+-") == false) {
            text.remove_prefix(1);
        }
        double value{};
        const auto* const last{text.data() + text.size()};
        if (const auto [ptr, ec]{std::from_chars(text.data(), last, value)};
            ec != std::errc{} || ptr != last || std::isfinite(value) == false) {
            return std::nullopt;
        }
        return value;
    }
}  // namespace rpitx::cli
