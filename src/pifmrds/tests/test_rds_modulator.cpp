/**
 * @file test_rds_modulator.cpp
 * @brief Unit tests for the RDS baseband modulator.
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
    using rds_receiver::Group;

    /**
     * @brief Samples of a group: 104 bits of 192 samples.
     */
    constexpr std::size_t GROUP_SAMPLES{static_cast<std::size_t>(RDS_BITS_PER_GROUP) * RDS_SAMPLES_PER_BIT};

    /**
     * @brief The next count samples of modulator.
     */
    std::vector<float> samplesOf(RdsModulator& modulator, std::size_t count) {
        std::vector<float> samples(count);
        std::ranges::generate(samples, [&modulator] { return modulator.nextSample(); });
        return samples;
    }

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
 * @brief The subcarrier stays within the range -1 .. +1 it is normalised to, whatever the bits of the groups.
 *
 * Twenty groups; a millionth is left for the rounding of the normalisation.
 */
TEST(RdsModulatorTest, KeepsTheSubcarrierWithinItsNormalisedRange) {
    RdsModulator modulator;
    modulator.encoder().setPi(0xD3C5);
    modulator.encoder().setPs("Q0CAL");
    modulator.encoder().setRt("Unit tests on the air");

    const std::vector<float> samples{samplesOf(modulator, 20 * GROUP_SAMPLES)};

    const auto [minimum, maximum]{std::ranges::minmax(samples)};
    EXPECT_GE(minimum, -1.000001F);
    EXPECT_LE(maximum, 1.000001F);
}

/**
 * @brief The 57 kHz subcarrier is sampled four times a cycle in sine phase: every second sample lies on a zero
 *        crossing of it and is exactly zero.
 */
TEST(RdsModulatorTest, PutsEverySecondSampleOnAZeroCrossingOfTheSubcarrier) {
    RdsModulator modulator;

    const std::vector<float> samples{samplesOf(modulator, GROUP_SAMPLES)};

    std::vector<float> zeroCrossings;
    for (std::size_t sample{0}; sample < samples.size(); sample += 2) {
        zeroCrossings.push_back(samples[sample]);
    }
    EXPECT_EQ(zeroCrossings, std::vector<float>(zeroCrossings.size(), 0.0F));
}

/**
 * @brief A receiver that demodulates the subcarrier as EN 50067:1998 describes it finds the groups: block after
 *        block with the checkword of its place, the PI code in block 1.
 *
 * Twelve groups are sent; the receiver may lose the first one to its differential decoder and one to the search
 * for the first block.
 */
TEST(RdsModulatorTest, SendsGroupsAReceiverSynchronisesTo) {
    constexpr uint16_t pi{0xD3C5};
    RdsModulator modulator;
    modulator.encoder().setPi(pi);

    const std::vector<float> samples{samplesOf(modulator, 12 * GROUP_SAMPLES)};

    const std::vector<Group> groups{rds_receiver::groupsOf(rds_receiver::demodulate(samples))};
    EXPECT_GE(groups.size(), 10U);
    EXPECT_TRUE(std::ranges::all_of(groups, &Group::valid));
    EXPECT_TRUE(std::ranges::all_of(groups, [](const Group& group) { return group.words[0] == pi; }));
}

/**
 * @brief The name given to the encoder of the modulator reaches the receiver.
 *
 * Twelve groups hold the four segments of the name at least twice; a type 0A group carries two characters of
 * the name in block 4 and their place in the two least significant bits of block 2.
 */
TEST(RdsModulatorTest, SendsThePsNameOfItsEncoder) {
    RdsModulator modulator;
    modulator.encoder().setPs("Q0CAL");

    const std::vector<float> samples{samplesOf(modulator, 12 * GROUP_SAMPLES)};

    std::string name(8, '?');
    for (const Group& group: rds_receiver::groupsOf(rds_receiver::demodulate(samples))) {
        if (group.typeCode() == 0) {
            const std::size_t first{(static_cast<std::size_t>(group.words[1]) & 0x3U) * 2};
            name[first]     = static_cast<char>(group.words[3] >> 8U);
            name[first + 1] = static_cast<char>(group.words[3] & 0xFFU);
        }
    }
    EXPECT_EQ(name, "Q0CAL   ");
}

/**
 * @brief The subcarrier starts as it goes on: its first bit periods already hold the overlap of three pulses.
 *
 * A bit period of a running subcarrier always holds the same energy, the pulses of its neighbours included
 * (within 0.3 % for any bits). A start with the first pulse alone would put 0.5 % of it into the first bit
 * period: the middle bit period of a pulse holds 98.9 % of its energy.
 */
TEST(RdsModulatorTest, StartsWithTheOverlapOfThreePulses) {
    constexpr std::size_t startBits{3};
    constexpr std::size_t runningBits{100};
    RdsModulator modulator;

    const std::vector<float> samples{samplesOf(modulator, (startBits + runningBits) * RDS_SAMPLES_PER_BIT)};

    const std::vector<double> energies{bitEnergiesOf(samples)};
    const std::span<const double> runningEnergies{std::span{energies}.subspan(startBits)};
    const double runningEnergy{std::accumulate(runningEnergies.begin(), runningEnergies.end(), 0.0) /
                               static_cast<double>(runningBits)};
    for (std::size_t bit{0}; bit < startBits; ++bit) {
        SCOPED_TRACE("bit period " + std::to_string(bit));
        EXPECT_NEAR(energies[bit] / runningEnergy, 1.0, 0.02);
    }
}
