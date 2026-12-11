/**
 * @file test_chirp_generator.cpp
 * @brief Unit tests for the sinusoidal frequency sweep of the chirp transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "chirp_generator.h"

namespace {
    using pichirp::ChirpGenerator;

    /**
     * @brief RF bandwidth of the test sweeps in Hz: the carrier moves 5 kHz either side of its centre.
     */
    constexpr float BANDWIDTH_HZ{10'000.0F};

    /**
     * @brief Samples of one cycle of the test sweeps: its quarters and its twelfth fall on whole samples.
     */
    constexpr int PERIOD_SAMPLES{1'200};

    /**
     * @brief Tolerance of a deviation in Hz: twice the spacing of float values at 5 kHz.
     */
    constexpr float DEVIATION_TOLERANCE_HZ{1e-3F};

    struct CyclePointTestCase {
        std::string_view name;
        std::size_t sampleIndex{};
        float expectedDeviation{};
    };

    /**
     * @brief Render a CyclePointTestCase as its name, the sample and the expected deviation for gtest listings
     *        and failure messages.
     */
    void PrintTo(const CyclePointTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sampleIndex=" << testCase.sampleIndex
            << ", expectedDeviation=" << testCase.expectedDeviation << "}";
    }

    /**
     * @brief Points of the first cycle at which a sine is known exactly: 0, 30, 90, 180 and 270 degrees.
     */
    std::vector<CyclePointTestCase> makeCyclePointTestCases() {
        return {
            CyclePointTestCase{.name = "Start", .sampleIndex = 0, .expectedDeviation = 0.0F},
            CyclePointTestCase{.name = "Twelfth", .sampleIndex = 100, .expectedDeviation = 2'500.0F},
            CyclePointTestCase{.name = "Quarter", .sampleIndex = 300, .expectedDeviation = 5'000.0F},
            CyclePointTestCase{.name = "Half", .sampleIndex = 600, .expectedDeviation = 0.0F},
            CyclePointTestCase{.name = "ThreeQuarters", .sampleIndex = 900, .expectedDeviation = -5'000.0F},
        };
    }
}  // namespace

class ChirpGeneratorCyclePointTest : public ::testing::TestWithParam<CyclePointTestCase> {};

/**
 * @brief The deviation follows a sine of the cycle whose peak is half the bandwidth.
 *
 * The twelfth of the cycle tells the sine from a linear ramp, which would be at a third of the peak there
 * instead of at half of it.
 */
TEST_P(ChirpGeneratorCyclePointTest, FollowsASineWithAPeakOfHalfTheBandwidth) {
    const auto& testCase{GetParam()};
    ChirpGenerator chirpGenerator{BANDWIDTH_HZ, PERIOD_SAMPLES};
    std::vector<float> cycle(static_cast<std::size_t>(PERIOD_SAMPLES));

    chirpGenerator.fill(cycle);

    EXPECT_NEAR(cycle[testCase.sampleIndex], testCase.expectedDeviation, DEVIATION_TOLERANCE_HZ);
}

INSTANTIATE_TEST_SUITE_P(CyclePoints, ChirpGeneratorCyclePointTest, ::testing::ValuesIn(makeCyclePointTestCases()),
                         [](const ::testing::TestParamInfo<CyclePointTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Every cycle of the sweep repeats the first one sample for sample.
 */
TEST(ChirpGeneratorTest, RepeatsTheCycle) {
    const auto periodSamples{static_cast<std::size_t>(PERIOD_SAMPLES)};
    ChirpGenerator chirpGenerator{BANDWIDTH_HZ, PERIOD_SAMPLES};
    std::vector<float> firstCycle(periodSamples);
    std::vector<float> thirdCycle(periodSamples);

    chirpGenerator.fill(firstCycle);
    chirpGenerator.fill(thirdCycle);
    chirpGenerator.fill(thirdCycle);

    EXPECT_EQ(thirdCycle, firstCycle);
}

/**
 * @brief The sweep goes on where the block before ended, whatever the sizes of the blocks.
 *
 * Blocks of 257, 1 and 2342 samples make 2600 samples, more than two cycles, so both the block boundaries
 * and the cycle boundaries fall inside the comparison with the same sweep filled in one piece.
 */
TEST(ChirpGeneratorTest, ContinuesTheSweepAcrossBlocks) {
    constexpr std::size_t firstBlock{257};
    constexpr std::size_t secondBlock{1};
    constexpr std::size_t sweepSamples{2'600};
    ChirpGenerator wholeSweepGenerator{BANDWIDTH_HZ, PERIOD_SAMPLES};
    ChirpGenerator blockwiseGenerator{BANDWIDTH_HZ, PERIOD_SAMPLES};
    std::vector<float> wholeSweep(sweepSamples);
    std::vector<float> blockwiseSweep(sweepSamples);
    const std::span<float> blocks{blockwiseSweep};

    wholeSweepGenerator.fill(wholeSweep);
    blockwiseGenerator.fill(blocks.first(firstBlock));
    blockwiseGenerator.fill(blocks.subspan(firstBlock, secondBlock));
    blockwiseGenerator.fill(blocks.subspan(firstBlock + secondBlock));

    EXPECT_EQ(blockwiseSweep, wholeSweep);
}

/**
 * @brief No sample leaves the requested bandwidth, also when the peaks of the sine fall between two samples.
 *
 * A cycle of seven samples has no sample at a quarter or at three quarters of the cycle.
 */
TEST(ChirpGeneratorTest, StaysWithinHalfTheBandwidth) {
    constexpr int periodSamples{7};
    constexpr float peakDeviation{BANDWIDTH_HZ / 2.0F};
    ChirpGenerator chirpGenerator{BANDWIDTH_HZ, periodSamples};
    std::vector<float> cycles(static_cast<std::size_t>(10 * periodSamples));

    chirpGenerator.fill(cycles);

    EXPECT_TRUE(std::ranges::all_of(cycles, [](float deviation) { return std::abs(deviation) <= peakDeviation; }));
}
