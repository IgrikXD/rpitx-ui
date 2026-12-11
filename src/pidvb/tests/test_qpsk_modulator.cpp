/**
 * @file test_qpsk_modulator.cpp
 * @brief Unit tests for the conversion of QPSK symbols into frequency deviations.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "qpsk_modulator.h"

namespace {
    using pidvb::QpskModulator;

    /**
     * @brief Symbol rate of the tests in symbols per second: a quarter turn within a symbol is 1000 Hz.
     */
    constexpr uint32_t SYMBOL_RATE{4'000};

    /**
     * @brief Largest distance of a deviation from its expected value in Hz: the deviations of the tests are
     *        whole hertz up to 3440, held in single precision.
     */
    constexpr float DEVIATION_TOLERANCE_HZ{0.01F};

    struct DeviationTestCase {
        std::string_view name;
        std::vector<uint8_t> symbols;
        std::vector<float> expectedDeviations;
    };

    /**
     * @brief Render a DeviationTestCase as its name and the number of symbols for gtest listings and failure
     *        messages.
     */
    void PrintTo(const DeviationTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {symbols=" << testCase.symbols.size() << "}";
    }

    /**
     * @brief Sequences of quadrants, from the quadrant 0 the carrier starts in, with the deviation behind every
     *        symbol.
     *
     * A step of n quarter turns is sent as 1.36 n times 1000 Hz, and the symbols before and behind it turn back
     * by 0.18 n each, so the steps of a sequence add up to the turn between its first and its last symbol. The
     * deviation of a step leaves the modulator one symbol later, when the step behind it is known. A step of
     * half a turn takes the direction the last step did not take: ahead at first, then back, then ahead again;
     * back behind a quarter turn ahead and ahead behind a quarter turn back.
     *
     * - A quarter turn ahead between symbols that stay: -180, 1360, -180.
     * - Half turns to and fro, steps +2 -2 +2 -2: -360, 2720 + 360, -2720 - 720, 2720 + 720, -2720 - 360, 360.
     * - A quarter turn ahead and half a turn back, steps +1 -2: -180, 1360 + 360, -2720 - 180, 360.
     */
    std::vector<DeviationTestCase> makeDeviationTestCases() {
        return {
            DeviationTestCase{.name = "NoTurn", .symbols = {0, 0, 0}, .expectedDeviations = {0.0F, 0.0F, 0.0F}},
            DeviationTestCase{.name               = "QuarterTurnAhead",
                              .symbols            = {0, 0, 1, 1, 1},
                              .expectedDeviations = {0.0F, 0.0F, -180.0F, 1'360.0F, -180.0F}},
            DeviationTestCase{.name               = "QuarterTurnBack",
                              .symbols            = {0, 0, 3, 3, 3},
                              .expectedDeviations = {0.0F, 0.0F, 180.0F, -1'360.0F, 180.0F}},
            DeviationTestCase{.name               = "HalfTurnsToAndFro",
                              .symbols            = {2, 0, 2, 0, 0, 0},
                              .expectedDeviations = {-360.0F, 3'080.0F, -3'440.0F, 3'440.0F, -3'080.0F, 360.0F}},
            DeviationTestCase{.name               = "HalfTurnBehindAQuarterTurnAhead",
                              .symbols            = {1, 3, 3, 3},
                              .expectedDeviations = {-180.0F, 1'720.0F, -2'900.0F, 360.0F}},
            DeviationTestCase{.name               = "HalfTurnBehindAQuarterTurnBack",
                              .symbols            = {3, 1, 1, 1},
                              .expectedDeviations = {180.0F, -1'720.0F, 2'900.0F, -360.0F}},
        };
    }
}  // namespace

class QpskModulatorDeviationTest : public ::testing::TestWithParam<DeviationTestCase> {};

/**
 * @brief Every step between two symbols is sent as a deviation raised by twice 0.18 of itself, with the two
 *        symbols beside it turning back by 0.18 of it.
 */
TEST_P(QpskModulatorDeviationTest, RaisesEveryStepAndLowersTheSymbolsBesideIt) {
    const auto& testCase{GetParam()};
    QpskModulator modulator{SYMBOL_RATE};
    std::vector<float> deviations;

    modulator.modulate(testCase.symbols, deviations);

    ASSERT_EQ(deviations.size(), testCase.expectedDeviations.size());
    for (std::size_t symbol{0}; symbol < deviations.size(); ++symbol) {
        SCOPED_TRACE("symbol " + std::to_string(symbol));
        EXPECT_NEAR(deviations[symbol], testCase.expectedDeviations[symbol], DEVIATION_TOLERANCE_HZ);
    }
}

INSTANTIATE_TEST_SUITE_P(SymbolSequences, QpskModulatorDeviationTest, ::testing::ValuesIn(makeDeviationTestCases()),
                         [](const ::testing::TestParamInfo<DeviationTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The deviations of a stream of symbols turn the carrier to the quadrant of its last symbol: no phase
 *        error adds up.
 *
 * Two hundred pseudo-random symbols are followed by three of one quadrant, the last two of which let the step
 * into it leave the modulator whole. The sum of the deviations in quarter turns is then a whole number that is
 * that quadrant modulo four.
 */
TEST(QpskModulatorTest, LeavesTheCarrierInTheQuadrantOfTheLastSymbol) {
    constexpr uint8_t lastQuadrant{3};
    std::vector<uint8_t> symbols;
    uint32_t state{1};
    for (int symbol{0}; symbol < 200; ++symbol) {
        state = (state * 1'103'515'245U) + 12'345U;
        symbols.push_back(static_cast<uint8_t>((state >> 16U) % 4U));
    }
    symbols.insert(symbols.end(), 3, lastQuadrant);
    QpskModulator modulator{SYMBOL_RATE};
    std::vector<float> deviations;

    modulator.modulate(symbols, deviations);

    const double quarterTurns{std::accumulate(deviations.begin(), deviations.end(), 0.0) / (SYMBOL_RATE / 4.0)};
    EXPECT_NEAR(quarterTurns, std::round(quarterTurns), 1e-3);
    EXPECT_EQ(std::lround(quarterTurns) & 3, lastQuadrant);
}

/**
 * @brief The largest deviation is that of half turns to and fro: 3.44 quarter turns a symbol, 0.86 of the
 *        symbol rate.
 */
TEST(QpskModulatorTest, StatesTheDeviationOfHalfTurnsToAndFroAsTheLargest) {
    const QpskModulator modulator{125'000};

    EXPECT_NEAR(modulator.maxDeviation(), 107'500.0F, 0.1F);
}

/**
 * @brief The symbols of a stream may arrive in any blocks: the deviations are the same.
 */
TEST(QpskModulatorTest, GoesOnWithTheNextBlockOfSymbolsWhereTheLastOneEnded) {
    const std::vector<uint8_t> symbols{2, 0, 1, 1, 3, 2, 0, 0};
    QpskModulator wholeModulator{SYMBOL_RATE};
    std::vector<float> expectedDeviations;
    wholeModulator.modulate(symbols, expectedDeviations);
    QpskModulator blockModulator{SYMBOL_RATE};
    std::vector<float> deviations;

    blockModulator.modulate(std::span{symbols}.first(3), deviations);
    blockModulator.modulate(std::span{symbols}.subspan(3), deviations);

    EXPECT_EQ(deviations, expectedDeviations);
}
