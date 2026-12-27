/**
 * @file fmrds_processor.h
 * @brief FM broadcast MPX processor with embedded RDS subcarrier and optional
 *        stereo (pilot + 38 kHz suppressed-carrier L-R) generation.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <array>
#include <span>

#include "agc.h"
#include "biquad.h"
#include "rds_encoder.h"
#include "rds_modulator.h"

/**
 * @brief Configuration for FmRdsProcessor.
 *
 * @attention All fields must be set explicitly: a field left to its {} initializer is zero.
 */
struct FmRdsConfig {
    int channels{};          ///< Channel count: 1 (mono) or 2 (stereo).
    int mpxSampleRate{};     ///< MPX/DMA sample rate in Hz (228000 - locked to 4 x 57 kHz). Audio fed to
                             ///< process() must already be at this rate (AudioPipeline handles conversion).
    float peakDeviation{};   ///< FM peak deviation in Hz (75000 for FM broadcast).
    float preEmphasisTau{};  ///< Pre-emphasis time constant in seconds (50e-6 or 75e-6).
};

/**
 * @brief Streaming MPX-domain processor that converts audio + RDS into
 *        per-sample frequency-deviation values for ngfmdmasync.
 *
 * Audio chain (per input channel, applied at the processor input rate):
 *   1. HPF 30 Hz   - DC block (a residual DC offset would manifest as a
 *                    constant carrier shift that wastes deviation headroom).
 *   2. Pre-emphasis (50 / 75 us) - matches the receiver's de-emphasis so
 *                    the noise floor at the detector output stays flat.
 *   3. LPF 15 kHz  - FM broadcast audio mask. Energy above 15 kHz would
 *                    spill into the 19 kHz pilot band and break stereo
 *                    receivers; even mono receivers benefit from the
 *                    out-of-band suppression.
 *
 * Mono path uses the scalar AGC overload directly. Stereo computes a
 * single shared gain from max(|L|, |R|) and applies it to both channels,
 * which preserves the stereo image (no per-channel gain warping) while
 * giving correlated mono-on-stereo material the same level as the mono
 * path - the older hypot(L, R) formulation cost ~3 dB on such material.
 *
 * Audio file decoding, loop handling, channel preservation, and source-rate
 * conversion are handled upstream by AudioPipeline. This processor receives
 * audio already running at the MPX rate and focuses on FM-broadcast DSP:
 *
 * MPX chain (at the 228 kHz MPX rate):
 *   4. Compose MPX:
 *        - mono:    audio + RDS_subcarrier
 *        - stereo:  (L+R) + pilot_19k + (L-R) * sin(2 pi 38k t) + RDS_subcarrier
 *      Phase-locked 19 kHz pilot and 38 kHz subcarrier (38 kHz = 2 * 19 kHz)
 *      use sine LUTs sized to the integer 228 kHz / pilot_freq ratios
 *      (12 phases for 19 kHz, 6 phases for 38 kHz) so no NCO arithmetic
 *      is needed at run time.
 *   5. Hard-clamp to +-peakDeviation - the AGC can briefly overshoot on a
 *      level transient and an unclamped overshoot would radiate as
 *      adjacent-channel splatter.
 *
 * @code
 * FmRdsProcessor proc{{
 *     .channels        = 2,
 *     .mpxSampleRate   = 228000,
 *     .peakDeviation   = 75000.0F,
 *     .preEmphasisTau  = 50e-6F,
 * }};
 * proc.encoder().setPi(0xFFFF);
 * std::vector<float> audioInLR(4096 * 2);
 * std::vector<float> mpxOut(4096);
 * proc.process(audioInLR, mpxOut);
 * @endcode
 */
class FmRdsProcessor {
public:
    /**
     * @brief Construct the processor and validate the configuration.
     *
     * @param config Processor configuration; see FmRdsConfig.
     *
     * @throws std::invalid_argument when config violates a contract:
     *         channels not in {1, 2}, or non-positive mpxSampleRate.
     */
    explicit FmRdsProcessor(const FmRdsConfig& config);

