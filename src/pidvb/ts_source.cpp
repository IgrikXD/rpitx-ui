/**
 * @file ts_source.cpp
 * @brief Transport stream packet source implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "ts_source.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <iostream>
#include <system_error>
#include <utility>

namespace pidvb {
    TsSource::TsSource(int descriptor, std::string description) noexcept
        : descriptor_{descriptor}, description_{std::move(description)} {
    }

    TsSource::~TsSource() {
        if (descriptor_ != STDIN_FILENO) {
            close(descriptor_);
        }
    }

    TsReadStatus TsSource::read(TsPacket& packet) {
        while (filled_ < packet.size()) {
            // A file is always readable; stdin may have nothing for a while, and a signal ends the call as well.
            pollfd input{.fd = descriptor_, .events = POLLIN, .revents = 0};
            if (poll(&input, 1, 0) <= 0) {
                return TsReadStatus::Pending;
            }
            const ssize_t count{::read(descriptor_, packet.data() + filled_, packet.size() - filled_)};
            if (count < 0) {
                if (errno == EINTR) {
                    continue;
                }
                lastError_ = "failed to read the transport stream: " + std::system_category().message(errno);
                return TsReadStatus::Error;
            }
            if (count == 0) {
                // A last packet that is not whole is dropped.
                filled_ = 0;
                return TsReadStatus::End;
            }
            filled_ += static_cast<std::size_t>(count);
        }
        filled_ = 0;
        if (packet.front() != TS_SYNC_BYTE) {
            lastError_ = "the input is not a transport stream of 188-byte packets (a packet does not start with 0x47)";
            return TsReadStatus::Error;
        }
        return TsReadStatus::Packet;
    }

    bool TsSource::rewind() noexcept {
        return lseek(descriptor_, 0, SEEK_SET) == 0;
    }

    std::unique_ptr<TsSource> makeTsSource(bool useStdin, const std::string& path) {
        if (useStdin) {
            return std::make_unique<TsSource>(STDIN_FILENO, "stdin");
        }
        const int descriptor{open(path.c_str(), O_RDONLY | O_CLOEXEC)};
        if (descriptor < 0) {
            std::cerr << "[ERROR] Cannot open the transport stream '" << path
                      << "': " << std::system_category().message(errno) << std::endl;
            return nullptr;
        }
        return std::make_unique<TsSource>(descriptor, "file");
    }
}  // namespace pidvb
