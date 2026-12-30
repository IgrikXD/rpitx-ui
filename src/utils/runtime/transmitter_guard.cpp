/**
 * @file transmitter_guard.cpp
 * @brief Guard process implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 30.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "transmitter_guard.h"

#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <system_error>

namespace rpitx::runtime {
    namespace {
        /**
         * @brief Run the guard process: wait for the end of the transmitter, then call release.
         *
         * @param transmitter Process of the transmitter, the parent of the guard.
         * @param release     Release of the hardware.
         */
        [[noreturn]] void guardTransmitter(pid_t transmitter, const std::function<void()>& release) {
            sigset_t everySignal;
            sigfillset(&everySignal);
            sigprocmask(SIG_BLOCK, &everySignal, nullptr);
            prctl(PR_SET_NAME, TransmitterGuard::GUARD_PROCESS_NAME);
            // The kernel sends the signal when the transmitter ends, however it ends.
            prctl(PR_SET_PDEATHSIG, SIGTERM);
            // Any other signal finds the transmitter still the parent.
            while (getppid() == transmitter) {
                sigwaitinfo(&everySignal, nullptr);
            }
            // What the release prints stays out of the output that the transmitter has left.
            if (const int sink{open("/dev/null", O_WRONLY)}; sink >= 0) {
                dup2(sink, STDOUT_FILENO);
                dup2(sink, STDERR_FILENO);
            }
            release();
            // Without the destructors and the output buffers that the guard has as a copy of the transmitter.
            _exit(0);
        }
    }  // namespace

    void TransmitterGuard::start(const std::function<void()>& release) {
        const pid_t transmitter{getpid()};
        guard_ = fork();
        if (guard_ < 0) {
            throw std::system_error{errno, std::system_category(), "cannot start the guard process"};
        }
        if (guard_ == 0) {
            guardTransmitter(transmitter, release);
        }
        // A process group of its own: a signal for the process group of the transmitter does not reach the guard.
        setpgid(guard_, guard_);
    }

    TransmitterGuard::~TransmitterGuard() {
        kill(guard_, SIGKILL);
        waitpid(guard_, nullptr, 0);
    }
}  // namespace rpitx::runtime
