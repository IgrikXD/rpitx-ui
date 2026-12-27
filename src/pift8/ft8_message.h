/**
 * @file ft8_message.h
 * @brief Packing of a message into the 77-bit payload of an FT8 transmission.
 *
 * Follows the source encoding of FT8 as defined by Franke, Somerville and Taylor ("The FT4
 * and FT8 Communication Protocols", QEX July/August 2020) and implemented by WSJT-X.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace pift8 {
    /**
     * @brief Number of bits of the payload every FT8 transmission carries.
     */
    inline constexpr std::size_t PAYLOAD_BITS{77};

    /**
     * @brief Payload of a transmission: one bit per element, in the order of transmission.
     */
    using Payload = std::array<bool, PAYLOAD_BITS>;

    /**
     * @brief Payload of a string of 0 and 1.
     */
    [[nodiscard]] constexpr Payload payloadOf(std::string_view bits) noexcept {
        Payload payload{};
        for (std::size_t i{0}; i < PAYLOAD_BITS; ++i) {
            payload[i] = bits[i] == '1';
        }
        return payload;
    }

    /**
     * @brief Longest free text message, in characters.
     */
    inline constexpr std::size_t MAX_FREE_TEXT_LENGTH{13};

    /**
     * @brief Type of an FT8 message: the layout of its payload.
     */
    enum class MessageType : uint8_t {
        Standard,     ///< Types 1 and 2: two callsigns (or CQ, DE, QRZ) and a grid, a report, RRR, RR73 or 73.
        Nonstandard,  ///< Type 4: a callsign of up to 11 characters and a hashed one, or CQ and the callsign.
        Telemetry,    ///< Type 0.5: up to 18 hexadecimal digits.
        FreeText,     ///< Type 0.0: up to 13 characters.
    };

    /**
     * @brief Message packed into the payload of a transmission.
     */
    struct PackedMessage {
        Payload payload{};
        MessageType type{MessageType::FreeText};
        std::string received;  ///< Text receivers print for the payload; empty if they print none.
    };

    /**
     * @brief Message in the form FT8 programs work with: letters in upper case, words separated by one space,
     *        no space at either end.
     */
    [[nodiscard]] std::string normalizeMessage(std::string_view message);

    /**
     * @brief Pack a message into the payload of one transmission.
     *
     * The type of the message is chosen as WSJT-X chooses it, except that a callsign that
     * starts with Q counts as a standard one, as the form of its characters says: WSJT-X
     * sends such a callsign as a nonstandard one, since no station has one. A message that
     * would not be received as written, but fits into a free text message, is sent as free
     * text instead. A callsign in angle brackets is sent as its hash, which receivers print
     * as the callsign once they have received it in full.
     *
     * @param message Message as normalizeMessage() returns it.
     * @return Payload, type and the text receivers print: the message itself, or what the
     *         protocol leaves of it when it cannot carry the message as written.
     */
    [[nodiscard]] PackedMessage packMessage(std::string_view message);
}  // namespace pift8
