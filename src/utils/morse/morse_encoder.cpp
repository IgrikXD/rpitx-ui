/**
 * @file morse_encoder.cpp
 * @brief Morse code CW OOK binary conversion implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 04.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "morse_encoder.h"

namespace rpitx::morse {
    std::string morseToCw(std::string_view morse) {
        std::string cw;
        cw.reserve(morse.size() * 4);
        for (const char c: morse) {
            switch (c) {
                case '.':
                    cw += "10";
                    break;
                case '-':
                    cw += "1110";
                    break;
                case ' ':
                    cw += '0';
                    break;
                default:
                    break;
            }
        }
        return cw;
    }
}  // namespace rpitx::morse
