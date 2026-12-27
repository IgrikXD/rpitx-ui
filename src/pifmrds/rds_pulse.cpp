/**
 * @file rds_pulse.cpp
 * @brief RDS biphase pulse computation and accessor.
 *
 * The pulse is the shaped biphase symbol of EN 50067:1998 1.7: the odd
 * impulse pair (+1, then -1 half a bit period later) through the
 * data-shaping filter HT(f) = cos(pi * f * td / 4) for 0 <= f <= 2 / td
 * (td = 1 / 1187.5 s), sampled at 228 kHz. Biphase coding keeps the data
 * power away from the 57 kHz subcarrier, and the filter limits the data
 * spectrum to 2 / td on either side of it.
 *
 * The length of three bit periods follows generate_waveforms.py
 * (Christophe Jacquet, GPL-3.0).
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "rds_pulse.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <numbers>

namespace {
    /**
     * @brief Samples per symbol period T = td / 2 (half a bit) of the data-shaping filter at 228 kHz.
     */
    constexpr int SAMPLES_PER_SYMBOL_PERIOD{static_cast<int>(RDS_SAMPLES_PER_BIT / 2)};

    /**
     * @brief Impulse response of the EN 50067:1998 1.7 data-shaping filter.
     *
     * HT(f) is a root-raised-cosine filter with roll-off 1 and symbol period
     * td / 2.
     *
     * @param samplesFromCentre Time from the centre of the impulse response, in 228 kHz samples.
     * @return Impulse response, 4 / pi at the centre.
     */
    double rootRaisedCosine(int samplesFromCentre) {
        // A quarter symbol period from the centre, the formula is 0 / 0 and its limit is 1
        if (4 * std::abs(samplesFromCentre) == SAMPLES_PER_SYMBOL_PERIOD) {
            return 1.0;
        }
        const double symbolPeriods{static_cast<double>(samplesFromCentre) / SAMPLES_PER_SYMBOL_PERIOD};
        return 4 * std::cos(2 * std::numbers::pi * symbolPeriods) /
               (std::numbers::pi * (1 - (16 * symbolPeriods * symbolPeriods)));
    }

    /**
     * @brief Computes the RDS biphase pulse, 228 kHz sampling.
     *
     * +1 a quarter bit before the centre and -1 a quarter bit after it
     * through rootRaisedCosine(), three RDS bit periods long.
     *
     * @return The pulse.
     */
    std::array<float, RDS_PULSE_SAMPLES> computeRdsBiphasePulse() {
        constexpr int QUARTER_BIT_SAMPLES{static_cast<int>(RDS_SAMPLES_PER_BIT / 4)};
        constexpr int CENTRE_SAMPLE{static_cast<int>(RDS_PULSE_SAMPLES / 2)};

        std::array<float, RDS_PULSE_SAMPLES> pulse{};
        for (std::size_t k{0}; k < pulse.size(); ++k) {
            const int fromCentre{static_cast<int>(k) - CENTRE_SAMPLE};
            pulse[k] = static_cast<float>(rootRaisedCosine(fromCentre + QUARTER_BIT_SAMPLES) -
                                          rootRaisedCosine(fromCentre - QUARTER_BIT_SAMPLES));
        }
        return pulse;
    }
}  // namespace

std::span<const float> rdsPulse() noexcept {
    static const std::array<float, RDS_PULSE_SAMPLES> PULSE{computeRdsBiphasePulse()};
    return std::span<const float>{PULSE};
}

float rdsBiphasePulseOverlapPeak() noexcept {
    // Lambda evaluated exactly once on first call (function-local static is
    // thread-safe initialised); cached float lookup thereafter.
    static const float PEAK{[] {
        // Number of consecutive pulses that overlap at any given output
        // sample: the pulse spans three RDS bit periods and is stamped with
        // a one-bit stride, so three tails always coexist in the buffer.
        constexpr std::size_t OVERLAPPING_PULSES{3};

        const auto pulse{rdsPulse()};
        float worstCasePeak{0.0F};
        // Sweep the offset within one bit period; for each offset, sum the
        // absolute contributions of all OVERLAPPING_PULSES pulse tails. The
        // maximum across offsets is the tightest upper bound on |output|
        // achievable by any bit stream (an adversarial stream realises it).
        for (std::size_t offsetInBit{0}; offsetInBit < RDS_SAMPLES_PER_BIT; ++offsetInBit) {
            float constructiveSum{0.0F};
            for (std::size_t pulseIndex{0}; pulseIndex < OVERLAPPING_PULSES; ++pulseIndex) {
                const std::size_t sampleIndex{offsetInBit + (pulseIndex * RDS_SAMPLES_PER_BIT)};
                constructiveSum += std::abs(pulse[sampleIndex]);
            }
            worstCasePeak = std::max(worstCasePeak, constructiveSum);
        }
        return worstCasePeak;
    }()};
    return PEAK;
}
