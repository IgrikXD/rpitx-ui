/**
 * @file iq_sample.h
 * @brief In-phase / quadrature sample pair used throughout the DSP pipeline.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 27.03.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

namespace rpitx::dsp {
    /**
     * @brief In-phase / quadrature sample pair.
     */
    struct IqSample {
        float i{};  ///< In-phase component.
        float q{};  ///< Quadrature component.
    };
}  // namespace rpitx::dsp
