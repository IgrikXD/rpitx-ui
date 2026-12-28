/**
 * @file transmission_report.cpp
 * @brief Report of the start of a transmission, implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include "transmission_report.h"

#include <iostream>

namespace rpitx::runtime {
    void reportTransmissionStart(std::string_view transmitter) noexcept {
        static bool reported{false};
        if (reported) {
            return;
        }
        std::cout << transmitter << ": transmission started." << std::endl;
        reported = true;
    }
}  // namespace rpitx::runtime
