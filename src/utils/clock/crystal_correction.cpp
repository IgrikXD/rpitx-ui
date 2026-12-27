/**
 * @file crystal_correction.cpp
 * @brief Correction of the carrier and the sample rate for the frequency error of the crystal, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "crystal_correction.h"

#include <librpitx/librpitx.h>

#include <cerrno>
#include <fstream>
#include <stdexcept>
#include <system_error>

#include "cli_crystal_error.h"
#include "pll_step_feedback.h"

namespace rpitx::clock {
    static_assert(rpitx::cli::MAX_CRYSTAL_ERROR_PPM * 1e-6 <= MAX_CLOCK_CORRECTION,
                  "PllStepFeedback must keep room for the largest crystal error");

    double readCrystalError(const std::string& crystalErrorFile) {
        std::ifstream stream{crystalErrorFile};
        if (stream.is_open() == false) {
            const int openError{errno};
            // A board without the file has no crystal error stored.
            if (openError == ENOENT) {
                return 0.0;
            }
            throw std::system_error{
                openError, std::system_category(), "cannot open the crystal error file " + crystalErrorFile};
        }

        // The white space and the line ends around the number are skipped; a second word is looked for behind it.
        std::string text;
        std::string trailingWord;
        stream >> text >> trailingWord;
        if (stream.bad()) {
            const int readError{errno};
            throw std::system_error{
                readError, std::system_category(), "cannot read the crystal error file " + crystalErrorFile};
        }

        const auto crystalError{rpitx::cli::parseCrystalError(text)};
        if (crystalError == std::nullopt || trailingWord.empty() == false) {
            throw std::runtime_error{"the crystal error file " + crystalErrorFile +
                                     " must hold one decimal number within " + rpitx::cli::crystalErrorRangeText()};
        }
        return crystalError.value();
    }

    double applyCrystalError(std::optional<double> crystalError, const std::string& crystalErrorFile) {
        const double appliedCrystalError{crystalError != std::nullopt ? crystalError.value()
                                                                      : readCrystalError(crystalErrorFile)};
        // librpitx takes the part of its nominal frequency that the crystal lacks: the error with the other sign.
        clkgpio::Setppm(-appliedCrystalError);
        return appliedCrystalError;
    }
}  // namespace rpitx::clock
