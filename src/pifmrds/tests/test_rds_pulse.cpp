/**
 * @file test_rds_pulse.cpp
 * @brief Unit tests for the RDS biphase data-shaping pulse.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "rds_pulse.h"

/**
 * @brief A bit lasts 48 cycles of the 57 kHz subcarrier (EN 50067:1998 1.5), four samples each at 228 kHz, and
 *        the pulse three bits.
 */
TEST(RdsPulseTest, SpansThreeBitsOfFortyEightSubcarrierCycles) {
    EXPECT_EQ(RDS_SAMPLES_PER_BIT, 48U * 4U);
    EXPECT_EQ(rdsPulse().size(), 3U * 48U * 4U);
}

namespace {
    /**
     * @brief Sample rate of the pulse in Hz.
     */
    constexpr double SAMPLE_RATE{228'000.0};

    /**
     * @brief Shaped biphase symbol of a logic 1 by EN 50067:1998 1.7, at a time from its centre in seconds.
     *
     * Equation (1) makes the symbol an impulse followed, half a bit later, by its negative; equation (3) passes
     * them through the filter HT(f) = cos(pi f td / 4) up to 2 / td, with td = 1 / 1187.5 s. With the centre of
     * the pair at 0, the symbol is the integral over the pass band of
     * HT(f) * (cos(2 pi f (t + td / 4)) - cos(2 pi f (t - td / 4))), taken here by the midpoint rule. The scale
     * is left open: pulses are compared at their peaks.
     */
    double biphaseSymbol(double secondsFromCentre) {
        constexpr double bitPeriod{1.0 / 1'187.5};
        constexpr double cutoff{2.0 / bitPeriod};
        constexpr int steps{100};
        double symbol{0.0};
        for (int step{0}; step < steps; ++step) {
            const double frequency{(step + 0.5) * cutoff / steps};
            const double turn{2.0 * std::numbers::pi * frequency};
            symbol += std::cos(std::numbers::pi * frequency * bitPeriod / 4.0) *
                      (std::cos(turn * (secondsFromCentre + (bitPeriod / 4.0))) -
                       std::cos(turn * (secondsFromCentre - (bitPeriod / 4.0))));
        }
        return symbol;
    }

    /**
     * @brief Samples divided by the largest magnitude among them.
     */
    std::vector<double> normalised(const std::vector<double>& samples) {
        const double peak{std::abs(*std::ranges::max_element(
            samples, [](double left, double right) { return std::abs(left) < std::abs(right); }))};
        std::vector<double> scaled(samples.size());
        std::ranges::transform(samples, scaled.begin(), [peak](double sample) { return sample / peak; });
        return scaled;
    }
}  // namespace

/**
 * @brief The pulse is the shaped biphase symbol of a logic 1 of the standard, centred in the middle of its
 *        three bits.
 *
 * Both are scaled to a peak of 1. The pulse is stored in single precision, which is good for 1e-7; the
 * integration of the reference adds 2e-8.
 */
TEST(RdsPulseTest, IsTheShapedBiphaseSymbolOfTheStandard) {
    const std::span<const float> pulse{rdsPulse()};
    const double centre{static_cast<double>(pulse.size()) / 2.0};
    std::vector<double> expectedSymbol(pulse.size());
    for (std::size_t sample{0}; sample < expectedSymbol.size(); ++sample) {
        expectedSymbol[sample] = biphaseSymbol((static_cast<double>(sample) - centre) / SAMPLE_RATE);
    }

    const std::vector<double> symbol{normalised({pulse.begin(), pulse.end()})};

    const std::vector<double> expected{normalised(expectedSymbol)};
    for (std::size_t sample{0}; sample < symbol.size(); ++sample) {
        SCOPED_TRACE("sample " + std::to_string(sample));
        EXPECT_NEAR(symbol[sample], expected[sample], 1e-6);
    }
}

/**
 * @brief The overlap peak is the largest magnitude three pulses a bit apart can add up to, whatever the bits
 *        they carry.
 *
 * Three pulses overlap at every sample; with the sign of the first one fixed, the other two take all four
 * combinations of signs.
 */
TEST(RdsPulseTest, GivesTheLargestSumOfThreeOverlappingPulsesAsTheOverlapPeak) {
    constexpr std::array<std::array<float, 2>, 4> signs{{{1.0F, 1.0F}, {1.0F, -1.0F}, {-1.0F, 1.0F}, {-1.0F, -1.0F}}};
    const std::span<const float> pulse{rdsPulse()};
    float largestSum{0.0F};
    for (std::size_t sample{0}; sample < RDS_SAMPLES_PER_BIT; ++sample) {
        for (const auto& [second, third]: signs) {
            largestSum = std::max(largestSum,
                                  std::abs(pulse[sample] + (second * pulse[sample + RDS_SAMPLES_PER_BIT]) +
                                           (third * pulse[sample + (2 * RDS_SAMPLES_PER_BIT)])));
        }
    }

    EXPECT_FLOAT_EQ(rdsBiphasePulseOverlapPeak(), largestSum);
}
