/**
 * @file transmitter_lock.cpp
 * @brief Transmitter lock implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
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
        // Above the standard streams: without stdin the file opens as descriptor 0, which endStdinInput() replaces.
        descriptor_ = fcntl(openedFile, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        const int duplicationError{errno};
        close(openedFile);
        if (descriptor_ < 0) {
            throw std::system_error{duplicationError, std::system_category(), "cannot open the lock file " + lockFile};
        }
        if (flock(descriptor_, LOCK_EX | LOCK_NB) != 0) {
            const int lockError{errno};
            close(descriptor_);
            if (lockError != EWOULDBLOCK) {
                throw std::system_error{lockError, std::system_category(), "cannot lock the file " + lockFile};
            }
            throw std::runtime_error{"another transmitter is active and holds the lock file " + lockFile +
                                     "; stop it first"};
        }
    }

    TransmitterLock::~TransmitterLock() {
        close(descriptor_);
    }
}  // namespace rpitx::runtime
