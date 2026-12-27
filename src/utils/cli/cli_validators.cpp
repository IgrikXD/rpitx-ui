/**
 * @file cli_validators.cpp
 * @brief Implementations of the reusable CLI11 validators.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "cli_validators.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <string>
#include <system_error>

#include "cli_common.h"
#include "cli_crystal_error.h"

namespace rpitx::cli::validators {
    // CLI::Validator(callback, desc, name): the callback returns "" on success
    // or a diagnostic on failure (CLI11 prepends the option name when raising
    // the ParseError, so the message describes only the violated constraint).
    // desc and name are deliberately empty so help reads "--freq TEXT REQUIRED"
    // rather than "--freq TEXT:... REQUIRED" - the option's own description
    // already explains the value.
    CLI::Validator positiveFiniteFloat() {
        const auto validate{[](const std::string& text) -> std::string {
            float value{};
            const auto* const first{text.data()};
            const auto* const last{first + text.size()};
            const auto [ptr, ec]{std::from_chars(first, last, value)};
            if (ptr != last || ec == std::errc::invalid_argument) {
                return "must be a numeric value";
            }
            if (ec == std::errc::result_out_of_range || std::isfinite(value) == false || value <= 0.0F) {
                return "must be a positive finite float";
            }
            return {};
        }};
        return CLI::Validator{validate, ""};
    }

    CLI::Validator frequencyHz() {
        const auto validate{[](const std::string& text) -> std::string {
            if (parseFrequencyHz(text) == std::nullopt) {
                return "must be a positive integer Hz value (decimal or scientific notation, e.g. 100000000 or 100e6)";
            }
            return {};
        }};
        return CLI::Validator{validate, ""};
    }

    CLI::Validator crystalErrorPpm() {
        const auto validate{[](const std::string& text) -> std::string {
            if (parseCrystalError(text) == std::nullopt) {
                return "must be a decimal number within " + crystalErrorRangeText();
            }
            return {};
        }};
        return CLI::Validator{validate, ""};
    }

    CLI::Validator regularFile() {
        const auto validate{[](const std::string& path) -> std::string {
            std::error_code statusError;
            const auto pathStatus{std::filesystem::status(path, statusError)};
            if (statusError == std::error_code{} && std::filesystem::is_regular_file(pathStatus) == false) {
                return "must be a regular file; a pipe or a device is read through --stdin";
            }
            return {};
        }};
        return CLI::Validator{validate, ""};
    }

    CLI::Validator decimalDigits() {
        const auto validate{[](std::string& text) -> std::string {
            if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) {
                return "must be an integer in decimal digits";
            }
            // The last digit stays, so a run of zeros reads as 0.
            text.erase(0, std::min(text.find_first_not_of('0'), text.size() - 1));
            return {};
        }};
        return CLI::Validator{validate, ""};
    }
}  // namespace rpitx::cli::validators
