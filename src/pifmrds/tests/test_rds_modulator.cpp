/**
 * @file test_rds_modulator.cpp
 * @brief Unit tests for the RDS baseband modulator.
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
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <string>
#include <vector>

#include "rds_encoder.h"
#include "rds_modulator.h"
#include "rds_pulse.h"
#include "rds_receiver.h"

namespace {
    /**
     * @brief Samples of a group: 104 bits of 192 samples.
     */
    constexpr std::size_t GROUP_SAMPLES{static_cast<std::size_t>(RDS_BITS_PER_GROUP) * RDS_SAMPLES_PER_BIT};

    /**
     * @brief The next count samples of rdsModulator.
     */
    std::vector<float> samplesOf(RdsModulator& rdsModulator, std::size_t count) {
        std::vector<float> samples(count);
        std::ranges::generate(samples, [&rdsModulator] { return rdsModulator.nextSample(); });
        return samples;
    }
}  // namespace

/**
 * @brief A receiver that demodulates the subcarrier as EN 50067:1998 describes it finds the groups: block after
 *        block with the checkword of its place, the PI code in block 1.
 *
 * Twelve groups are sent; the receiver loses the first one, whose first bit the start of the modulator leaves
 * out and whose second the differential decoder uses up, and finds the other eleven.
 */
TEST(RdsModulatorTest, SendsGroupsAReceiverSynchronisesTo) {
    constexpr uint16_t pi{0xD3C5};
    RdsModulator rdsModulator;
    rdsModulator.encoder().setPi(pi);

    const std::vector<float> samples{samplesOf(rdsModulator, 12 * GROUP_SAMPLES)};

    const std::vector<rds_receiver::Group> groups{rds_receiver::groupsOf(rds_receiver::demodulate(samples))};
    EXPECT_EQ(groups.size(), 11U);
    EXPECT_TRUE(std::ranges::all_of(groups, &rds_receiver::Group::valid));
    EXPECT_TRUE(std::ranges::all_of(groups, [](const rds_receiver::Group& group) { return group.words[0] == pi; }));
}

namespace {
    /**
     * @brief Energy of every bit period of samples: the sum of the squares of its 192 samples.
     */
    std::vector<double> bitEnergiesOf(const std::vector<float>& samples) {
        std::vector<double> energies;
        for (std::size_t start{0}; start + RDS_SAMPLES_PER_BIT <= samples.size(); start += RDS_SAMPLES_PER_BIT) {
            const std::span<const float> bit{std::span{samples}.subspan(start, RDS_SAMPLES_PER_BIT)};
            energies.push_back(std::inner_product(bit.begin(), bit.end(), bit.begin(), 0.0));
        }
        return energies;
    }
}  // namespace

/**
 * @brief The subcarrier starts as it goes on: its first bit periods already hold the overlap of three pulses.
 *
 * A bit period of a running subcarrier holds the same energy within 0.16 % either way, whatever its bits and
 * the pulses of its neighbours. The middle bit period of a pulse holds 98.9 % of its energy and each of the
 * two beside it 0.57 %: a first bit period that lacks the pulse of one neighbour would be 0.54 - 0.60 % short,
 * and one with the first pulse alone would hold 0.57 % of the energy.
 */
TEST(RdsModulatorTest, StartsWithTheOverlapOfThreePulses) {
    constexpr std::size_t startBits{3};
    constexpr std::size_t runningBits{100};
    RdsModulator rdsModulator;

    const std::vector<float> samples{samplesOf(rdsModulator, (startBits + runningBits) * RDS_SAMPLES_PER_BIT)};

    const std::vector<double> energies{bitEnergiesOf(samples)};
    const std::span<const double> runningEnergies{std::span{energies}.subspan(startBits)};
    const double runningEnergy{std::accumulate(runningEnergies.begin(), runningEnergies.end(), 0.0) /
                               static_cast<double>(runningBits)};
    for (std::size_t bit{0}; bit < startBits; ++bit) {
        SCOPED_TRACE("bit period " + std::to_string(bit));
        EXPECT_NEAR(energies[bit] / runningEnergy, 1.0, 0.003);
    }
}
