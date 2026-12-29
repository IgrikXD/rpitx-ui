/**
 * @file rds_encoder.h
 * @brief RDS group encoder (PI / PS / RT / CT) per EN 50067:1998.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 25.04.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string_view>

/**
 * @brief Number of 16-bit information blocks in an RDS group.
 *
 * EN 50067: every group is 4 blocks of 16 information bits, each followed
 * by a 10-bit checkword - 104 bits per group total.
 */
inline constexpr int RDS_BLOCKS_PER_GROUP{4};

/**
 * @brief Information bits per RDS block.
 */
inline constexpr int RDS_BLOCK_BITS{16};

/**
 * @brief CRC checkword length in bits (EN 50067:1998 2.1).
 */
inline constexpr int RDS_CRC_BITS{10};

/**
 * @brief Total bits per RDS group (information + CRC).
 */
inline constexpr int RDS_BITS_PER_GROUP{RDS_BLOCKS_PER_GROUP * (RDS_BLOCK_BITS + RDS_CRC_BITS)};

/**
 * @brief Streaming RDS group encoder.
 *
 * TP is 0 in every group and TA in every 0A group: the programme carries
 * no traffic announcements and refers to none via EON (EN 50067:1998
 * 3.2.1.3, table 8).
 *
 * Produces one EN 50067 RDS group at a time, cycling through 0A (PS) and
 * 2A (RT) groups with the 4A (CT) group inserted to end at every UTC
 * minute edge. The cycle pattern is fixed at 2x 0A followed by 1x 2A, which
 * meets the repetition rates of EN 50067:1998 3.1.3 (table 4): at 1187.5
 * bit/s the 3-group cycle lasts ~263 ms, so a full PS rotates in ~0.53 s
 * (4 segments at two per cycle) and an RT of 64 characters in ~4.2 s (16
 * segments at one per cycle); an RT with fewer segments rotates faster.
 *
 * The encoder does no modulation - it emits raw bit sequences that the
 * RdsModulator differentially encodes, biphase-shapes, and modulates
 * onto the 57 kHz subcarrier. Splitting concerns this way mirrors the
 * transmitter block diagram of EN 50067:1998 figure 1 and lets the
 * modulator stay free of any group-cycle state.
 *
 * @code
 * RdsEncoder enc{};
 * enc.setPi(0xFFFF);
 * enc.setPs("rpitx-ui");
 * enc.setRt("Hello, world!");
 * std::array<int, RDS_BITS_PER_GROUP> bits{};
 * enc.nextGroupBits(bits);
 * @endcode
 */
class RdsEncoder {
public:
    /**
     * @brief Maximum PS (Programme Service name) length, in characters.
     *
     * EN 50067:1998 3.1.5.1: PS is 8 characters, transmitted as 4 segments of
     * 2 characters, one segment per type 0 group.
     */
    static constexpr int PS_LENGTH{8};

    /**
     * @brief Maximum RT (RadioText) length, in characters.
     *
     * EN 50067:1998 3.1.5.3: RT is up to 64 characters in type 2A groups,
     * transmitted as up to 16 segments of 4 characters each. The length of
     * the text sets the number of its segments: a shorter text ends with
     * 0x0D, and the rest of its last segment is spaces.
     */
    static constexpr int RT_LENGTH{64};

    /**
     * @brief Construct an encoder with placeholder values.
     *
     * Defaults: PI = 0x0000, PS = 8 spaces, RT empty, mono.
     * These produce a valid (if uninformative) RDS stream; callers are
     * expected to override them with setPi() / setPs() / setRt() before
     * the first nextGroupBits() call.
     */
    RdsEncoder() {
        ps_.fill(' ');
        setRt({});
        // Load the time zone here, not with the first clock-time group in the transmit loop.
        tzset();
    }

    RdsEncoder(const RdsEncoder&)            = delete;
    RdsEncoder& operator=(const RdsEncoder&) = delete;
    RdsEncoder(RdsEncoder&&)                 = delete;
    RdsEncoder& operator=(RdsEncoder&&)      = delete;

    /**
     * @brief Set the Programme Identification (PI) code.
     *
     * EN 50067:1998 3.1.2 and annex D: PI is the 16-bit programme identification
     * code, carried in block 1 of every group.
     *
     * @param pi 16-bit PI code.
     */
    void setPi(uint16_t pi) {
        pi_ = pi;
    }

