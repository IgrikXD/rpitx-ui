/**
 * @file fake_clock.h
 * @brief Carrier clock stand-in for the unit tests of the clock utility library.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 13.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <librpitx/librpitx.h>

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * @brief Carrier clock stand-in with the members the clock helpers use, named as librpitx names them.
 *
 * ComputeBestLO() records its arguments and returns the configured result, so a test states the
 * outcome of librpitx instead of running it.
 * GetMasterFrac() rounds a deviation to the PLL fraction as clkgpio::GetMasterFrac does: the
 * multiplier of the carrier over the corrected crystal frequency is cut down to whole units of
 * the fraction, of which only the 20 bits of the fraction are kept. Getppm() returns the clock
 * correction of that crystal frequency as clkgpio::Getppm does.
 * gpioreg holds the words of the clock manager a test sets; SetPLLMasterLoop() replaces the gain
 * fields of A2W_PLLC_ANA1 in it as clkgpio::SetPLLMasterLoop does.
 */
struct FakeClock {
    static constexpr std::size_t CLOCK_MANAGER_WORDS{CLK_LEN / 4};  ///< Words of the clock manager librpitx maps.

    std::array<uint32_t, CLOCK_MANAGER_WORDS> gpioreg{};  ///< Registers, indexed as clkgpio::gpioreg.
    bool pi_is_2711{true};
    std::uint64_t XOSC_FREQUENCY{pi_is_2711 ? 54'000'000U : 19'200'000U};
    int PllFixDivider{1};
    double carrier{434'000'000.0};   ///< Unmodulated carrier in Hz (CentralFrequency of clkgpio).
    double clockCorrectionPpm{0.0};  ///< Clock correction as clkgpio is given it (clk_ppm).
    int result{0};                   ///< Value ComputeBestLO() returns.
    std::uint64_t requestedFrequency{0};
    int requestedGuardBand{-1};

    int ComputeBestLO(std::uint64_t frequency, int guardBand) {
        requestedFrequency = frequency;
        requestedGuardBand = guardBand;
        return result;
    }

    [[nodiscard]] double Getppm() const noexcept {
        return clockCorrectionPpm;
    }

    [[nodiscard]] std::uint32_t GetMasterFrac(double frequency) const {
        const double crystal{static_cast<double>(XOSC_FREQUENCY) * (1.0 - (clockCorrectionPpm * 1e-6))};
        double multiplier{0.0};
        if (PllFixDivider == 1) {
            // Divider 1: carrier * 2 / crystal on BCM2711, carrier / (2 * crystal) with the earlier SoCs' pre-divider.
            multiplier = pi_is_2711 ? (carrier + frequency) * 2.0 / crystal : (carrier + frequency) / (2.0 * crystal);
        } else {
            multiplier = (carrier + frequency) * PllFixDivider * (pi_is_2711 ? 2.0 : 1.0) / crystal;
        }
        return static_cast<std::uint32_t>(multiplier * static_cast<double>(1U << 20U)) & 0xFFFFFU;
    }

    void SetPLLMasterLoop(int integralGain, int proportionalGain, int thirdLoopGain) noexcept {
        uint32_t& ana1{gpioreg[A2W_PLLC_ANA0 + 1]};
        ana1 &= ~((0x7U << A2W_PLL_KI_SHIFT) | (0xFU << A2W_PLL_KP_SHIFT) | (0x7U << A2W_PLL_KA_SHIFT));
        ana1 |= (static_cast<uint32_t>(integralGain) << A2W_PLL_KI_SHIFT) |
                (static_cast<uint32_t>(proportionalGain) << A2W_PLL_KP_SHIFT) |
                (static_cast<uint32_t>(thirdLoopGain) << A2W_PLL_KA_SHIFT);
    }
};
