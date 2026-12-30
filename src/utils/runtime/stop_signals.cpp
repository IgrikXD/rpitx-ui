/**
 * @file stop_signals.cpp
 * @brief Stop signal handling of a transmitter, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "stop_signals.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <initializer_list>

namespace rpitx::runtime {
    namespace {
        /**
         * @brief Atomic shutdown flag accessed from a signal handler.
         *
         * Uses int (not bool) because std::atomic<bool> is not always lock-free
         * on 32-bit ARMv6 (default Raspberry Pi OS 32-bit target). The
         * static_assert below fails fast on any platform where the chosen type
         * is not lock-free.
         */
        std::atomic<int> running{1};
        static_assert(std::atomic<int>::is_always_lock_free,
                      "std::atomic<int> must be lock-free for signal-handler access");

        /**
         * @brief Descriptor of /dev/null, which takes the place of stdin at a stop signal.
         */
        int nullInput{-1};

        /**
         * @brief Stop signal handler: requests the stop and ends the stdin input.
         *
         * The handlers are installed with SA_RESTART, and libsndfile repeats an interrupted read as well, so a read of
         * a stdin whose producer stalled would go on waiting behind the handler. /dev/null takes the place of stdin:
         * that read and every later one end with end of file. Async-signal-safe (dup2), errno is kept.
         */
        void handleSignal([[maybe_unused]] int sig) noexcept {
            const int savedErrno{errno};
            running.store(0, std::memory_order_relaxed);
            dup2(nullInput, STDIN_FILENO);
            errno = savedErrno;
        }
    }  // namespace

    void installStopSignalHandlers() noexcept {
        // Without stdin it opens as descriptor 0, so that no later file takes the descriptor the handler replaces.
        nullInput = open("/dev/null", O_RDONLY);

        for (const int stopSignal: {SIGTERM, SIGINT, SIGQUIT, SIGTSTP, SIGPIPE}) {
            std::signal(stopSignal, handleSignal);
        }

        // Read the disposition of SIGHUP without changing it: nohup starts the process with SIGHUP ignored.
        struct sigaction hangup{};
        if (sigaction(SIGHUP, nullptr, &hangup) != 0 || hangup.sa_handler != SIG_IGN) {
            std::signal(SIGHUP, handleSignal);
        }
    }

    bool stopRequested() noexcept {
        return running.load(std::memory_order_relaxed) == 0;
    }
}  // namespace rpitx::runtime
