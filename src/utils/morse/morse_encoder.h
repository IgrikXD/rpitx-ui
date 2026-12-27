/**
 * @file morse_encoder.h
 * @brief Morse code lookup and CW OOK binary conversion.
 *
 * Provides a constexpr Morse code table (A-Z, 0-9, space, and punctuation),
 * functions to convert text characters into on-off keying (OOK) binary
 * strings suitable for RF transmission, and the divisor that gives the length
 * of a symbol at a speed in words per minute.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>

namespace rpitx::morse {
    /**
     * @brief Morse code entry mapping an ASCII character to its dit/dah pattern.
     */
    struct MorseEntry {
        char ch{};              ///< ASCII character (uppercase letter, digit, punctuation, or space).
        std::string_view dits;  ///< Morse pattern: '.' = dit, '-' = dah, ' ' = one more silent symbol.
    };

    /**
     * @brief Morse code table: A-Z, 0-9, space, and the punctuation of ITU-R M.1677-1 plus '!' and ';'.
     *
     * Each entry's dits field uses trailing spaces as inter-character gap (2 units).
     * Space character uses 4 dits of silence for inter-word gap.
     * Entries are sorted by ASCII code to allow binary-search lookup.
     */
    // clang-format off
    inline constexpr std::array<MorseEntry, 52> MORSE_TABLE{{
        {.ch = ' ',  .dits = "    "},
        {.ch = '!',  .dits = "-.-.--  "},
        {.ch = '"',  .dits = ".-..-.  "},
        {.ch = '\'', .dits = ".----.  "},
        {.ch = '(',  .dits = "-.--.  "},
        {.ch = ')',  .dits = "-.--.-  "},
        {.ch = '+',  .dits = ".-.-.  "},
        {.ch = ',',  .dits = "--..--  "},
        {.ch = '-',  .dits = "-....-  "},
        {.ch = '.',  .dits = ".-.-.-  "},
        {.ch = '/',  .dits = "-..-.  "},
        {.ch = '0',  .dits = "-----  "},
        {.ch = '1',  .dits = ".----  "},
        {.ch = '2',  .dits = "..---  "},
        {.ch = '3',  .dits = "...--  "},
        {.ch = '4',  .dits = "....-  "},
        {.ch = '5',  .dits = ".....  "},
        {.ch = '6',  .dits = "-....  "},
        {.ch = '7',  .dits = "--...  "},
        {.ch = '8',  .dits = "---..  "},
        {.ch = '9',  .dits = "----.  "},
        {.ch = ':',  .dits = "---...  "},
        {.ch = ';',  .dits = "-.-.-.  "},
        {.ch = '=',  .dits = "-...-  "},
        {.ch = '?',  .dits = "..--..  "},
        {.ch = '@',  .dits = ".--.-.  "},
        {.ch = 'A',  .dits = ".-  "},
        {.ch = 'B',  .dits = "-...  "},
        {.ch = 'C',  .dits = "-.-.  "},
        {.ch = 'D',  .dits = "-..  "},
        {.ch = 'E',  .dits = ".  "},
        {.ch = 'F',  .dits = "..-.  "},
        {.ch = 'G',  .dits = "--.  "},
        {.ch = 'H',  .dits = "....  "},
        {.ch = 'I',  .dits = "..  "},
        {.ch = 'J',  .dits = ".---  "},
        {.ch = 'K',  .dits = "-.-  "},
        {.ch = 'L',  .dits = ".-..  "},
        {.ch = 'M',  .dits = "--  "},
        {.ch = 'N',  .dits = "-.  "},
        {.ch = 'O',  .dits = "---  "},
        {.ch = 'P',  .dits = ".--.  "},
        {.ch = 'Q',  .dits = "--.-  "},
        {.ch = 'R',  .dits = ".-.  "},
        {.ch = 'S',  .dits = "...  "},
        {.ch = 'T',  .dits = "-  "},
        {.ch = 'U',  .dits = "..-  "},
        {.ch = 'V',  .dits = "...-  "},
        {.ch = 'W',  .dits = ".--  "},
        {.ch = 'X',  .dits = "-..-  "},
        {.ch = 'Y',  .dits = "-.--  "},
        {.ch = 'Z',  .dits = "--..  "},
    }};
    // clang-format on

    static_assert(std::ranges::is_sorted(MORSE_TABLE, {}, &MorseEntry::ch),
                  "MORSE_TABLE must be sorted by 'ch' in ascending ASCII order for lower_bound lookup");

    static_assert(std::ranges::all_of(MORSE_TABLE,
                                      [](const MorseEntry& entry) {
                                          const auto elements{entry.dits.substr(0, entry.dits.find_first_not_of(".-"))};
                                          return elements.empty() == (entry.ch == ' ') &&
                                                 entry.dits.substr(elements.size()) ==
                                                     (entry.ch == ' ' ? "    " : "  ");
                                      }),
                  "every MORSE_TABLE pattern must be dits and dahs followed by the 2 spaces of the character gap, the "
                  "space only the 4 spaces of the word gap");

    /**
     * @brief Look up the Morse pattern for a given ASCII character.
     * @param ch Input character (case-insensitive for letters).
     * @return Morse dit/dah pattern, or std::nullopt if the character is not in the table.
     */
    [[nodiscard]] inline std::optional<std::string_view> charToMorse(char ch) {
        const auto upper{static_cast<char>(std::toupper(static_cast<unsigned char>(ch)))};
        const auto* const it{std::ranges::lower_bound(MORSE_TABLE, upper, {}, &MorseEntry::ch)};
        if (it != MORSE_TABLE.end() && it->ch == upper) {
            return it->dits;
        }
        return std::nullopt;
    }

    /**
     * @brief Convert a Morse dit/dah pattern to a binary CW OOK string.
     *
     * Encoding: dit -> "10", dah -> "1110", space -> "0".
     * The resulting string contains only '0' and '1' characters.
     *
     * @param morse Morse pattern (e.g., ".-  " for 'A').
     * @return Binary CW string (e.g., "10111000" for 'A').
     */
    [[nodiscard]] std::string morseToCw(std::string_view morse);

    /**
     * @brief Divisor to convert words-per-minute to OOK symbol rate.
     *
     * The reference word PARIS with its word space is 50 symbols long and is sent N times a minute at N WPM,
     * so a symbol lasts 1.2 / N seconds.
     */
    inline constexpr float WPM_TO_SYMBOL_RATE_DIVISOR{1.2F};
}  // namespace rpitx::morse
