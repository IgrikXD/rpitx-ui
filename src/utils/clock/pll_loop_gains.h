/**
 * @file pll_loop_gains.h
 * @brief Loop gains of the carrier PLL for the time of one transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 17.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <librpitx/librpitx.h>

#include <cstdint>

namespace rpitx::clock {
    /**
     * @brief Loop gains of the carrier PLL, in the order clkgpio::SetPLLMasterLoop takes them.
     *
     * The carrier comes from PLLC, and the FM and IQ engines write the fraction of its multiplier at every sample;
     * the loop filter sets how the PLL settles on each new frequency. The chip keeps the gains until they are set
     * again.
     */
    struct PllLoopGains {
        /**
         * @brief Integral gain of the loop filter: its integral path accumulates the phase error between the divided
         *        VCO output and the crystal reference, so that no lasting error remains. Lands in the 3-bit field at
         *        bits 19 - 21 of the register A2W_PLLC_ANA1.
         */
        int integralGain{0};

        /**
         * @brief Proportional gain of the loop filter: corrects the VCO in proportion to the momentary phase error and,
         *        with the integral gain, sets how fast the PLL settles. Lands in the 4-bit field at bits 15 - 18 of
         *        A2W_PLLC_ANA1.
         */
        int proportionalGain{0};

        /**
         * @brief Value passed as the third loop gain: lands in bits 7 - 9 of A2W_PLLC_ANA1, a field whose function is
         *        not documented (the Linux clock driver sets the third loop gain in A2W_PLLC_ANA3); 0 clears the field.
         */
        int thirdLoopGain{0};

        friend bool operator==(const PllLoopGains&, const PllLoopGains&) = default;
    };

    /**
     * @brief Loop gains of the carrier PLL during every transmission.
     */
    inline constexpr PllLoopGains CARRIER_PLL_LOOP_GAINS{.integralGain = 3, .proportionalGain = 4, .thirdLoopGain = 0};

    static_assert(CARRIER_PLL_LOOP_GAINS.integralGain >= 0 && CARRIER_PLL_LOOP_GAINS.integralGain <= 7 &&
                      CARRIER_PLL_LOOP_GAINS.proportionalGain >= 0 && CARRIER_PLL_LOOP_GAINS.proportionalGain <= 15 &&
                      CARRIER_PLL_LOOP_GAINS.thirdLoopGain >= 0 && CARRIER_PLL_LOOP_GAINS.thirdLoopGain <= 7,
                  "every loop gain must fit its field of A2W_PLLC_ANA1");

    /**
     * @brief Loop gains the carrier PLL of clock runs with.
     *
     * @tparam Clock clkgpio, or any type with its gpioreg.
     * @param clock  Clock that maps the clock manager.
     */
    template <typename Clock>
    [[nodiscard]] PllLoopGains readPllLoopGains(const Clock& clock) noexcept {
        const uint32_t ana1{clock.gpioreg[A2W_PLLC_ANA0 + 1]};
        return {.integralGain     = static_cast<int>((ana1 >> A2W_PLL_KI_SHIFT) & 0x7U),
                .proportionalGain = static_cast<int>((ana1 >> A2W_PLL_KP_SHIFT) & 0xFU),
                .thirdLoopGain    = static_cast<int>((ana1 >> A2W_PLL_KA_SHIFT) & 0x7U)};
    }

    /**
     * @brief Sets loop gains of the carrier PLL for its lifetime and sets the gains it found again at its end.
     *
     * @tparam Clock clkgpio, or any type with its gpioreg and SetPLLMasterLoop().
     */
    template <typename Clock>
    class ScopedPllLoopGains {
    public:
        /**
         * @brief Read the gains the PLL runs with and set the given ones.
         * @param clock Clock that maps the clock manager, alive for the lifetime of this object.
         * @param gains Gains for the lifetime of this object.
         */
        ScopedPllLoopGains(Clock& clock, PllLoopGains gains) : clock_{clock}, found_{readPllLoopGains(clock)} {
            set(gains);
        }

        ~ScopedPllLoopGains() {
            set(found_);
        }

        ScopedPllLoopGains(const ScopedPllLoopGains&)            = delete;
        ScopedPllLoopGains& operator=(const ScopedPllLoopGains&) = delete;
        ScopedPllLoopGains(ScopedPllLoopGains&&)                 = delete;
        ScopedPllLoopGains& operator=(ScopedPllLoopGains&&)      = delete;

    private:
        void set(PllLoopGains gains) {
            clock_.SetPLLMasterLoop(gains.integralGain, gains.proportionalGain, gains.thirdLoopGain);
        }

        Clock& clock_;
        PllLoopGains found_;  ///< Gains the PLL ran with before.
    };

    /**
     * @brief Carrier PLL of one transmission: taken over and run with CARRIER_PLL_LOOP_GAINS from the construction,
     *        given back with the found gains at the destruction, the carrier GPIO an input at both ends.
     *
     * Constructed while the transmitter lock is held, before the engine of the transmission or the clock of a carrier
     * programmed without one, and destroyed after it, so that the gains change while the carrier is off at both ends.
     * The constructor first takes the carrier PLL over as the constructors of the engines do: taking the DMA channel
     * over stops the engine a killed transmitter has left running, so that no PLL fraction is written while the gains
     * change; the carrier GPIO becomes an input, so that the clock generator it has left running stays off the air
     * until the carrier of this transmission is switched on; the advanced PLL mode moves the core and SD card clocks
     * away from the PLL. The destructor makes the carrier GPIO an input as well: an engine that is stopped or
     * destroyed while its carrier is keyed leaves it as the output of the clock generator.
     */
    class ScopedCarrierPllLoopGains {
    public:
        /**
         * @param dmaChannel DMA channel of the transmission.
         */
        explicit ScopedCarrierPllLoopGains(int dmaChannel);

        ScopedCarrierPllLoopGains(const ScopedCarrierPllLoopGains&)            = delete;
        ScopedCarrierPllLoopGains& operator=(const ScopedCarrierPllLoopGains&) = delete;
        ScopedCarrierPllLoopGains(ScopedCarrierPllLoopGains&&)                 = delete;
        ScopedCarrierPllLoopGains& operator=(ScopedCarrierPllLoopGains&&)      = delete;

        ~ScopedCarrierPllLoopGains();

    private:
        clkgpio clock_;                      ///< Clock of its own: the gains outlive the engine of the transmission.
        ScopedPllLoopGains<clkgpio> gains_;  ///< Destroyed before clock_, so the found gains are set with it.
    };
}  // namespace rpitx::clock
