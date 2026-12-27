/**
 * @file qpsk_modulator.h
 * @brief QPSK modulation of a carrier whose frequency is the only thing that can be set.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 03.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace pidvb {
    /**
     * @brief Turns QPSK symbols into one frequency deviation per symbol.
     *
     * The carrier of the Raspberry Pi is a clock output: the phase follows the frequency, and a deviation held for a
     * symbol turns it by the step between two symbols. A step that spreads over the whole symbol leaves the phase at
     * the symbol itself for a moment only, so the filter of a receiver takes up parts of the neighbouring symbols.
     * Every step is therefore raised by twice a part of itself and lowered by that part of either step beside it,
     * which cancels most of that interference; the sum of the steps stays, so no phase error adds up. Steps of half
     * a turn alternate in direction with the step before them.
     *
     * @code
     * QpskModulator modulator{125'000};
     * modulator.modulate(symbols, deviations);
     * @endcode
     */
    class QpskModulator {
    public:
        /**
         * @brief Construct a modulator.
         * @param symbolRate Symbol rate in symbols per second, the sample rate of the deviations.
         */
        explicit QpskModulator(uint32_t symbolRate) noexcept : quarterTurnHz_{static_cast<float>(symbolRate) / 4.0F} {
        }

        /**
         * @brief Largest frequency deviation from the carrier in Hz.
         */
        [[nodiscard]] float maxDeviation() const noexcept {
            return quarterTurnHz_ * HALF_TURN * (1.0F + (2.0F * NEIGHBOUR_PART) + (2.0F * NEIGHBOUR_PART));
        }

        /**
         * @brief Append the deviation of every symbol but the last one: it waits for the step behind it.
         * @param symbols    Quadrants of the symbols, 0 - 3.
         * @param deviations Destination, in Hz.
         */
        void modulate(std::span<const uint8_t> symbols, std::vector<float>& deviations) {
            for (const uint8_t symbol: symbols) {
                // Quarter turns from the symbol before: -1, 0, 1, or half a turn in the direction not taken last.
                int turns{(symbol - lastSymbol_ + 4) % 4};
                if (turns == 3) {
                    turns = -1;
                } else if (turns == 2 && direction_ > 0) {
                    turns = -2;
                }
                if (turns != 0) {
                    direction_ = turns;
                }
                lastSymbol_ = symbol;

                const float next{static_cast<float>(turns)};
                deviations.push_back(quarterTurnHz_ * (((1.0F + (2.0F * NEIGHBOUR_PART)) * current_) -
                                                       (NEIGHBOUR_PART * (previous_ + next))));
                previous_ = current_;
                current_  = next;
            }
        }

    private:
        /**
         * @brief Part of every phase step the two steps beside it are lowered by.
         *
         * The value leaves the least interference between the symbols behind the root raised cosine filter of a
         * receiver with the roll-off 0.35 of both standards.
         */
        static constexpr float NEIGHBOUR_PART{0.18F};

        /**
         * @brief Largest phase step between two symbols, in quarter turns.
         */
        static constexpr float HALF_TURN{2.0F};

        float quarterTurnHz_;   ///< Deviation that turns the carrier by a quarter turn per symbol.
        int lastSymbol_{0};     ///< Quadrant of the symbol modulated last.
        int direction_{0};      ///< Last step that was not zero: its sign is the direction.
        float previous_{0.0F};  ///< Step in front of current_, in quarter turns.
        float current_{0.0F};   ///< Step whose deviation is appended next, in quarter turns.
    };
}  // namespace pidvb
