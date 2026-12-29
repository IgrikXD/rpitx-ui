/**
 * @file carrier_pll.h
 * @brief Setup of the carrier PLL of librpitx with the carriers without a PLL setting and the bands
 *        that cross an integer step of its multiplier refused.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <librpitx/librpitx.h>

#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <string>

namespace rpitx::clock {
    /**
     * @brief Highest carrier frequency librpitx has a PLL setting for on any board, in Hz (1 GHz on BCM2711).
     */
    inline constexpr uint64_t MAX_CARRIER_FREQUENCY_HZ{2'000'000'000};

    /**
     * @brief Minimum rate of the PLL that generates the carrier, in Hz.
     *
     * The BCM2835 / BCM2711 PLLs run from 600 MHz, and librpitx chooses no divider that
     * leaves the PLL below that rate.
     */
    inline constexpr uint64_t MIN_PLL_RATE_HZ{600'000'000};

    /**
     * @brief Largest divider librpitx chooses between the carrier PLL and the carrier.
     */
    inline constexpr uint64_t MAX_PLL_DIVIDER{4095};

    /**
     * @brief Number of units of the PLL fraction per whole step of the PLL multiplier (20 bits).
     */
    inline constexpr double PLL_FRACTION_UNITS{1'048'576.0};

    /**
     * @brief Carrier frequency change of one unit of the PLL fraction, in Hz.
     *
     * The DMA engines of librpitx modulate the carrier by rewriting the fraction of the PLL
     * multiplier (clkgpio::GetMasterFrac), so every frequency sample is rounded down to the
     * grid of this step. The step holds the clock correction of librpitx, as the fraction does.
     *
     * @tparam Clock clkgpio, or any type with its pi_is_2711, XOSC_FREQUENCY, PllFixDivider and Getppm().
     * @param clock  Carrier clock whose PLL divider has been chosen.
     */
    template <typename Clock>
    [[nodiscard]] double carrierStepHz(const Clock& clock) noexcept {
        // PLL multiplier per Hz of the carrier, in units of 1 / crystal frequency.
        double multiplierScale{static_cast<double>(clock.PllFixDivider)};
        if (clock.pi_is_2711) {
            multiplierScale *= 2.0;
        } else if (clock.PllFixDivider == 1) {
            // A divider of 1 takes half the carrier on the earlier SoCs.
            multiplierScale = 0.5;
        }
        // The crystal frequency as librpitx corrects it for the fraction.
        const double crystalFrequency{static_cast<double>(clock.XOSC_FREQUENCY) * (1.0 - (clock.Getppm() * 1e-6))};
        return crystalFrequency / (multiplierScale * PLL_FRACTION_UNITS);
    }

    /**
     * @brief Choose the PLL divider of clock for a carrier, refusing the carriers without a PLL setting.
     *
     * ComputeBestLO is called as clkgpio::SetCenterFrequency calls it: with the PLL frequency, twice
     * the carrier on BCM2711, and the half-span guard band of librpitx. It finds no divider for a
     * carrier whose PLL rate stays below MIN_PLL_RATE_HZ with MAX_PLL_DIVIDER, nor for one above the
     * range of the board. Where no divider keeps the guard band clear of the integer steps of the PLL
     * multiplier, it chooses the one whose steps lie the furthest apart.
     *
     * @tparam Clock    clkgpio, or any type with its pi_is_2711 and ComputeBestLO().
     * @param clock     Carrier clock the divider is chosen on.
     * @param frequency Carrier frequency in Hz.
     * @param guardBand Guard band passed to ComputeBestLO, in Hz as librpitx counts it.
     *
     * @throws std::runtime_error when frequency exceeds MAX_CARRIER_FREQUENCY_HZ or ComputeBestLO finds
     *         no divider.
     */
    template <typename Clock>
    void choosePllDivider(Clock& clock, uint64_t frequency, int guardBand) {
        if (frequency > MAX_CARRIER_FREQUENCY_HZ) {
            throw std::runtime_error{"no PLL setting generates a " + std::to_string(frequency) +
                                     " Hz carrier on any board (the limit is " +
                                     std::to_string(MAX_CARRIER_FREQUENCY_HZ) + " Hz)"};
        }
        const uint64_t pllFrequency{frequency * (clock.pi_is_2711 ? 2U : 1U)};
        if (clock.ComputeBestLO(pllFrequency, guardBand) != 0) {
            std::string message{"no PLL setting generates a " + std::to_string(frequency) +
                                " Hz carrier on this board"};
            // The largest divider leaves the PLL below its minimum rate: only a higher carrier has a setting.
            if (const uint64_t pllRate{pllFrequency * MAX_PLL_DIVIDER}; pllRate < MIN_PLL_RATE_HZ) {
                message += " (the PLL would run at " + std::to_string(pllRate) + " Hz, below its " +
                           std::to_string(MIN_PLL_RATE_HZ) + " Hz minimum); use a higher carrier frequency";
            }
            throw std::runtime_error{message};
        }
    }

    /**
     * @brief Whether a range of frequency deviations around the carrier of clock crosses an integer step
     *        of the PLL multiplier.
     *
     * The DMA engines of librpitx rewrite only the fraction of the multiplier, so a frequency sample
     * behind an integer step is transmitted a whole step away from its frequency.
     *
     * @tparam Clock           clkgpio, or any type with its pi_is_2711, XOSC_FREQUENCY, PllFixDivider, Getppm()
     *                         and GetMasterFrac().
     * @param clock            Carrier clock set up for its carrier.
     * @param lowestDeviation  Lowest frequency deviation of the range, in Hz.
     * @param highestDeviation Highest frequency deviation of the range, in Hz.
     */
    template <typename Clock>
    [[nodiscard]] bool crossesIntegerStep(Clock& clock, double lowestDeviation, double highestDeviation) {
        // A step in a range narrower than the distance between steps wraps the fraction in one of its halves.
        const uint32_t middleFraction{clock.GetMasterFrac(std::midpoint(lowestDeviation, highestDeviation))};
        return highestDeviation - lowestDeviation >= carrierStepHz(clock) * PLL_FRACTION_UNITS ||
               clock.GetMasterFrac(lowestDeviation) > middleFraction ||
               middleFraction > clock.GetMasterFrac(highestDeviation);
    }

    /**
     * @brief Refuse a carrier without a PLL setting before a DMA engine of librpitx programs the PLL for it.
     *
     * The constructors of the engines program the carrier PLL through clkgpio::SetCenterFrequency,
     * which ignores a failed divider choice; this check runs the choice on a clock of its own
     * before the engine is constructed.
     *
     * @param frequency Carrier frequency in Hz.
     *
     * @throws std::runtime_error as choosePllDivider() does.
     */
    void checkCarrierPll(uint64_t frequency);

    /**
     * @brief Keep the band modulated around the carrier of a DMA engine clear of the integer steps of
     *        the PLL multiplier.
     *
     * The constructor of the engine chooses the PLL divider for the band of its sample rate. Where
     * that divider puts an integer step into the modulated band, the part of the band behind the
     * step would be transmitted a whole step away (crossesIntegerStep()), so the carrier PLL is
     * programmed again for the modulated band as programCarrierPll() programs it.
     *
     * @param clock         Carrier clock set up for its carrier: a librpitx DMA engine.
     * @param frequency     Carrier frequency in Hz.
     * @param halfBandwidth Half the width of the band to keep clear around the carrier, in Hz: at least the
     *                      highest frequency deviation of the samples to either side of it.
     *
     * @throws std::runtime_error as choosePllDivider() does, or when the band crosses an integer step
     *         of the PLL multiplier also for the divider chosen for it.
     */
    void fitCarrierPll(clkgpio& clock, uint64_t frequency, double halfBandwidth);

    /**
     * @brief Program the carrier PLL of clock for frequency and the band of +-halfBandwidth around it.
     *
     * The PLL divider is chosen for the whole band and the PLL is programmed through
     * clkgpio::SetCenterFrequency with the clock generator stopped, because a running one,
     * as the constructor of a DMA engine leaves it, ignores a new divider. The generator
     * runs afterwards; the carrier GPIO is left as it is. A warning is printed when the
     * PLL reports no lock.
     *
     * @param clock         Carrier clock in advanced PLL mode: a clkgpio or a librpitx DMA engine.
     * @param frequency     Carrier frequency in Hz.
     * @param halfBandwidth Half the width of the band modulated around the carrier, in Hz (0 for an
     *                      unmodulated carrier).
     *
     * @throws std::runtime_error as choosePllDivider() does, or when the band crosses an integer step
     *         of the PLL multiplier.
     */
    void programCarrierPll(clkgpio& clock, uint64_t frequency, double halfBandwidth);
}  // namespace rpitx::clock
