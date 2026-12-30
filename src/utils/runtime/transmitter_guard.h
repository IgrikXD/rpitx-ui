/**
 * @file transmitter_guard.h
 * @brief Guard process that releases the hardware of a transmitter that ended without releasing it.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 30.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <sys/types.h>

#include <functional>
#include <memory>

namespace rpitx::runtime {
    /**
     * @brief Release of the hardware of a transmitter whose process ends without its destructors.
     *
     * SIGKILL, a crash or a call of exit() ends a process without the destructors that stop the DMA engine and the
     * clock generator and free the memory of the engine. The constructor starts the guard process, a copy of the
     * transmitter that waits for its end and then destroys its copies of the hardware objects, which releases the
     * hardware as the transmitter would have. A transmitter that ends by itself ends the guard in the destructor of
     * this object, ahead of the destructors of its hardware objects.
     *
     * A transmitter constructs the guard behind its last hardware object, while the carrier is off; an end ahead of
     * the constructor or behind the destructor is not covered: the carrier is off there, unless an exception has
     * ended the transmission. The guard process holds the transmitter lock until it has ended, so no other
     * transmitter starts into its release. It has a process group and a name of its own (GUARD_PROCESS_NAME) and
     * blocks every signal that can be blocked: a signal for the process group or for the name of the transmitter
     * leaves it running. What the release prints is discarded, so an output of the transmitter that nobody reads
     * any more does not hold the release up.
     */
    class TransmitterGuard {
    public:
        /**
         * @brief Process name of the guard; its command line stays the one of the transmitter.
         */
        static constexpr const char* GUARD_PROCESS_NAME{"rpitx-ui-guard"};

        /**
         * @brief Start the guard process.
         *
         * @param hardware Objects whose destructors release the hardware, in the order of their destruction. They
         *                 outlive this object.
         *
         * @throws std::system_error when the guard process cannot be started.
         */
        template <typename... Hardware>
        explicit TransmitterGuard(Hardware&... hardware) {
            start([&hardware...] { (std::destroy_at(&hardware), ...); });
        }

        /**
         * @brief End the guard process and wait for its end.
         */
        ~TransmitterGuard();

        TransmitterGuard(const TransmitterGuard&)            = delete;
        TransmitterGuard& operator=(const TransmitterGuard&) = delete;
        TransmitterGuard(TransmitterGuard&&)                 = delete;
        TransmitterGuard& operator=(TransmitterGuard&&)      = delete;

    private:
        /**
         * @brief Start the guard process, which calls release once the transmitter has ended.
         */
        void start(const std::function<void()>& release);

        pid_t guard_{-1};  ///< Guard process.
    };
}  // namespace rpitx::runtime
