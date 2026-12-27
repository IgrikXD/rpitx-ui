/**
 * @file cli_validators.h
 * @brief Reusable CLI11 validators shared by migrated rpitx-ui binaries.
 *
 * Only validators that are genuinely shared across more than one migrated
 * binary live here. Module-specific rules (RDS PS/RT/PI lengths, the
 * pirfgen mode/tone-count relationship, the pichirp sweep period limits,
 * the pimorse message policy, the pissb sideband choice) intentionally
 * remain near their module so that opening the module file makes its
 * full CLI surface visible.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <CLI/CLI.hpp>

namespace rpitx::cli::validators {
    /**
     * @brief Build the validator that accepts only positive finite float values.
     *
     * Rejects zero, negatives, NaN, +-infinity, and values that cannot be
     * represented as a positive finite float. Intended for options such as
     * --bandwidth, --sweep-time, and --wpm where the downstream algorithm
     * stores the parsed value as float.
     *
     * @return The validator, for check() of an option.
     */
    [[nodiscard]] CLI::Validator positiveFiniteFloat();

    /**
     * @brief Build the validator that accepts only textual frequency values
     *        that resolve to integer Hz.
     *
     * Backs --freq across all migrated transmitter binaries. Defers to
     * parseFrequencyHz so the accepted/rejected set stays in lock-step
     * with the post-parse conversion.
     *
     * @return The validator, for check() of an option.
     */
    [[nodiscard]] CLI::Validator frequencyHz();

    /**
     * @brief Build the validator that accepts only a crystal error of the board in ppm.
     *
     * Backs --ppm across all transmitter binaries. Defers to parseCrystalError so the accepted/rejected set
     * stays in lock-step with the numbers the crystal error file may hold.
     *
     * @return The validator, for check() of an option.
     */
    [[nodiscard]] CLI::Validator crystalErrorPpm();

    /**
     * @brief Build the validator that refuses a path naming anything but a regular file: a pipe, a device or a
     *        directory.
     *
     * A read from a pipe or a device can wait for a producer that delivers nothing, and only a read of stdin
     * ends on a stop signal, so such an input is read through --stdin. A path that does not exist is left to the
     * code that opens it. Backs --audio, --image, --iq and --ts.
     *
     * @return The validator, for check() of an option.
     */
    [[nodiscard]] CLI::Validator regularFile();

    /**
     * @brief Build the transform that admits an integer written in decimal digits only and drops its leading zeros.
     *
     * CLI11 reads an integer with a leading 0 as an octal number and one with 0x, 0o or 0b as a hexadecimal,
     * octal or binary one, so "0200" would arrive as 128. Added with transform(), as it rewrites the value, it
     * runs before the checks of the option, CLI::Range included. Backs --offset, --sample-rate, --symbol-rate
     * and --tone-count.
     *
     * @return The transform, for transform() of an option.
     */
    [[nodiscard]] CLI::Validator decimalDigits();
}  // namespace rpitx::cli::validators
