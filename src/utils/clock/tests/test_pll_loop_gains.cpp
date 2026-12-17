/**
 * @file test_pll_loop_gains.cpp
 * @brief Unit tests for the loop gains of the carrier PLL for the time of one transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 17.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "fake_clock.h"
#include "pll_loop_gains.h"

namespace rpitx::clock {
    /**
     * @brief Prints loop gains as integral / proportional / third gain in the messages of a failed check.
     */
    inline void PrintTo(const PllLoopGains& gains, std::ostream* os) {
        *os << gains.integralGain << "/" << gains.proportionalGain << "/" << gains.thirdLoopGain;
    }
}  // namespace rpitx::clock

namespace {
    /**
     * @brief Index of A2W_PLLC_ANA1 among the words of the clock manager.
     */
    constexpr std::size_t ANA1_INDEX{A2W_PLLC_ANA0 + 1};

    /**
     * @brief A2W_PLLC_ANA1 the tests start with: integral gain 2, proportional gain 3, the pre-divider bit set.
     */
    constexpr uint32_t STARTING_ANA1{0x0011C000U};

    /**
     * @brief Gains in STARTING_ANA1.
     */
    constexpr rpitx::clock::PllLoopGains STARTING_GAINS{.integralGain = 2, .proportionalGain = 3, .thirdLoopGain = 0};

    /**
     * @brief Gains the tests set: every field differs from STARTING_GAINS.
     */
    constexpr rpitx::clock::PllLoopGains SET_GAINS{.integralGain = 3, .proportionalGain = 4, .thirdLoopGain = 1};
}  // namespace

namespace {
    /**
     * @brief A value of A2W_PLLC_ANA1 and the gains it holds.
     */
    struct ReadTestCase {
        std::string_view name;
        uint32_t ana1{};
        rpitx::clock::PllLoopGains expected;
    };

    /**
     * @brief Prints the name of a case and the gains it expects.
     */
    void PrintTo(const ReadTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {";
        rpitx::clock::PrintTo(testCase.expected, os);
        *os << "}";
    }

    /**
     * @brief Register values with different numbers in the three fields, and with the bits around them set or clear.
     */
    std::vector<ReadTestCase> makeReadTestCases() {
        return {
            {.name = "StartingValue", .ana1 = STARTING_ANA1, .expected = STARTING_GAINS},
            {.name     = "ProjectSetting",
             .ana1     = 0x001A4000U,
             .expected = {.integralGain = 3, .proportionalGain = 4, .thirdLoopGain = 0}},
            {.name     = "NonzeroThird",
             .ana1     = 0x001A4100U,
             .expected = {.integralGain = 3, .proportionalGain = 4, .thirdLoopGain = 2}},
            {.name     = "PreDividerOnly",
             .ana1     = 0x00004000U,
             .expected = {.integralGain = 0, .proportionalGain = 0, .thirdLoopGain = 0}},
            {.name     = "AllOnes",
             .ana1     = 0xFFFFFFFFU,
             .expected = {.integralGain = 7, .proportionalGain = 15, .thirdLoopGain = 7}},
        };
    }
}  // namespace

class ReadPllLoopGainsTest : public ::testing::TestWithParam<ReadTestCase> {};

/**
 * @brief Each gain comes from its own field of A2W_PLLC_ANA1, whatever the bits around it hold.
 */
TEST_P(ReadPllLoopGainsTest, TakesEachFieldFromItsOwnBits) {
    const auto& testCase{GetParam()};
    FakeClock fakeClock;
    fakeClock.gpioreg[ANA1_INDEX] = testCase.ana1;
    EXPECT_EQ(rpitx::clock::readPllLoopGains(fakeClock), testCase.expected);
}

INSTANTIATE_TEST_SUITE_P(RegisterValues, ReadPllLoopGainsTest, ::testing::ValuesIn(makeReadTestCases()),
                         [](const ::testing::TestParamInfo<ReadTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief The constructor sets the given gains.
 *
 * The register starts with other numbers in every field, so a scope that set no gain, or not all of them, fails.
 */
TEST(ScopedPllLoopGainsTest, AppliesTheRequestedSetting) {
    FakeClock fakeClock;
    fakeClock.gpioreg[ANA1_INDEX] = STARTING_ANA1;
    const rpitx::clock::ScopedPllLoopGains<FakeClock> loopGains{fakeClock, SET_GAINS};
    EXPECT_EQ(rpitx::clock::readPllLoopGains(fakeClock), SET_GAINS);
}

/**
 * @brief The destructor sets the found gains again and leaves the other bits of the register as they were.
 *
 * The stand-in writes the gains into the register as librpitx does, so a scope that read the gains after setting
 * them would leave SET_GAINS behind and fail.
 */
TEST(ScopedPllLoopGainsTest, RestoresTheFoundSettingAtItsEnd) {
    FakeClock fakeClock;
    fakeClock.gpioreg[ANA1_INDEX] = STARTING_ANA1;
    {
        const rpitx::clock::ScopedPllLoopGains<FakeClock> loopGains{fakeClock, SET_GAINS};
    }
    EXPECT_EQ(fakeClock.gpioreg[ANA1_INDEX], STARTING_ANA1);
}
