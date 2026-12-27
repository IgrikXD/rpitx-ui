/**
 * @file baudot_encoder.h
 * @brief Encoding of text into the five-bit Baudot code (ITA2) of radioteletype.
 *
 * The figures case follows the US teleprinters ("$" on D, BELL on S), the
 * variant amateur RTTY uses and fldigi and minimodem decode by default.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 14.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace pirtty {
    /**
     * @brief Number of data bits of a Baudot code.
     */
    inline constexpr int BAUDOT_CODE_BITS{5};

    /**
     * @brief Case a receiver prints a Baudot code in.
     */
    enum class BaudotCase : std::uint8_t {
        Letters,  ///< Printed in letters case (after LTRS).
        Figures,  ///< Printed in figures case (after FIGS).
        Both,     ///< Printed in either case (space, carriage return, line feed).
    };

    /**
     * @brief Baudot code of an ASCII character.
     */
    struct BaudotCharacter {
        char ch{};                ///< ASCII character (upper case for letters).
        std::uint8_t code{};      ///< Five-bit code, the first data bit on the air as bit 0.
        BaudotCase letterCase{};  ///< Case the code prints the character in.
    };

    /**
     * @brief ITA2 alphabet with the figures case of the US teleprinters.
     *
     * Entries are sorted by ASCII code to allow binary-search lookup.
     */
    // clang-format off
    inline constexpr std::array<BaudotCharacter, 55> BAUDOT_TABLE{{
        {.ch = '\a', .code = 0x05, .letterCase = BaudotCase::Figures},
        {.ch = '\n', .code = 0x02, .letterCase = BaudotCase::Both},
        {.ch = '\r', .code = 0x08, .letterCase = BaudotCase::Both},
        {.ch = ' ',  .code = 0x04, .letterCase = BaudotCase::Both},
        {.ch = '!',  .code = 0x0D, .letterCase = BaudotCase::Figures},
        {.ch = '"',  .code = 0x11, .letterCase = BaudotCase::Figures},
        {.ch = '#',  .code = 0x14, .letterCase = BaudotCase::Figures},
        {.ch = '$',  .code = 0x09, .letterCase = BaudotCase::Figures},
        {.ch = '&',  .code = 0x1A, .letterCase = BaudotCase::Figures},
        {.ch = '\'', .code = 0x0B, .letterCase = BaudotCase::Figures},
        {.ch = '(',  .code = 0x0F, .letterCase = BaudotCase::Figures},
        {.ch = ')',  .code = 0x12, .letterCase = BaudotCase::Figures},
        {.ch = ',',  .code = 0x0C, .letterCase = BaudotCase::Figures},
        {.ch = '-',  .code = 0x03, .letterCase = BaudotCase::Figures},
        {.ch = '.',  .code = 0x1C, .letterCase = BaudotCase::Figures},
        {.ch = '/',  .code = 0x1D, .letterCase = BaudotCase::Figures},
        {.ch = '0',  .code = 0x16, .letterCase = BaudotCase::Figures},
        {.ch = '1',  .code = 0x17, .letterCase = BaudotCase::Figures},
        {.ch = '2',  .code = 0x13, .letterCase = BaudotCase::Figures},
        {.ch = '3',  .code = 0x01, .letterCase = BaudotCase::Figures},
        {.ch = '4',  .code = 0x0A, .letterCase = BaudotCase::Figures},
        {.ch = '5',  .code = 0x10, .letterCase = BaudotCase::Figures},
        {.ch = '6',  .code = 0x15, .letterCase = BaudotCase::Figures},
        {.ch = '7',  .code = 0x07, .letterCase = BaudotCase::Figures},
        {.ch = '8',  .code = 0x06, .letterCase = BaudotCase::Figures},
        {.ch = '9',  .code = 0x18, .letterCase = BaudotCase::Figures},
        {.ch = ':',  .code = 0x0E, .letterCase = BaudotCase::Figures},
        {.ch = ';',  .code = 0x1E, .letterCase = BaudotCase::Figures},
        {.ch = '?',  .code = 0x19, .letterCase = BaudotCase::Figures},
        {.ch = 'A',  .code = 0x03, .letterCase = BaudotCase::Letters},
        {.ch = 'B',  .code = 0x19, .letterCase = BaudotCase::Letters},
        {.ch = 'C',  .code = 0x0E, .letterCase = BaudotCase::Letters},
        {.ch = 'D',  .code = 0x09, .letterCase = BaudotCase::Letters},
        {.ch = 'E',  .code = 0x01, .letterCase = BaudotCase::Letters},
        {.ch = 'F',  .code = 0x0D, .letterCase = BaudotCase::Letters},
        {.ch = 'G',  .code = 0x1A, .letterCase = BaudotCase::Letters},
        {.ch = 'H',  .code = 0x14, .letterCase = BaudotCase::Letters},
        {.ch = 'I',  .code = 0x06, .letterCase = BaudotCase::Letters},
        {.ch = 'J',  .code = 0x0B, .letterCase = BaudotCase::Letters},
        {.ch = 'K',  .code = 0x0F, .letterCase = BaudotCase::Letters},
        {.ch = 'L',  .code = 0x12, .letterCase = BaudotCase::Letters},
        {.ch = 'M',  .code = 0x1C, .letterCase = BaudotCase::Letters},
        {.ch = 'N',  .code = 0x0C, .letterCase = BaudotCase::Letters},
        {.ch = 'O',  .code = 0x18, .letterCase = BaudotCase::Letters},
        {.ch = 'P',  .code = 0x16, .letterCase = BaudotCase::Letters},
        {.ch = 'Q',  .code = 0x17, .letterCase = BaudotCase::Letters},
        {.ch = 'R',  .code = 0x0A, .letterCase = BaudotCase::Letters},
        {.ch = 'S',  .code = 0x05, .letterCase = BaudotCase::Letters},
        {.ch = 'T',  .code = 0x10, .letterCase = BaudotCase::Letters},
        {.ch = 'U',  .code = 0x07, .letterCase = BaudotCase::Letters},
        {.ch = 'V',  .code = 0x1E, .letterCase = BaudotCase::Letters},
        {.ch = 'W',  .code = 0x13, .letterCase = BaudotCase::Letters},
        {.ch = 'X',  .code = 0x1D, .letterCase = BaudotCase::Letters},
        {.ch = 'Y',  .code = 0x15, .letterCase = BaudotCase::Letters},
        {.ch = 'Z',  .code = 0x11, .letterCase = BaudotCase::Letters},
    }};
    // clang-format on

    static_assert(std::ranges::is_sorted(BAUDOT_TABLE, {}, &BaudotCharacter::ch),
                  "BAUDOT_TABLE must be sorted by 'ch' in ascending ASCII order for lower_bound lookup");

    /**
     * @brief Look up the Baudot code of an ASCII character.
     * @param ch Input character (case-insensitive for letters).
     * @return Baudot code and case, or std::nullopt if ITA2 has no such character.
     */
    [[nodiscard]] inline std::optional<BaudotCharacter> charToBaudot(char ch) {
        const auto upper{static_cast<char>(std::toupper(static_cast<unsigned char>(ch)))};
        const auto* const it{std::ranges::lower_bound(BAUDOT_TABLE, upper, {}, &BaudotCharacter::ch)};
        if (it != BAUDOT_TABLE.end() && it->ch == upper) {
            return *it;
        }
        return std::nullopt;
    }

    /**
     * @brief Encode a message as the Baudot codes of one RTTY transmission.
     *
     * Two LTRS codes the receiver synchronises on and a carriage return and line
     * feed lead in, a carriage return and line feed end the message. A letter or
     * figure is preceded by LTRS or FIGS whenever the receiver may be in the other
     * case, also after a space in figures case: a receiver that unshifts on space
     * returns to letters there. Characters ITA2 does not have are skipped.
     *
     * @param message Text to encode; letters are sent in upper case.
     * @return Codes in the order of transmission.
     */
    [[nodiscard]] std::vector<std::uint8_t> encodeMessage(std::string_view message);
}  // namespace pirtty
