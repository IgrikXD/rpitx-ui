/**
 * @file dvb_test_inputs.h
 * @brief Inputs the DVB unit tests share: pseudo-random transport stream packets and the checked lookup of a
 *        DVB-S2 code rate.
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
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "dvb_encoder.h"
#include "dvbs2_code_rate.h"

namespace dvb_test_inputs {
    /**
     * @brief Transport stream packets with pseudo-random content behind the sync byte, no two alike.
     */
    inline std::vector<pidvb::TsPacket> testPackets(std::size_t count) {
        std::vector<pidvb::TsPacket> packets(count);
        uint32_t state{1};
        for (pidvb::TsPacket& packet: packets) {
            for (uint8_t& byte: packet) {
                state = (state * 1'103'515'245U) + 12'345U;
                byte  = static_cast<uint8_t>(state >> 16U);
            }
            packet.front() = 0x47;
        }
        return packets;
    }

    /**
     * @brief DVB-S2 code rate of the code rate table with the given --fec value; throws when the table does not
     *        hold it.
     */
    inline const pidvb::Dvbs2CodeRate& dvbs2RateNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(pidvb::DVBS2_CODE_RATES, name, &pidvb::Dvbs2CodeRate::name)};
        if (entry == pidvb::DVBS2_CODE_RATES.end()) {
            throw std::invalid_argument{"DVBS2_CODE_RATES has no entry " + std::string{name}};
        }
        return *entry;
    }
}  // namespace dvb_test_inputs
