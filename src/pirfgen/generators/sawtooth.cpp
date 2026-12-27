/**
 * @file sawtooth.cpp
 * @brief Sawtooth oscillator implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "sawtooth.h"

#include <algorithm>

Sawtooth::Sawtooth(float amplitude, int samplesPerCycle)
    : amplitude_{amplitude},
      step_{2.0F * amplitude / static_cast<float>(std::max(1, samplesPerCycle))},
      pos_{-amplitude} {
}

float Sawtooth::nextSample() {
    const float out{pos_};
    pos_ += step_;
    if (pos_ >= amplitude_) {
        pos_ -= 2.0F * amplitude_;
    }
    return out;
}
