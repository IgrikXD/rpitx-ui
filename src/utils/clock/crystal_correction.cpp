/**
 * @file crystal_correction.cpp
 * @brief Correction of the carrier and the sample rate for the frequency error of the crystal, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "crystal_correction.h"

#include <librpitx/librpitx.h>

#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

#include "cli_crystal_error.h"
#include "pll_step_feedback.h"

namespace rpitx::clock {
    static_assert(rpitx::cli::MAX_CRYSTAL_ERROR_PPM * 1e-6 <= MAX_CLOCK_CORRECTION,
                  "PllStepFeedback must keep room for the largest crystal error");

    double readCrystalError(const std::filesystem::path& file) {
        // The white space and the line ends around the number are skipped; a second word is looked for behind it.
        std::ifstream stream{file};
        std::string text;
        std::string behindTheNumber;
        stream >> text >> behindTheNumber;
        if (stream.is_open() == false || stream.bad()) {
            // A file that is not there stores no crystal error; any other one that cannot be read is refused.
            std::error_code statusError;
            if (std::filesystem::status(file, statusError).type() == std::filesystem::file_type::not_found) {
                return 0.0;
            }
            throw std::runtime_error{"the crystal error file " + file.string() + " cannot be read"};
        }

        const auto crystalError{rpitx::cli::parseCrystalError(text)};
        if (crystalError == std::nullopt || behindTheNumber.empty() == false) {
            throw std::runtime_error{"the crystal error file " + file.string() +
                                     " must hold one decimal number within " + rpitx::cli::crystalErrorRangeText()};
        }
        return crystalError.value();
    }

    double applyCrystalError(std::optional<double> crystalError, const std::filesystem::path& file) {
        const double ppm{crystalError.has_value() ? crystalError.value() : readCrystalError(file)};
        // librpitx takes the part of its nominal frequency that the crystal lacks: the error with the other sign.
        clkgpio::Setppm(-ppm);
        return ppm;
    }
}  // namespace rpitx::clock
