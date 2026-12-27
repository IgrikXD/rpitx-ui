/**
 * @file rds_pulse.h
 * @brief RDS biphase pulse used by the RDS modulator.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstddef>
#include <span>

/**
 * @brief Length of the RDS biphase pulse, in 228 kHz samples.
 *
 * The pulse spans three RDS bit periods (192 samples per bit at 228 kHz):
 * the shaped biphase symbol of EN 50067:1998 1.7 within 1.5 bit periods of
 * its centre. Successive pulses are added together with a one-bit stride,
 * so three of them overlap at every output sample.
 */
inline constexpr std::size_t RDS_PULSE_SAMPLES{576};

/**
 * @brief Number of 228 kHz samples per RDS bit (228000 / 1187.5 = 192).
 */
inline constexpr std::size_t RDS_SAMPLES_PER_BIT{192};

/**
 * @brief Read-only view of the RDS biphase data-shaping pulse.
 *
 * The shaped biphase symbol of EN 50067:1998 1.7, computed once at the
 * first call, so the data-shaping filter does not run at the 228 kHz MPX
 * rate.
 *
 * @return Span over the 576-sample pulse.
 */
[[nodiscard]] std::span<const float> rdsPulse() noexcept;

/**
 * @brief Worst-case peak amplitude of the differentially-encoded RDS biphase
 *        baseband (overlap-add of three consecutive pulses, before subcarrier
 *        mixing).
 *
 * The RDS pulse spans three RDS bit periods and successive pulses are stamped
 * with a one-bit stride, so any output sample is the signed sum of three
 * pulse-tail contributions weighted by the differentially-encoded bits in
 * {-1, +1}. The worst case is reached when all three contributions add
 * constructively, i.e. sum of |pulse[k + n * RDS_SAMPLES_PER_BIT]| for
 * n in {0, 1, 2}, maximised over k in [0, RDS_SAMPLES_PER_BIT). This is a
 * tight upper bound: an adversarial bit stream can hit it exactly.
 *
 * Mixing onto the 57 kHz subcarrier multiplies by {0, +1, 0, -1} and so does
 * not change the peak. Dividing the modulator output by this constant
 * therefore normalises it to [-1, +1], which lets callers scale by an
 * absolute deviation budget (e.g. RDS_GAIN * peakDeviation in Hz) and get a
 * literal peak contribution rather than an empirical PiFmRds-tuned level.
 *
 * Computed once on first call via a function-local static; subsequent calls
 * return the cached value with no re-computation.
 *
 * @return Worst-case peak amplitude of the RDS biphase baseband before
 *         57 kHz subcarrier mixing.
 */
[[nodiscard]] float rdsBiphasePulseOverlapPeak() noexcept;
