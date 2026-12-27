/**
 * @file ts_source.cpp
 * @brief Transport stream packet source implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "ts_source.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <iostream>
#include <system_error>

namespace pidvb {
    TsSource::~TsSource() {
        if (descriptor_ != STDIN_FILENO) {
            close(descriptor_);
        }
    }

    TsReadStatus TsSource::read(TsPacket& packet, bool wait) {
        while (filled_ < packet.size()) {
            // A file is always readable; stdin may have nothing for a while, and a signal ends the call as well.
            pollfd input{.fd = descriptor_, .events = POLLIN, .revents = 0};
            if (poll(&input, 1, wait ? -1 : 0) <= 0) {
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
        if (lseek(descriptor_, 0, SEEK_SET) != 0) {
            return false;
        }
        filled_ = 0;
        return true;
    }

    std::unique_ptr<TsSource> makeTsSource(bool useStdin, const std::string& path) {
        if (useStdin) {
            return std::make_unique<TsSource>(STDIN_FILENO);
        }
        const int descriptor{open(path.c_str(), O_RDONLY | O_CLOEXEC)};
        if (descriptor < 0) {
            std::cerr << "[ERROR] Failed to open transport stream file '" << path
                      << "': " << std::system_category().message(errno) << std::endl;
            return nullptr;
        }
        return std::make_unique<TsSource>(descriptor);
    }
}  // namespace pidvb
