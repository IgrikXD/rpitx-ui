/**
 * @file transmission_report.h
 * @brief Report of the start of a transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <string_view>

namespace rpitx::runtime {
    /**
     * @brief Report the start of a transmission on stdout, at the first call only.
     *
     * The UI shows the transmission from this line on. A transmitter calls the function right before its signal starts:
     * behind the start, an output that blocks would keep an unmodulated carrier on the air. Where the signal starts
     * with the input, the call stands in the loop that reads it.
     *
     * @param transmitter Name of the transmitter, the one of its binary.
     */
    void reportTransmissionStart(std::string_view transmitter);
}  // namespace rpitx::runtime
