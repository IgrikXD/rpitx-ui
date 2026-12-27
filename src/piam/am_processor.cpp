/**
 * @file am_processor.cpp
 * @brief AM envelope processor implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 20.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "am_processor.h"

#include <algorithm>

AmProcessor::AmProcessor(float sampleRate)
    : hpf_{rpitx::dsp::Biquad::highPass(HPF_CUTOFF, sampleRate)},
      lpf_{rpitx::dsp::Biquad::lowPass(LPF_CUTOFF, sampleRate)} {
}

float AmProcessor::process(float sample) {
    const float filtered{lpf_.process(hpf_.process(sample))};
    const float agcd{agc_.process(filtered)};

    // DSB-FC AM envelope s = 0.5 * (1 + m * a), kept within [0, 1] when the AGC gain overshoots.
    const float envelope{CARRIER_ENVELOPE * (1.0F + (MODULATION_DEPTH * agcd))};
    return std::clamp(envelope, 0.0F, 1.0F);
}