    /**
     * @brief Set the Programme Service (PS) name.
     *
     * Strings shorter than PS_LENGTH are space-padded; longer strings are
     * truncated. The PS field is transmitted two characters at a time
     * across four consecutive 0A groups (4 segments x 2 chars = 8 chars).
     * A dollar sign is sent with its code of figure E.1 (EN 50067:1998 annex E).
     *
     * @param ps Programme Service name; up to PS_LENGTH characters used.
     */
    void setPs(std::string_view ps);

    /**
     * @brief Set the RadioText (RT) string.
     *
     * Strings longer than RT_LENGTH are truncated; shorter ones end with 0x0D
     * (EN 50067:1998 3.1.5.3). The text is transmitted four characters at a
     * time, from segment address 0, across as many 2A groups as it needs. A
     * dollar sign is sent with its code of figure E.1 (EN 50067:1998 annex E).
     *
     * @param rt RadioText string; up to RT_LENGTH characters used.
     */
    void setRt(std::string_view rt);

    /**
     * @brief Mark the transmission as stereo in DI bit d0 (EN 50067:1998 3.2.1.5).
     * @param stereo true when the multiplex signal carries the stereo pilot.
     */
    void setStereo(bool stereo) {
        stereo_ = stereo;
    }

    /**
     * @brief Set how long a group takes from the nextGroupBits() call that builds it to the start of its transmission.
     *
     * The clock-time group is built that much earlier, so that its end on air meets the minute edge
     * (EN 50067:1998 3.1.5.6 note 4). Zero until set.
     *
     * @param delay Time from building a group to the start of its transmission.
     */
    void setTransmissionDelay(std::chrono::duration<double> delay) {
        transmissionDelay_ = std::chrono::round<std::chrono::system_clock::duration>(delay);
    }

    /**
     * @brief Generate the next RDS group as a flat bit sequence.
     *
     * Group selection rule, evaluated in order on each call:
     *   1. If a CT (4A) group is due (clockTimeMinute() of the start of the
     *      group's transmission differs from the one of the group before,
     *      and the group ends at most 0.1 s behind the edge of that minute),
     *      produce 4A.
     *   2. Otherwise advance the 3-step state machine: two 0A (PS)
     *      groups followed by one 2A (RT) group.
     *
     * Configuration setters (setPi / setPs / setRt / setStereo /
     * setTransmissionDelay) may be called at any time, including between
     * groups, and updates take effect on the next call to nextGroupBits().
     * The encoder owns no synchronisation, so concurrent calls from another
     * thread require external locking.
     *
     * @param bits Output buffer of exactly RDS_BITS_PER_GROUP entries.
     *             Each entry is 0 or 1.
     */
    void nextGroupBits(std::array<int, RDS_BITS_PER_GROUP>& bits);

    /**
     * @brief Populate the four blocks with the CT (clock-time, 4A) group of a UTC minute.
     *
     * A local-time offset the group cannot carry exactly sends every CT code
     * as zero (EN 50067:1998 3.1.5.6).
     *
     * @param utcDay               UTC date of the minute.
     * @param hourOfDay            UTC hour of the minute, 0..23.
     * @param minuteOfHour         Minute of the hour, 0..59.
     * @param localOffsetHalfHours Offset of the local time from UTC in half hours, or std::nullopt
     *                             when it is not a whole number of half hours within -12 h .. +12 h.
     * @param blocks               Output - blocks[1..3] populated.
     */
    static void fillCtGroup(std::chrono::sys_days utcDay, int hourOfDay, int minuteOfHour,
                            std::optional<int> localOffsetHalfHours,
                            std::array<uint16_t, RDS_BLOCKS_PER_GROUP>& blocks);

    /**
     * @brief The UTC minute a clock-time group announces when its transmission starts at groupStart.
     *
     * That is the minute half a group after the end of the group: of groups sent back to back, the first one for which
     * it is a new minute ends within half a group of the minute edge (EN 50067:1998 3.1.5.6 note 4), and carries the
     * minute that begins there (note 3).
     *
     * @param groupStart Start of the transmission of the group.
     * @return The UTC minute half a group after the end of the group.
     */
    [[nodiscard]] static std::chrono::sys_time<std::chrono::minutes> clockTimeMinute(
        std::chrono::system_clock::time_point groupStart);

private:
    /**
     * @brief Compute the EN 50067:1998 2.3 checkword of a 16-bit data block, before its offset word.
     *
     * The generator polynomial is x^10 + x^8 + x^7 + x^5 + x^4 + x^3 + 1,
     * encoded as 0x1B9 with implicit MSB.
     *
     * @param block 16-bit information block.
     * @return 10-bit CRC checkword (placed in the low 10 bits of the result).
     */
    [[nodiscard]] static uint16_t crc(uint16_t block);

