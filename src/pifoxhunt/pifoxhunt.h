/**
 * @file pifoxhunt.h
 * @brief CLI/runtime declarations for the amateur radio direction finding (fox hunting) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cli_parse_result.h"
#include "morse_encoder.h"

namespace pifoxhunt {
    /**
     * @brief DMA sample buffer depth.
     */
    inline constexpr uint32_t DMA_FIFO_SIZE{1024};

    /**
     * @brief Requested DMA channel; librpitx overrides it (channel 7 on BCM2711, 14 on the earlier SoCs).
     */
    inline constexpr int DMA_CHANNEL{14};

    /**
     * @brief DMA sample rate in Hz.
     */
    inline constexpr uint32_t SAMPLE_RATE{2'000};

    /**
     * @brief Largest number of Morse code samples queued per librpitx::SetIQSamples call (16 ms at the sample rate).
     *
     * Small enough for a prompt response to a stop signal, large enough to
     * amortise per-call overhead inside librpitx.
     */
    inline constexpr std::size_t DMA_BLOCK_SAMPLES{32};

    /**
     * @brief Default harmonic passed to iqdmasync.
     */
    inline constexpr int DEFAULT_HARMONIC{1};

    /**
     * @brief Sample of iqdmasync MODE_FREQ_A that keys the carrier off.
     */
    inline constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};

    /**
     * @brief Frequency of the AF tone of the A2A mode in Hz.
     */
    inline constexpr uint32_t AF_TONE_HZ{1'000};

    /**
     * @brief Samples of half a period of the AF tone.
     */
    inline constexpr std::size_t TONE_HALF_PERIOD{SAMPLE_RATE / (2 * AF_TONE_HZ)};
    static_assert(SAMPLE_RATE % (2 * AF_TONE_HZ) == 0,
                  "every half period of the AF tone must be a whole number of samples");

    /**
     * @brief Minimum keying speed in words per minute, the lowest one of the IARU ARDF rules.
     */
    inline constexpr float MIN_WPM{8.0F};

    /**
     * @brief Maximum keying speed in words per minute, the highest one of the IARU ARDF rules.
     */
    inline constexpr float MAX_WPM{15.0F};

    /**
     * @brief Number of samples of one Morse symbol (a dit) at wpm words per minute, rounded to a whole sample.
     */
    [[nodiscard]] constexpr std::size_t samplesPerSymbol(float wpm) noexcept {
        return static_cast<std::size_t>(
            // NOLINTNEXTLINE(bugprone-incorrect-roundings): wpm is positive, std::lround is not constexpr
            (static_cast<float>(SAMPLE_RATE) * rpitx::morse::WPM_TO_SYMBOL_RATE_DIVISOR / wpm) + 0.5F);
    }

    /**
     * @brief Cycle of the system clock in which transmitters 1 - 5 operate one after the other.
     */
    inline constexpr std::chrono::minutes CYCLE{5};

    /**
     * @brief Operating period: a minute of the cycle for transmitters 1 - 5, every minute for the finish beacon.
     */
    inline constexpr std::chrono::minutes OPERATING_PERIOD{1};

    /**
     * @brief Time by which the clock may be read for the next code later than one code length after this one.
     *
     * A block behind carrier-off blocks, and as much again for the jitter of the reading; the identification
     * follows a code unless the next code and the identification fit with this to spare.
     */
    inline constexpr std::chrono::microseconds NEXT_CODE_TOLERANCE{2 * DMA_BLOCK_SAMPLES * 1'000'000 / SAMPLE_RATE};

    /**
     * @brief Interval between two checks of the stop flag and the system clock while a transmitter waits for its
     *        first operating period.
     */
    inline constexpr std::chrono::milliseconds STOP_CHECK_INTERVAL{100};

    /**
     * @brief Transmitter of the classic competition, named after its code.
     */
    enum class FoxTransmitter : uint8_t {
        MO,
        MOE,
        MOI,
        MOS,
        MOH,
        MO5,
    };

    /**
     * @brief Transmitter of the classic competition: the code it sends and its minute of the cycle.
     */
    struct FoxTransmitterSpec {
        std::string_view name;   ///< --code value, sent in Morse code.
        FoxTransmitter value{};  ///< Transmitter the name stands for.
        int minute{};            ///< Minute of the cycle the transmitter operates in (1 - 5), 0 for continuously.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Transmitters of the classic competition of the IARU ARDF rules: the finish beacon and transmitters 1 - 5.
     */
    inline constexpr std::array<FoxTransmitterSpec, 6> FOX_TRANSMITTERS{{
        {.name = "MO", .value = FoxTransmitter::MO, .minute = 0, .help = "finish beacon, continuously"},
        {.name = "MOE", .value = FoxTransmitter::MOE, .minute = 1, .help = "minute 1"},
        {.name = "MOI", .value = FoxTransmitter::MOI, .minute = 2, .help = "minute 2"},
        {.name = "MOS", .value = FoxTransmitter::MOS, .minute = 3, .help = "minute 3"},
        {.name = "MOH", .value = FoxTransmitter::MOH, .minute = 4, .help = "minute 4"},
        {.name = "MO5", .value = FoxTransmitter::MO5, .minute = 5, .help = "minute 5"},
    }};

    /**
     * @brief Emission mode of the IARU ARDF rules.
     */
    enum class EmissionMode : uint8_t {
        A1A,
        A2A,
    };

    /**
     * @brief Emission mode of the IARU ARDF rules: the pad drive of a key-down symbol in the two half periods of the
     *        AF tone, as an iqdmasync MODE_FREQ_A amplitude (0 keys the carrier off, 1 - 8 set drive strength 0 - 7).
     */
    struct EmissionModeSpec {
        std::string_view name;  ///< --mode value.
        EmissionMode value{};   ///< Mode the name stands for.
        int firstHalfLevel{};   ///< Pad drive level in the first half period of the AF tone.
        int secondHalfLevel{};  ///< Pad drive level in the second half period, the first one's for no tone.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation in --help, none if the name says enough.
    };

    /**
     * @brief Keyed carrier (A1A) of the 3.5 MHz band at drive strength 7, and keyed carrier modulated by the AF tone
     *        (A2A) of the 144 MHz band at drive strengths 6 and 0: a modulation depth of about 77 % at 144 MHz.
     */
    inline constexpr std::array<EmissionModeSpec, 2> EMISSION_MODES{{
        {.name = "A1A", .value = EmissionMode::A1A, .firstHalfLevel = 8, .secondHalfLevel = 8, .help = "keyed carrier"},
        {.name            = "A2A",
         .value           = EmissionMode::A2A,
         .firstHalfLevel  = 7,
         .secondHalfLevel = 1,
         .help            = "keyed carrier modulated by a 1000 Hz tone"},
    }};

    /**
     * @brief Whether the AF tone modulates the carrier of mode.
     */
    [[nodiscard]] constexpr bool isToneModulated(const EmissionModeSpec& mode) noexcept {
        return mode.firstHalfLevel != mode.secondHalfLevel;
    }

    /**
     * @brief Longest callsign: DE and the callsign fit into a minute behind the longest code even at the lowest speed.
     */
    inline constexpr std::size_t MAX_CALLSIGN_LENGTH{15};

    /**
     * @brief Fox hunting transmitter parameters extracted from argv.
     */
    struct FoxhuntParameters {
        uint64_t transmissionFrequency{0};
        std::optional<double> crystalError;
        FoxTransmitter transmitter{FoxTransmitter::MO};  ///< Default to the finish beacon.
        EmissionMode mode{EmissionMode::A1A};            ///< Default to A1A.
        float wpm{MIN_WPM};                              ///< Default to the lowest speed of the rules.
        std::string callsign;                            ///< Empty for no identification.
    };

    /**
     * @brief Parse and validate command-line arguments via CLI11.
     */
    [[nodiscard]] rpitx::cli::ParseResult parseArgs(int argc, char* argv[], FoxhuntParameters& params);

    /**
     * @brief Render the characters of text and the word space behind them as iqdmasync MODE_FREQ_A samples.
     *
     * A key-down symbol drives the carrier at the level of the half period of the AF tone, which restarts
     * with the first half period at every element; a key-up symbol keys the carrier off.
     */
    [[nodiscard]] std::vector<std::complex<float>> renderCode(std::string_view text, const EmissionModeSpec& mode,
                                                              std::size_t symbolSamples);

    /**
     * @brief Start of the operating period of transmitter that contains now, or of the next one: the minute of
     *        the cycle of transmitters 1 - 5, every minute for the finish beacon.
     */
    [[nodiscard]] std::chrono::system_clock::time_point operatingPeriodStart(const FoxTransmitterSpec& transmitter,
                                                                             std::chrono::system_clock::time_point now);

    /**
     * @brief Place of a code that starts now in the operating periods of a transmitter.
     */
    struct CodeSlot {
        /// The code and the identification end within the operating period.
        bool fits{};
        /// No further code fits behind this one and the identification.
        bool last{};
        /// Start of the next operating period, if the code does not fit.
        std::chrono::system_clock::time_point nextPeriod;
    };

    /**
     * @brief Whether a code that starts now and the identification behind it fit into the operating period of
     *        transmitter, and whether the code is the last one of the period.
     */
    [[nodiscard]] CodeSlot codeSlot(const FoxTransmitterSpec& transmitter, std::chrono::system_clock::time_point now,
                                    std::chrono::system_clock::duration codeDuration,
                                    std::chrono::system_clock::duration idDuration);

    /**
     * @brief Run the fox hunting transmitter.
     */
    [[nodiscard]] int run(int argc, char* argv[]);
}  // namespace pifoxhunt
