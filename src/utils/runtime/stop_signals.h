/**
 * @file stop_signals.h
 * @brief Stop signal handling of a transmitter: the handler installation and the stop request.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

namespace rpitx::runtime {
    /**
     * @brief Install the handler for the stop signals SIGTERM, SIGINT, SIGQUIT, SIGTSTP, SIGPIPE and SIGHUP.
     *
     * Their default action ends the process, or suspends it on SIGTSTP, without the destructors that stop the DMA
     * engine and the clock generator. A SIGHUP ignored from the start, as nohup leaves it, stays ignored. The handler
     * also ends the stdin input: a read of stdin that waits for its producer and every later one end with end of file.
     */
    void installStopSignalHandlers() noexcept;

    /**
     * @brief Whether a stop signal has asked the transmitter to stop.
     */
    [[nodiscard]] bool stopRequested() noexcept;
}  // namespace rpitx::runtime