    FmRdsProcessor(const FmRdsProcessor&)            = delete;
    FmRdsProcessor& operator=(const FmRdsProcessor&) = delete;
    FmRdsProcessor(FmRdsProcessor&&)                 = delete;
    FmRdsProcessor& operator=(FmRdsProcessor&&)      = delete;

    /**
     * @brief Access the underlying RDS encoder (PI / PS / RT setters).
     *
     * The processor owns the RdsModulator which in turn owns the
     * RdsEncoder; this two-step accessor lets main() reach the encoder
     * without exposing the modulator.
     *
     * @return Reference to the owned RDS encoder.
     */
    [[nodiscard]] RdsEncoder& encoder();

    /**
     * @brief Process one block of audio into MPX-domain frequency deviations.
     *
     * @pre For mono:   audioIn.size() == mpxOut.size().
     * @pre For stereo: audioIn.size() == mpxOut.size() * 2,
     *                  interleaved as L0, R0, L1, R1, ...
     *
     * @param audioIn Normalised audio samples in [-1, 1] (PCM16 / 32768 typical).
     *                Mono: single channel. Stereo: interleaved L, R.
     * @param mpxOut  Output buffer, written with one frequency deviation per
     *                MPX sample (Hz, clamped to +-peakDeviation).
     *
     * @throws std::invalid_argument when audioIn.size() does not match the
     *         per-channel contract above.
     */
    void process(std::span<const float> audioIn, std::span<float> mpxOut);

private:
    /**
     * @brief MPX-rate AGC tuning.
     *
     * Coefficients are scaled from the 48 kHz piam/pinfm leveller
     * (attack=0.003, decay=0.0001) to preserve the same approximate
     * time constants after AudioPipeline has resampled input audio to
     * the 228 kHz MPX rate before this processor runs.
     * Below the gate of -50 dBFS the envelope does not decay, so the noise
     * of a pause is not raised to the target level; the gain is limited to
     * +20 dB.
     */
    static constexpr rpitx::dsp::AgcConfig FMRDS_AGC_CONFIG{
        .target          = 0.8F,
        .attack          = 0.00063158F,
        .decay           = 0.00002105F,
        .initialEnvelope = 0.8F,
        .maxGain         = 10.0F,
        .gate            = 0.003F,
    };
    static_assert(rpitx::dsp::isValid(FMRDS_AGC_CONFIG), "FMRDS_AGC_CONFIG must be a configuration that Agc accepts");

    /**
     * @brief Audio HPF cutoff (DC blocker), in Hz.
     */
    static constexpr float HPF_CUTOFF{30.0F};

