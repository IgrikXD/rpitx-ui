/**
 * @file test_dvb_encoder.cpp
 * @brief Unit tests for the randomizer sequence that both DVB channel encoders share.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "dvb_encoder.h"
#include "dvb_receiver.h"

/**
 * @brief The randomizer sequence is the output of the shift register of the standards over its whole period of
 *        1503 bytes, the eight packets of DVB-S between two inverted sync bytes.
 *
 * Its first byte is the 00000011 the standards print next to the register.
 */
TEST(DvbEncoderRandomizerTest, GeneratesTheSequenceOfTheShiftRegisterOfTheStandards) {
    constexpr std::size_t period{1'503};

    const auto sequence{pidvb::randomizerSequence<period>()};

    EXPECT_EQ(sequence.front(), 0b00000011);
    EXPECT_EQ(std::vector<uint8_t>(sequence.begin(), sequence.end()), dvb_receiver::prbsBytes(period));
}
