/**
 * @file sstv_mode_lookup.h
 * @brief Checked lookup of a mode of the SSTV mode table for the unit tests.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 14.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>

#include "sstv_mode.h"

namespace sstv_mode_lookup {
    /**
     * @brief Mode of the mode table with the given --mode value; throws when the table does not hold it.
     */
    inline const pisstv::SstvMode& modeNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(pisstv::SSTV_MODES, name, &pisstv::SstvMode::name)};
        if (entry == pisstv::SSTV_MODES.end()) {
            throw std::invalid_argument{"SSTV_MODES has no entry " + std::string{name}};
        }
        return *entry;
    }
}  // namespace sstv_mode_lookup
