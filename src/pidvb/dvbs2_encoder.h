/**
 * @file dvbs2_encoder.h
 * @brief DVB-S2 channel encoder for QPSK and short frames.
 *
 * Follows EN 302 307-1 for a single transport stream with constant coding and modulation: the baseband frame with
 * its header, the BCH and LDPC codes and the physical layer frame, without pilots.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "dvb_encoder.h"
#include "dvbs2_code_rate.h"

namespace pidvb {
    /**
     * @brief Number of symbols of the header of a physical layer frame.
     */
    inline constexpr std::size_t PLHEADER_SYMBOLS{90};

    /**
     * @brief Number of symbols that carry the bits of a frame.
     */
    inline constexpr std::size_t FRAME_SYMBOLS{FECFRAME_BITS / 2};

    /**
     * @brief DVB-S2 channel encoder: the packets fill one frame after another.
     *
     * @code
     * Dvbs2Encoder encoder{DVBS2_CODE_RATES.front()};
     * encoder.encode(packet, symbols);
     * @endcode
     */
    class Dvbs2Encoder final : public DvbEncoder {
    public:
        /**
         * @brief Construct an encoder for a code rate.
         * @param codeRate Entry of DVBS2_CODE_RATES.
         */
        explicit Dvbs2Encoder(const Dvbs2CodeRate& codeRate);

        [[nodiscard]] double bitsPerSymbol() const noexcept override;

        void encode(const TsPacket& packet, std::vector<uint8_t>& symbols) override;

    private:
        /**
         * @brief Append the symbols of the frame that the packets have filled.
         */
        void appendFrame(std::vector<uint8_t>& symbols);

        Dvbs2CodeRate codeRate_;
        std::array<uint8_t, PLHEADER_SYMBOLS> header_;   ///< Symbols of the header of every frame.
        std::array<uint8_t, FRAME_SYMBOLS> scrambling_;  ///< Quadrants by which the symbols behind it are turned.
        std::vector<uint8_t> frame_;                     ///< Frame under construction, its header not written yet.
        std::size_t firstPacketOffset_{0};               ///< Byte of its data field the first packet starts at.
        uint8_t packetChecksum_{0};                      ///< Checksum of the packet encoded last.
    };
}  // namespace pidvb