    /**
     * @brief Try to populate the four blocks with a CT (clock-time, 4A) group.
     *
     * Side-effect: updates lastGroupMinute_ when the minute changes, so only
     * the first group of a minute can announce it, and only if it ends within
     * 0.1 s of its edge (EN 50067:1998 3.1.5.6 note 4). CT is the only RDS
     * group with a wall-clock dependency, so the time read is performed
     * inline here rather than in the caller.
     *
     * @param blocks Output - blocks[1..3] populated when a CT group is due.
     * @return true if a CT group was generated, false otherwise.
     */
    [[nodiscard]] bool tryFillCtGroup(std::array<uint16_t, RDS_BLOCKS_PER_GROUP>& blocks);

    /**
     * @brief Populate the four blocks with a PS-carrying 0A group.
     *
     * Block 2 carries the M/S bit, one DI bit and the PS segment index;
     * block 3 is the AF code (we transmit 0xE0CD: no AF, EN 50067:1998
     * 3.2.1.6); block 4 is the two PS characters for this segment.
     *
     * @param blocks Output - blocks[1..3] populated.
     */
    void fillPsGroup(std::array<uint16_t, RDS_BLOCKS_PER_GROUP>& blocks);

    /**
     * @brief Populate the four blocks with an RT-carrying 2A group.
     *
     * Block 2 carries the RT segment index and B0/A_B flags; blocks 3 and
     * 4 are the four RT characters for this segment.
     *
     * @param blocks Output - blocks[1..3] populated.
     */
    void fillRtGroup(std::array<uint16_t, RDS_BLOCKS_PER_GROUP>& blocks);

    /**
     * @brief Serialize the four blocks into a 104-bit MSB-first stream.
     *
     * Each block contributes 16 information bits followed by its 10-bit
     * checkword XORed with the position-specific offset word.
     *
     * @param blocks Information blocks (blocks[0] is always the PI code).
     * @param bits Output - exactly RDS_BITS_PER_GROUP bits written.
     */
    static void serializeBlocks(const std::array<uint16_t, RDS_BLOCKS_PER_GROUP>& blocks,
                                std::array<int, RDS_BITS_PER_GROUP>& bits);

    /**
     * @brief CRC offset words for each block position.
     *
     * EN 50067:1998 2.4 and table A.1: every block position uses a different offset
     * word XORed into the checkword to enable block-position synchronisation
     * at the receiver. Offset C' (variant for type-B groups) is omitted -
     * we never emit type-B groups (0B / 2B / 4B etc.).
     */
    static constexpr std::array<uint16_t, RDS_BLOCKS_PER_GROUP> OFFSET_WORDS{0x0FC, 0x198, 0x168, 0x1B4};

    uint16_t pi_{0x0000};               ///< PI code (block 1).
    bool stereo_{false};                ///< Stereo flag for DI bit d0.
    std::array<char, PS_LENGTH> ps_{};  ///< 8-char PS, space-padded.
    std::array<char, RT_LENGTH> rt_{};  ///< 64-char RT with its 0x0D if shorter, space-padded.

    /**
     * @brief 3-step group cycle counter: 0..1 emit 0A, 2 emits 2A.
     */
    int groupState_{0};

    /**
     * @brief Current PS segment, in [0, PS_LENGTH/2). Advances after each 0A.
     */
    int psSegment_{0};

    /**
     * @brief Number of RT segments that the text needs with its 0x0D, in [1, RT_LENGTH/4].
     */
    int rtSegments_{1};

    /**
     * @brief Current RT segment, in [0, rtSegments_). Advances after each 2A.
     */
    int rtSegment_{0};

    /**
     * @brief UTC minute of the last group (clockTimeMinute()); a CT group can only be due where it changes.
     */
    std::optional<std::chrono::sys_time<std::chrono::minutes>> lastGroupMinute_{std::nullopt};

    /**
     * @brief Time from building a group to the start of its transmission (setTransmissionDelay()).
     */
    std::chrono::system_clock::duration transmissionDelay_{};
};
