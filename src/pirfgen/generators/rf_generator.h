/**
 * @file rf_generator.h
 * @brief Abstract base class for per-sample frequency-offset generators.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

/**
 * @brief Abstract base class for all RF generator waveform sources.
 *
 * Defines the single-method contract consumed by RfGenProcessor:
 * produce the next frequency offset in Hz on every call. Concrete
 * subclasses implement their own nextSample() with mode-specific
 * state and logic.
 */
class RfGenerator {
public:
    virtual ~RfGenerator() = default;

    /**
     * @brief Advance state and produce the next frequency offset sample.
     * @return Frequency offset in Hz, within [-bandwidth/2, +bandwidth/2].
     */
    [[nodiscard]] virtual float nextSample() = 0;
};
