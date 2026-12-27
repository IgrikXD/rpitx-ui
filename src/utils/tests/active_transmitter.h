/**
 * @file active_transmitter.h
 * @brief Stand-in for an active transmitter, next to which no other transmitter may start.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

#include "transmitter_lock.h"

/**
 * @brief Stands in for an active transmitter: as long as the object lives, no transmitter can start.
 *
 * It takes a shared lock on the lock file of the transmitters: tests that run in parallel hold it together, and the
 * exclusive lock of a transmitter is refused. While a real transmitter is active, the lock of that one has this effect
 * instead. A test process without root rights cannot open the lock file and holds nothing; a transmitter it starts
 * cannot open the file either and is refused for that reason.
 */
class ActiveTransmitter {
public:
    ActiveTransmitter()
        : descriptor_{open(std::string{rpitx::runtime::TRANSMITTER_LOCK_FILE}.c_str(), O_RDWR | O_CREAT | O_CLOEXEC,
                           S_IRUSR | S_IWUSR)} {
        if (descriptor_ >= 0) {
            flock(descriptor_, LOCK_SH | LOCK_NB);
        }
    }

    ~ActiveTransmitter() {
        if (descriptor_ >= 0) {
            close(descriptor_);
        }
    }

    ActiveTransmitter(const ActiveTransmitter&)            = delete;
    ActiveTransmitter& operator=(const ActiveTransmitter&) = delete;
    ActiveTransmitter(ActiveTransmitter&&)                 = delete;
    ActiveTransmitter& operator=(ActiveTransmitter&&)      = delete;

private:
    int descriptor_;
};
