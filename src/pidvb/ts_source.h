/**
 * @file ts_source.h
 * @brief Packets of an MPEG transport stream from a file or from stdin.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "dvb_encoder.h"

namespace pidvb {
    /**
     * @brief Outcome of TsSource::read().
     */
    enum class TsReadStatus : uint8_t {
        Packet,   ///< A packet was read.
        Pending,  ///< The producer of stdin has not delivered a whole packet yet.
        End,      ///< The input has ended.
        Error,    ///< The input is no transport stream or could not be read (see TsSource::lastError()).
    };

    /**
     * @brief Packets of an MPEG transport stream.
     *
     * A modulator goes on sending while the producer of stdin is late, so a read need not wait for it: a transmitter
     * sends null packets until the next one arrives.
     */
    class TsSource {
    public:
        /**
         * @brief Construct a source over an open descriptor.
         * @param descriptor Descriptor; closed on destruction unless it is stdin.
         */
        explicit TsSource(int descriptor) noexcept : descriptor_{descriptor} {
        }

        TsSource(const TsSource&)            = delete;
        TsSource& operator=(const TsSource&) = delete;
        TsSource(TsSource&&)                 = delete;
        TsSource& operator=(TsSource&&)      = delete;

        ~TsSource();

        /**
         * @brief Read the next packet.
         * @param packet Destination, the same one until Packet is returned: it keeps the part of a packet read so far.
         * @param wait   Wait for the producer of stdin instead of returning Pending.
         */
        [[nodiscard]] TsReadStatus read(TsPacket& packet, bool wait = false);

        /**
         * @brief Go back to the first packet of the file, dropping the part of a packet read so far.
         * @return false when the input is not seekable.
         */
        [[nodiscard]] bool rewind() noexcept;

        /**
         * @brief Message describing the last Error result.
         */
        [[nodiscard]] std::string_view lastError() const noexcept {
            return lastError_;
        }

    private:
        int descriptor_;
        std::size_t filled_{0};  ///< Bytes of the current packet read so far.
        std::string lastError_;
    };

    /**
     * @brief Open the input: stdin or the file at path; prints a diagnostic to stderr and returns nullptr on failure.
     */
    [[nodiscard]] std::unique_ptr<TsSource> makeTsSource(bool useStdin, const std::string& path);
}  // namespace pidvb