    /**
     * @brief Audio LPF cutoff: FM broadcast mask, in Hz.
     *
     * 15 kHz audio bandwidth, below the 19 kHz pilot; ITU-R BS.450-4 2.2.3.4
     * allows sub-carriers of supplementary information signals at 15 - 23 kHz.
     */
    static constexpr float LPF_CUTOFF{15'000.0F};

    /**
     * @brief Order of the Butterworth audio LPF (LPF_ORDER / 2 cascaded biquad sections).
     *
     * 4th-order Butterworth (-24 dB/oct): -9 dB at the 19 kHz pilot, -26 dB
     * an octave above 15 kHz and -35 dB at the 38 kHz stereo subcarrier.
     */
    static constexpr int LPF_ORDER{4};

    /**
     * @brief Per-channel audio gain into the L+R sum and L-R difference.
     *
     * Worked through the AGC target (0.8) the gain budget breaks down to:
     *   - mono:                   2 * 0.45 * 0.8 + 0.05 (RDS) ~= 0.77
     *                                                 -> ~58 kHz peak deviation
     *   - stereo (any L/R mix):   0.45 * 1.6 + 0.10 (pilot) + 0.05 (RDS) ~= 0.87
     *                                                 -> ~65 kHz peak deviation
     * Both stay below the 75 kHz cap of EN 50067:1998 1.3, leaving headroom
     * for AGC overshoot transients without driving the hard +-1 clamp. The
     * stereo split (M and S up to 72 %, pilot 10 %) stays within
     * ITU-R BS.450-4 2.2.2.4.
     */
    static constexpr float AUDIO_SUM_GAIN{0.45F};

    /**
     * @brief 19 kHz pilot tone level, fraction of peak deviation.
     *
     * ITU-R BS.450-4 2.2.2.4 specifies the pilot at 8 - 10 % of the peak
     * deviation. 10 %, the top of that range, keeps stereo lock margin
     * generous on inexpensive receivers.
     */
    static constexpr float PILOT_GAIN{0.10F};

    /**
     * @brief RDS subcarrier level, fraction of peak deviation.
     *
     * RdsModulator emits samples normalised to [-1, +1] (the worst-case
     * 3-pulse overlap-add peak is divided out internally), so this gain has
     * the literal physical meaning "peak RDS contribution to a sample as a
     * fraction of peakDeviation": 0.05 -> 5 % of 75 kHz = 3.75 kHz. The
     * transmitter holds a sample for 1/228000 s, which leaves
     * sin(pi/4) / (pi/4) = 90 % of a 57 kHz tone: 3.4 kHz peak deviation on
     * air; for the all-zeroes stream of EN 50067:1998 1.3 (footnote 1) about
     * 3.3 kHz, within its +-1.0 to +-7.5 kHz.
     */
    static constexpr float RDS_GAIN{0.05F};

    /**
     * @brief 19 kHz pilot phase period in 228 kHz samples (228 / 19 = 12).
     */
    static constexpr int PILOT_19K_PERIOD{12};

    /**
     * @brief 38 kHz stereo-subcarrier phase period in 228 kHz samples (228 / 38 = 6).
     *
     * Phase-locked to the 19 kHz pilot at every period boundary because
     * 12 / 6 = 2 - any receiver that recovers the pilot at the right
     * polarity automatically demodulates the L-R subcarrier coherently.
     */
    static constexpr int CARRIER_38K_PERIOD{6};

    /**
     * @brief Per-channel audio filter chain (HPF -> pre-emph -> LPF cascade).
     *
     * Bundled into a struct so the stereo case can hold two of them in a
     * std::array without repeating the per-section state at the processor
     * level. The LPF is realised as LPF_ORDER / 2 cascaded biquad sections
     * with staggered Q values (see Butterworth-cascade derivation in the
     * .cpp), giving the full 4th-order response at 15 kHz.
     *
     * Members carry trailing underscores to match the rest of the
     * codebase's class-private convention (NfmProcessor's hpf_ /
     * lpfChain_, FmRdsProcessor's filters_ / agc_ / rdsModulator_):
     * ChannelFilters is conceptually a private state cluster of
     * FmRdsProcessor, not a public POD, so its fields follow the same
     * naming rule.
     */
    struct ChannelFilters {
        rpitx::dsp::Biquad hpf_;
        rpitx::dsp::Biquad preEmphasis_;
        std::array<rpitx::dsp::Biquad, LPF_ORDER / 2> lpfChain_;

        /**
         * @brief Apply the full HPF -> pre-emph -> LPF chain to one sample.
         */
        [[nodiscard]] float process(float x);
    };

    /**
     * @brief Validate FmRdsConfig contract; throw on violation.
     *
     * Invoked from makeFilters() so it runs in the constructor's init
     * list before any Biquad is built against config. Putting the checks
     * in the constructor body would be too late: a non-positive
     * mpxSampleRate would already have produced NaN/Inf filter
     * coefficients (division by sample rate) before control reached the
     * body. Keeping it as a separate static method also makes the
     * preconditions reusable and unit-testable in isolation.
     *
     * @param config Source FmRdsConfig.
     * @throws std::invalid_argument when config violates a contract:
     *         channels not in {1, 2}, or non-positive mpxSampleRate.
     */
    static void validateConfig(const FmRdsConfig& config);

    /**
     * @brief Build one configured ChannelFilters instance (unchecked).
     *
     * Internal builder used by makeFilters() to construct each per-channel
     * filter bundle. Does not call validateConfig(): the single caller
     * (makeFilters) validates exactly once and then fans out to this
     * helper twice, so per-channel construction does not repeat the
     * checks. Not intended for direct external use.
     *
     * @param config Source FmRdsConfig (must already be validated).
     * @return Channel filter bundle initialised against the config's audio
     *         sample rate and pre-emphasis time constant.
     */
    [[nodiscard]] static ChannelFilters makeChannelFilters(const FmRdsConfig& config);

    /**
     * @brief Build the two-channel filter array, validating config once.
     *
     * Single entry point used by the constructor's init list to populate
     * filters_. Calls validateConfig(config) exactly once and then builds
     * both per-channel ChannelFilters via makeChannelFilters(), so the
     * runtime invariants are checked one time per processor instance
     * regardless of channel count.
     *
     * @param config Source FmRdsConfig.
     * @return Two-element array of channel filter bundles.
     * @throws std::invalid_argument when config violates a contract
     *         (forwarded from validateConfig()).
     */
    [[nodiscard]] static std::array<ChannelFilters, 2> makeFilters(const FmRdsConfig& config);

    /**
     * @brief Process one audio frame through the channel filters and AGC.
     *
     * Mono branches into the scalar Agc::process(float); stereo derives a
     * single shared gain from max(|L|, |R|) via Agc::updateGain() and
     * applies it to both channels. Returns the filtered, gain-adjusted,
     * clamped audio for both channels - the .q field always carries a
     * valid value (set to the L sample in mono) so the downstream stereo
     * MPX path can read both buffers without a special case.
     *
     * @param l Left-channel input sample.
     * @param r Right-channel input sample (ignored when channels == 1).
     * @return Pair of post-AGC samples (.i = L, .q = R or copy of L).
     */
    [[nodiscard]] rpitx::dsp::IqSample preprocessFrame(float l, float r);

    /**
     * @brief Build the MPX sample for one 228 kHz tick.
     *
     * Composes the audio sum with the pilot, the L-R subcarrier (stereo
     * only), and the RDS subcarrier; advances the pilot/subcarrier phase
     * counters; clamps to +-1 in normalised units before scaling to Hz.
     *
     * @param l Resampled left audio sample at 228 kHz.
     * @param r Resampled right audio sample at 228 kHz (== L for mono).
     * @return Frequency deviation in Hz, clamped to +-peakDeviation.
     */
    [[nodiscard]] float buildMpxSample(float l, float r);

    int channels_;
    float peakDeviation_;

    /**
     * @brief Per-channel audio filters; lpfChain_ shape is fixed at compile time.
     *
     * Always sized 2; in mono mode the second slot is unused (so we pay a
     * small upfront cost to avoid a polymorphic / pointer-indirected design
     * for what is otherwise a trivial container).
     */
    std::array<ChannelFilters, 2> filters_;

    /**
     * @brief Audio AGC. Used in two modes:
     *   - Mono: scalar overload Agc::process(float) on the single channel.
     *   - Stereo: Agc::updateGain(max(|L|, |R|)) - a single shared gain
     *     applied to both channels. Driving the envelope from the per-frame
     *     peak (not hypot(L, R)) avoids the ~3 dB attenuation that
     *     joint-magnitude tracking imposes on correlated mono-on-stereo
     *     material, and the shared gain keeps the L / R amplitude
     *     relationship intact so the stereo image is preserved.
     */
    rpitx::dsp::Agc agc_{FMRDS_AGC_CONFIG};

    RdsModulator rdsModulator_;

    /**
     * @brief 19 kHz pilot phase index in [0, 12). Advances by 1 per MPX sample.
     */
    int pilotPhase_{0};

    /**
     * @brief 38 kHz subcarrier phase index in [0, 6). Advances by 1 per MPX sample.
     */
    int carrierPhase_{0};

    /**
     * @brief Pre-computed sin(2 pi * 19 kHz * t) sampled at 228 kHz, length 12.
     *
     * Initialised in the .cpp - constexpr sin is C++26, and computing it
     * once at construction time costs 12 sines, well under a microsecond.
     */
    std::array<float, PILOT_19K_PERIOD> pilotTable_{};

    /**
     * @brief Pre-computed sin(2 pi * 38 kHz * t) sampled at 228 kHz, length 6.
     */
    std::array<float, CARRIER_38K_PERIOD> carrierTable_{};
};
