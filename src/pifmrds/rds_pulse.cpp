/**
 * @file rds_pulse.cpp
 * @brief RDS biphase pulse computation and accessor.
 *
 * The pulse is the shaped biphase symbol of EN 50067:1998 1.7: the impulse
 * pair of a logic 1 in equation (1) (+1, then -1 half a bit period later)
 * through the data-shaping filter HT(f) = cos(pi * f * Td / 4) for
 * 0 <= f <= 2 / Td (Td = 1 / 1187.5 s), sampled at 228 kHz. Biphase coding
 * keeps the data power away from the 57 kHz subcarrier, and the filter
 * limits the data spectrum to 2 / Td on either side of it.
 *
 * The computation follows generate_waveforms.py (Christophe Jacquet,
 * GPL-3.0).
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include "rds_pulse.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace {
    /**
     * @brief Impulse response of the EN 50067:1998 1.7 data-shaping filter.
     *
     * HT(f) is a root-raised-cosine filter with roll-off 1 and symbol period
     * Td / 2.
     *
     * @param symbols Time from the centre of the impulse response, in symbol periods.
     * @return Impulse response, 4 / pi at the centre.
     */
    double rootRaisedCosine(double symbols) {
        return 4 * std::cos(2 * std::numbers::pi * symbols) / (std::numbers::pi * (1 - (16 * symbols * symbols)));
    }

    /**
     * @brief Computes the RDS biphase pulse, 228 kHz sampling.
     *
     * +1 a quarter bit before the centre and -1 a quarter bit after it
     * through rootRaisedCosine(), three RDS bit periods long. The division
     * by 2.5 is that of generate_waveforms.py (C) 2014 Christophe Jacquet,
     * GPL-3.0, the step of 1 / 228001 s that of the Pydemod filter the
     * script calls.
     *
     * @return The pulse.
     */
    std::array<float, RDS_PULSE_SAMPLES> computeRdsBiphasePulse() {
        // At 1 / 228000 s two samples of each lobe would fall on the 0 / 0 point of rootRaisedCosine()
        constexpr double SYMBOLS_PER_SAMPLE{2 * 1187.5 / 228'001.0};
        constexpr double QUARTER_BIT_SAMPLES{RDS_SAMPLES_PER_BIT / 4.0};
        constexpr double CENTRE_SAMPLE{RDS_PULSE_SAMPLES / 2.0};

        std::array<float, RDS_PULSE_SAMPLES> pulse{};
        for (std::size_t k{0}; k < pulse.size(); ++k) {
            const double fromCentre{static_cast<double>(k) - CENTRE_SAMPLE};
            const double positive{rootRaisedCosine((fromCentre + QUARTER_BIT_SAMPLES) * SYMBOLS_PER_SAMPLE)};
            const double negative{rootRaisedCosine((fromCentre - QUARTER_BIT_SAMPLES) * SYMBOLS_PER_SAMPLE)};
            pulse[k] = static_cast<float>((positive - negative) / 2.5);
        }
        return pulse;
    }
}  // namespace

std::span<const float> rdsPulse() {
    static const std::array<float, RDS_PULSE_SAMPLES> PULSE{computeRdsBiphasePulse()};
    return std::span<const float>{PULSE};
}

float rdsBiphasePulseOverlapPeak() {
    // Lambda evaluated exactly once on first call (function-local static is
    // thread-safe initialised); cached float lookup thereafter.
    static const float kPeak{[] {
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
    return kPeak;
}
