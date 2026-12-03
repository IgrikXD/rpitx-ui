/**
 * @file ts_source.h
 * @brief Packets of an MPEG transport stream from a file or from stdin.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "dvb_encoder.h"

namespace pidvb {
    /**
     * @brief Outcome of TsSource::read().
     */
    enum class TsReadStatus {
        Packet,   ///< A packet was read.
        Pending,  ///< The producer of stdin has not delivered a whole packet yet.
        End,      ///< The input has ended.
        Error,    ///< The input is no transport stream or could not be read (see TsSource::lastError()).
    };

    /**
     * @brief Packets of an MPEG transport stream.
     *
     * A read never waits for the producer of stdin: the DVB standards keep the modulator sending, so a transmitter
     * sends null packets for the time in which the producer is late.
     */
    class TsSource {
    public:
        /**
         * @brief Construct a source over an open descriptor.
         * @param descriptor  Descriptor; closed on destruction unless it is stdin.
         * @param description One-line description of the input for startup logging.
         */
        TsSource(int descriptor, std::string description) noexcept;

        TsSource(const TsSource&)            = delete;
        TsSource& operator=(const TsSource&) = delete;
        TsSource(TsSource&&)                 = delete;
        TsSource& operator=(TsSource&&)      = delete;

        ~TsSource();

        /**
         * @brief Read the next packet.
         * @param packet Destination; holds a whole packet when Packet is returned.
         */
        [[nodiscard]] TsReadStatus read(TsPacket& packet);

        /**
         * @brief Go back to the first packet of the file.
         * @return false when the input is not seekable.
         */
        [[nodiscard]] bool rewind() noexcept;

        /**
         * @brief Message describing the last Error result.
         */
        [[nodiscard]] std::string_view lastError() const noexcept {
            return lastError_;
        }

        /**
         * @brief One-line description of the input for startup logging.
         */
        [[nodiscard]] const std::string& description() const noexcept {
            return description_;
        }

    private:
        int descriptor_;
        std::string description_;
        std::size_t filled_{0};  ///< Bytes of the current packet read so far.
        std::string lastError_;
    };

    /**
     * @brief Open the input: stdin or the file at path; prints a diagnostic to stderr and returns nullptr on failure.
     */
    [[nodiscard]] std::unique_ptr<TsSource> makeTsSource(bool useStdin, const std::string& path);
}  // namespace pidvb
