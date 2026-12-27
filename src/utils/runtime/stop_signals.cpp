/**
 * @file stop_signals.cpp
 * @brief Stop signal handler installation and the end of the stdin input.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "stop_signals.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <initializer_list>

namespace rpitx::runtime {
    void installStopSignalHandlers(void (*handler)(int)) noexcept {
        for (const int stopSignal: {SIGTERM, SIGINT, SIGQUIT, SIGPIPE}) {
            std::signal(stopSignal, handler);
        }

        // Read the disposition of SIGHUP without changing it: nohup starts the process with SIGHUP ignored.
        struct sigaction hangup{};
        if (sigaction(SIGHUP, nullptr, &hangup) != 0 || hangup.sa_handler != SIG_IGN) {
            std::signal(SIGHUP, handler);
        }
    }

    void endStdinInput() noexcept {
        const int savedErrno{errno};
        // With stdin closed, /dev/null opens as descriptor 0 and stays there.
        if (const int nullInput{open("/dev/null", O_RDONLY)}; nullInput > STDIN_FILENO) {
            dup2(nullInput, STDIN_FILENO);
            close(nullInput);
        }
        errno = savedErrno;
    }
}  // namespace rpitx::runtime
