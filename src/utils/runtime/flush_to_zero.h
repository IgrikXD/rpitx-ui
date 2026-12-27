/**
 * @file flush_to_zero.h
 * @brief Flush-to-zero floating-point mode for the DSP thread.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 06.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <fpu_control.h>

namespace rpitx::runtime {
    /**
     * @brief Enable flush-to-zero mode for floating-point arithmetic on the calling thread.
     *
     * Subnormal operands and results are replaced by zero, so a decaying filter
     * state cannot linger in the subnormal range.
     */
    inline void enableFlushToZero() noexcept {
        // FZ bit, at the same position in the AArch32 FPSCR and the AArch64 FPCR.
        constexpr fpu_control_t FLUSH_TO_ZERO_BIT{1U << 24};

        fpu_control_t controlWord{};
        _FPU_GETCW(controlWord);
        _FPU_SETCW(controlWord | FLUSH_TO_ZERO_BIT);
    }
}  // namespace rpitx::runtime
