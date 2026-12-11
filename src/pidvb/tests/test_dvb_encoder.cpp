/**
 * @file test_dvb_encoder.cpp
 * @brief Unit tests for the parts both DVB channel encoders share: the QPSK mapping and the randomizer sequence.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "dvb_encoder.h"
#include "dvb_receiver.h"

namespace {
    using pidvb::qpskQuadrant;
    using pidvb::randomizerSequence;

    struct QuadrantTestCase {
        std::string_view name;
        uint32_t i{};
        uint32_t q{};
        uint8_t expectedQuadrant{};
    };

    /**
     * @brief Render a QuadrantTestCase as its name, the bit pair and the expected quadrant for gtest listings and
     *        failure messages.
     */
    void PrintTo(const QuadrantTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {i=" << testCase.i << ", q=" << testCase.q
            << ", expectedQuadrant=" << static_cast<int>(testCase.expectedQuadrant) << "}";
    }

    /**
     * @brief The four bit pairs I, Q with their place in the constellation of figure 5 of EN 300 421 and figure 9
     *        of EN 302 307-1: 00 at 45 degrees, 10 at 135, 11 at 225 and 01 at 315 degrees, the quadrants 0 - 3.
     */
    std::vector<QuadrantTestCase> makeQuadrantTestCases() {
        return {
            QuadrantTestCase{.name = "BothZero", .i = 0, .q = 0, .expectedQuadrant = 0},
            QuadrantTestCase{.name = "IOne", .i = 1, .q = 0, .expectedQuadrant = 1},
            QuadrantTestCase{.name = "BothOne", .i = 1, .q = 1, .expectedQuadrant = 2},
            QuadrantTestCase{.name = "QOne", .i = 0, .q = 1, .expectedQuadrant = 3},
        };
    }
}  // namespace

class DvbEncoderQuadrantTest : public ::testing::TestWithParam<QuadrantTestCase> {};

/**
 * @brief A bit pair is sent in the quadrant the Gray-coded constellation of both standards gives it.
 */
TEST_P(DvbEncoderQuadrantTest, MapsABitPairToItsQuadrantOfTheConstellation) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(qpskQuadrant(testCase.i, testCase.q), testCase.expectedQuadrant);
}

INSTANTIATE_TEST_SUITE_P(BitPairs, DvbEncoderQuadrantTest, ::testing::ValuesIn(makeQuadrantTestCases()),
                         [](const ::testing::TestParamInfo<QuadrantTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The randomizer sequence is the output of the shift register of the standards over its whole period of
 *        1503 bytes, the eight packets of DVB-S between two inverted sync bytes.
 *
 * Its first byte is the 00000011 the standards print next to the register.
 */
TEST(DvbEncoderRandomizerTest, GeneratesTheSequenceOfTheShiftRegisterOfTheStandards) {
    constexpr std::size_t period{1'503};

    const auto sequence{randomizerSequence<period>()};

    EXPECT_EQ(sequence.front(), 0b00000011);
    EXPECT_EQ(std::vector<uint8_t>(sequence.begin(), sequence.end()), dvb_receiver::prbsBytes(period));
}
