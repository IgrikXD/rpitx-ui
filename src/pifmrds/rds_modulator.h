/**
 * @file rds_modulator.h
 * @brief RDS biphase modulator producing the 57 kHz subcarrier baseband.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <cstddef>

#include "rds_encoder.h"
#include "rds_pulse.h"

/**
 * @brief Streaming RDS baseband modulator.
 *
 * Wraps an RdsEncoder and produces the per-228-kHz-sample MPX-band RDS
 * signal: differential encoding -> RRC-shaped Manchester biphase pulses
 * (overlap-add of the precomputed RDS_PULSE_SAMPLES kernel) -> mixing onto
 * the 57 kHz subcarrier as a 4-phase walk [0, +s, 0, -s] (which is
 * sin(2 pi * 57 kHz * t) sampled at 228 kHz, i.e. exactly four samples per
 * subcarrier cycle, in phase with the third harmonic of the 19 kHz pilot as
 * EN 50067:1998 1.2 allows).
 *
 * The modulator owns the encoder and pulls a fresh group whenever its
 * 104-bit buffer empties; callers therefore only ever interact with the
 * sample-rate output, not with bit timing or group cycling.
 *
 * @code
 * RdsModulator mod{};
 * mod.encoder().setPi(0xFFFF);
 * for (int i = 0; i < 228'000; ++i) {
 *     const float rdsSample{mod.nextSample()};   // one 228 kHz baseband sample
 *     ...
 * }
 * @endcode
 */
class RdsModulator {
public:
    RdsModulator() = default;

    RdsModulator(const RdsModulator&)            = delete;
    RdsModulator& operator=(const RdsModulator&) = delete;
    RdsModulator(RdsModulator&&)                 = delete;
    RdsModulator& operator=(RdsModulator&&)      = delete;

    /**
     * @brief Access the underlying encoder for parameter updates.
     *
     * Exposed so main() can wire CLI flags (PI / PS / RT) directly to the
     * encoder without the modulator having to mirror every setter.
     *
     * @return Reference to the owned encoder.
     */
    [[nodiscard]] RdsEncoder& encoder() {
        return encoder_;
    }

    /**
     * @brief Generate one 228 kHz baseband sample of the RDS subcarrier.
     *
     * Internally advances the bit / pulse / subcarrier-phase state machine.
     * The output is normalised to [-1, +1] (worst-case 3-pulse overlap-add
     * peak divided out via rdsBiphasePulseOverlapPeak()), so callers can
     * scale by an absolute deviation budget and read the result as a literal
     * peak deviation contribution in the same units as that budget.
     *
     * @return RDS baseband sample at 228 kHz, in [-1, +1].
     */
    [[nodiscard]] float nextSample();

private:
    /**
     * @brief Pull the next bit from the buffer, refilling from the encoder
     *        when exhausted.
     * @return Next raw RDS bit (0 or 1, before differential encoding).
     */
    int nextBit();

    /**
     * @brief Run the first two bit periods without output, so the first
     *        emitted sample already sees the overlap of three pulses.
     *
     * Without it, the cold-start modulator would emit one bit period of a
     * single pulse and one of two overlapping pulses - an RRC edge transient
     * on the subcarrier. The two bit periods run through produceSample(), so
     * every slot they read is cleared before the buffer wraps.
     *
     * Called lazily from nextSample() rather than from the constructor so
     * priming consumes bits from the encoder configured by main()
     * (PI / PS / RT), not the default-constructed encoder state.
     */
    void prime();

    /**
     * @brief Advance by one 228 kHz sample: stamp the pulse of the next bit
     *        at a bit boundary, then read and clear one slot of the buffer.
     *
     * @return RDS baseband sample at 228 kHz, in [-1, +1].
     */
    inline float produceSample();

    /**
     * @brief Apply differential encoding to a raw RDS bit.
     *
     * EN 50067:1998 1.6: differential encoding XORs the current bit with
     * the previous output, which keeps the receiver agnostic to absolute
     * carrier polarity (a 180-deg phase ambiguity is inherent to BPSK).
     *
     * @param rawBit Raw RDS bit from the encoder (0 or 1).
     * @return Differentially-encoded bit (0 or 1).
     */
    int differentialEncode(int rawBit) {
        lastEncoded_ ^= rawBit & 1;
        return lastEncoded_;
    }

    /**
     * @brief Stamp a new biphase pulse into the rolling overlap-add buffer.
     *
     * The RDS pulse spans three RDS bit periods (RDS_PULSE_SAMPLES samples
     * at 228 kHz), so successive pulses overlap by two bits. The pulse is
     * added for a differentially-encoded 1 and subtracted for a 0, the
     * impulse pairs of equations (1) and (2) of EN 50067:1998 1.7.
     *
     * @param invert If true, subtract the pulse (negative polarity); else add.
     */
    void stampPulse(bool invert);

    /**
     * @brief Group-bit buffer; refilled from the encoder whenever empty.
     */
    std::array<int, RDS_BITS_PER_GROUP> bitBuffer_{};

    /**
     * @brief Read position in bitBuffer_; equals RDS_BITS_PER_GROUP when empty.
     */
    int bitPos_{RDS_BITS_PER_GROUP};

    /**
     * @brief Differential-encoder state (last emitted bit).
     */
    int lastEncoded_{0};

    /**
     * @brief Rolling overlap-add buffer of partially-emitted RDS pulses.
     *
     * Sized to RDS_PULSE_SAMPLES so a freshly stamped pulse never wraps
     * onto itself before being read out. Indexed circularly via readIndex_,
     * which advances by 1 sample per produceSample(), and writeIndex_, which
     * advances by RDS_SAMPLES_PER_BIT per stampPulse().
     */
    std::array<float, RDS_PULSE_SAMPLES> overlapBuffer_{};

    /**
     * @brief Write head into overlapBuffer_, advanced by RDS_SAMPLES_PER_BIT
     *        each time a new pulse is stamped.
     */
    int writeIndex_{0};

    /**
     * @brief Read head into overlapBuffer_, advanced by 1 each produceSample().
     */
    int readIndex_{0};

    /**
     * @brief Samples since the last bit boundary; starts at a boundary, so
     *        the first produceSample() call fetches a bit and stamps its pulse.
     */
    std::size_t samplesSinceBit_{RDS_SAMPLES_PER_BIT};

    /**
     * @brief Gates the one-shot prime() call from nextSample().
     */
    bool primed_{false};

    /**
     * @brief 57 kHz subcarrier phase index in [0, 4).
     *
     * 228 kHz / 57 kHz = 4 exactly, so the trigonometric carrier collapses
     * to a 4-element table. We use the sine sequence [0, +1, 0, -1] (as
     * opposed to the cosine [+1, 0, -1, 0]) so the subcarrier crosses zero
     * with positive slope at sample 0, in phase with the third harmonic of
     * the 19 kHz pilot. That also matches Christophe Jacquet's reference
     * modulator.
     */
    int subcarrierPhase_{0};

    RdsEncoder encoder_;  ///< Owned bit-stream source.
};
