/**
 * @file transmitter_lock.cpp
 * @brief Transmitter lock implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "transmitter_lock.h"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <stdexcept>
#include <system_error>

namespace rpitx::runtime {
    TransmitterLock::TransmitterLock(const std::string& lockFile) {
        const int openedFile{open(lockFile.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, S_IRUSR | S_IWUSR)};
        if (openedFile < 0) {
            throw std::system_error{errno,
                                    std::system_category(),
                                    "cannot open the lock file " + lockFile + " (a transmitter has to be run as root)"};
        }
        if (flock(openedFile, LOCK_EX | LOCK_NB) == 0) {
            // Above the standard streams: without stdin the file opens as descriptor 0, which endStdinInput() replaces.
            descriptor_ = fcntl(openedFile, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        }
        const int lockError{errno};
        close(openedFile);
        if (descriptor_ < 0) {
            if (lockError == EWOULDBLOCK) {
                throw std::runtime_error{"another transmitter is active and holds the lock file " + lockFile +
                                         "; stop it first"};
            }
            throw std::system_error{lockError, std::system_category(), "cannot lock the file " + lockFile};
        }
    }

    TransmitterLock::~TransmitterLock() {
        close(descriptor_);
    }
}  // namespace rpitx::runtime
