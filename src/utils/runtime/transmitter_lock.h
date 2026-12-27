/**
 * @file transmitter_lock.h
 * @brief Lock that lets only one transmitter at a time drive the hardware.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <string>
#include <string_view>

namespace rpitx::runtime {
    /**
     * @brief Lock file of the transmitters; only root can create files in /run, and a reboot empties it.
     */
    inline constexpr std::string_view TRANSMITTER_LOCK_FILE{"/run/rpitx-ui.lock"};

    /**
     * @brief Exclusive right of one transmitter to the hardware that the transmitters share: the DMA channel, the
     *        clock generators and the carrier GPIO.
     *
     * A transmitter constructs the lock ahead of its first librpitx object and destroys it behind the last one. The
     * lock is an exclusive flock() on the lock file, which the kernel releases however the process ends, so a killed
     * transmitter locks nobody out. The lock file is never removed: a transmitter that still has the removed file open
     * and one that creates it anew would hold the lock at the same time.
     */
    class TransmitterLock {
    public:
        /**
         * @brief Take the lock, or refuse at once when another transmitter holds it.
         *
         * @param lockFile Path of the lock file, which is created when it does not exist.
         *
         * @throws std::runtime_error when another transmitter holds the lock.
         * @throws std::system_error when the lock file cannot be opened or locked for another reason.
         */
        explicit TransmitterLock(const std::string& lockFile = std::string{TRANSMITTER_LOCK_FILE});

        ~TransmitterLock();

        TransmitterLock(const TransmitterLock&)            = delete;
        TransmitterLock& operator=(const TransmitterLock&) = delete;
        TransmitterLock(TransmitterLock&&)                 = delete;
        TransmitterLock& operator=(TransmitterLock&&)      = delete;

    private:
        int descriptor_{-1};  ///< Open lock file: the lock is released when it is closed.
    };
}  // namespace rpitx::runtime
