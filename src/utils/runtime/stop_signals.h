/**
 * @file stop_signals.h
 * @brief Stop signal handling of a transmitter: the handler installation and the end of its stdin input.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

namespace rpitx::runtime {
    /**
     * @brief Install the handler for SIGTERM, SIGINT, SIGQUIT, SIGPIPE and SIGHUP, which ask a transmitter to stop.
     *
     * Their default action ends the process without the destructors that stop the DMA engine and the clock generator.
     * A SIGHUP ignored from the start, as nohup leaves it, stays ignored.
     */
    void installStopSignalHandlers(void (*handler)(int)) noexcept;

    /**
     * @brief End the stdin input of a transmitter, from its stop signal handler.
     *
     * The handlers are installed with SA_RESTART, and libsndfile repeats an interrupted read as well, so a read of a
     * stdin whose producer stalled would go on waiting behind the handler. /dev/null takes the place of stdin: that
     * read and every later one end with end of file. Async-signal-safe (open, dup2 and close), errno is kept.
     */
    void endStdinInput() noexcept;
}  // namespace rpitx::runtime
