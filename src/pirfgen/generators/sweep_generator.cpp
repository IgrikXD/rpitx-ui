/**
 * @file sweep_generator.cpp
 * @brief SweepGenerator implementation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "sweep_generator.h"

#include <algorithm>

SweepGenerator::SweepGenerator(float bandwidth, int sampleRate)
    : sawtooth_{bandwidth * 0.5F, std::max(1, static_cast<int>(static_cast<float>(sampleRate) / RATE_HZ))} {
}

float SweepGenerator::nextSample() {
    return sawtooth_.nextSample();
}
