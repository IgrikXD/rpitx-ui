/**
 * @file cli_common.cpp
 * @brief Implementation of the CLI11 helpers shared by migrated binaries.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "cli_common.h"

#include <charconv>
#include <cmath>
#include <iostream>
#include <string>
#include <system_error>

#include "cli_crystal_error.h"

namespace rpitx::cli {
    std::optional<std::uint64_t> parseFrequencyHz(std::string_view text) noexcept {
        if (text.empty()) {
            return std::nullopt;
        }

        // std::from_chars on double accepts decimal and scientific notation
        // in a locale-independent, allocation-free way. The full input must
        // be consumed; trailing garbage is rejected.
        double value{};
        const auto* const first{text.data()};
        const auto* const last{first + text.size()};
        if (const auto [ptr, ec]{std::from_chars(first, last, value)}; ec != std::errc{} || ptr != last) {
            return std::nullopt;
        }

        // UINT64_MAX (2^64 - 1) is not exactly representable in double;
        // 0x1p64 is exactly 2^64 and is the strict upper bound any finite
        // double can convert safely to uint64_t from.
        if (std::isfinite(value) == false || value <= 0.0 || value >= 0x1p64) {
            return std::nullopt;
        }

        // Reject fractional Hz: the internal carrier frequency parameter is
        // stored as integer Hz, and silently truncating fractional parts
        // would mask user mistakes (e.g. forgetting a trailing 'e6').
        double intpart{};
        if (std::modf(value, &intpart) != 0.0) {
            return std::nullopt;
        }

        return static_cast<std::uint64_t>(value);
    }

    void addCrystalErrorOption(CLI::App& app, std::optional<double>& crystalError) {
        // The check and the conversion go through the parser that also reads the stored crystal error.
        const auto validate{[](const std::string& text) -> std::string {
            if (parseCrystalError(text) == std::nullopt) {
                return "must be a decimal number within " + crystalErrorRangeText();
            }
            return {};
        }};
        app.add_option_function<std::string>(
               "--ppm",
               [&crystalError](const std::string& text) { crystalError = parseCrystalError(text); },
               "Crystal error of the board in ppm, above 0 when it transmits too high (the stored one by default)")
            ->check(CLI::Validator{validate, ""});
    }

    ParseResult parseCliApp(CLI::App& app, int argc, char* argv[]) {
        try {
            app.parse(argc, argv);
        } catch (const CLI::CallForHelp&) {
            std::cout << app.help();
            return ParseResult::Help;
        } catch (const CLI::ParseError& e) {
            std::cerr << "[ERROR] " << e.what() << std::endl;
            std::cerr << app.help();
            return ParseResult::Error;
        }
        return ParseResult::Ok;
    }

    ParseResult assignFrequencyHz(std::string_view text, std::uint64_t& out) {
        const auto parsed{parseFrequencyHz(text)};
        if (parsed == std::nullopt) {
            std::cerr << "[ERROR] Invalid --freq: '" << text << "'" << std::endl;
            return ParseResult::Error;
        }
        out = parsed.value();
        return ParseResult::Ok;
    }
}  // namespace rpitx::cli
