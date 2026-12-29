/**
 * @file test_rds_encoder.cpp
 * @brief Unit tests for the RDS group encoder.
 *
 * The expected values come from EN 50067:1998; the clauses, figures and tables are named at the tests.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "rds_encoder.h"
#include "rds_receiver.h"

namespace {
    /**
     * @brief Group type code of a clock-time group, which takes the place of the next group once a minute of the
     *        system clock.
     */
    constexpr int CLOCK_TIME_TYPE_CODE{4};

    /**
     * @brief Duration of one group to the microsecond: 104 bits at 1187.5 bit/s (1.5).
     */
    constexpr std::chrono::microseconds GROUP_DURATION{87'579};

    /**
     * @brief The next count groups of rdsEncoder that are not clock-time groups.
     */
    std::vector<rds_receiver::Group> programmeGroupsOf(RdsEncoder& rdsEncoder, std::size_t count) {
        std::vector<rds_receiver::Group> groups;
        std::array<int, RDS_BITS_PER_GROUP> bits{};
        while (groups.size() < count) {
            rdsEncoder.nextGroupBits(bits);
            if (const rds_receiver::Group group{rds_receiver::groupOf(bits)};
                group.typeCode() != CLOCK_TIME_TYPE_CODE) {
                groups.push_back(group);
            }
        }
        return groups;
    }

    /**
     * @brief The next count groups of rdsEncoder with the given group type code.
     */
    std::vector<rds_receiver::Group> groupsOfType(RdsEncoder& rdsEncoder, int typeCode, std::size_t count) {
        std::vector<rds_receiver::Group> groups;
        std::array<int, RDS_BITS_PER_GROUP> bits{};
        while (groups.size() < count) {
            rdsEncoder.nextGroupBits(bits);
            if (const rds_receiver::Group group{rds_receiver::groupOf(bits)}; group.typeCode() == typeCode) {
                groups.push_back(group);
            }
        }
        return groups;
    }

    /**
     * @brief The given field of block 2 of every group: block 2 shifted right by shift and masked.
     */
    std::vector<int> block2FieldsOf(const std::vector<rds_receiver::Group>& groups, unsigned shift, unsigned mask) {
        std::vector<int> fields(groups.size());
        std::ranges::transform(groups, fields.begin(), [shift, mask](const rds_receiver::Group& group) {
            return static_cast<int>((static_cast<unsigned>(group.words[1]) >> shift) & mask);
        });
        return fields;
    }

    struct CheckwordTestCase {
        std::string_view name;
        uint16_t informationWord{};
        uint16_t expectedCheckBits{};
    };

    /**
     * @brief Render a CheckwordTestCase as its name and the expected check bits for gtest listings and failure
     *        messages.
     */
    void PrintTo(const CheckwordTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {informationWord=" << testCase.informationWord
            << ", expectedCheckBits=" << testCase.expectedCheckBits << "}";
    }

    /**
     * @brief The sixteen rows of the generator matrix of figure B.1: the check bits c9 .. c0 of the information
     *        words with one bit set, from m15 down to m0.
     */
    std::vector<CheckwordTestCase> makeCheckwordTestCases() {
        return {
            CheckwordTestCase{.name = "M15", .informationWord = 0x8000, .expectedCheckBits = 0b0001110111},
            CheckwordTestCase{.name = "M14", .informationWord = 0x4000, .expectedCheckBits = 0b1011100111},
            CheckwordTestCase{.name = "M13", .informationWord = 0x2000, .expectedCheckBits = 0b1110101111},
            CheckwordTestCase{.name = "M12", .informationWord = 0x1000, .expectedCheckBits = 0b1100001011},
            CheckwordTestCase{.name = "M11", .informationWord = 0x0800, .expectedCheckBits = 0b1101011001},
            CheckwordTestCase{.name = "M10", .informationWord = 0x0400, .expectedCheckBits = 0b1101110000},
            CheckwordTestCase{.name = "M9", .informationWord = 0x0200, .expectedCheckBits = 0b0110111000},
            CheckwordTestCase{.name = "M8", .informationWord = 0x0100, .expectedCheckBits = 0b0011011100},
            CheckwordTestCase{.name = "M7", .informationWord = 0x0080, .expectedCheckBits = 0b0001101110},
            CheckwordTestCase{.name = "M6", .informationWord = 0x0040, .expectedCheckBits = 0b0000110111},
            CheckwordTestCase{.name = "M5", .informationWord = 0x0020, .expectedCheckBits = 0b1011000111},
            CheckwordTestCase{.name = "M4", .informationWord = 0x0010, .expectedCheckBits = 0b1110111111},
            CheckwordTestCase{.name = "M3", .informationWord = 0x0008, .expectedCheckBits = 0b1100000011},
            CheckwordTestCase{.name = "M2", .informationWord = 0x0004, .expectedCheckBits = 0b1101011101},
            CheckwordTestCase{.name = "M1", .informationWord = 0x0002, .expectedCheckBits = 0b1101110010},
            CheckwordTestCase{.name = "M0", .informationWord = 0x0001, .expectedCheckBits = 0b0110111001},
        };
    }
}  // namespace

class RdsEncoderCheckwordTest : public ::testing::TestWithParam<CheckwordTestCase> {};

/**
 * @brief An information bit is protected by its row of the generator matrix, to which block 1 adds the offset
 *        word A, 0011111100 (table A.1).
 *
 * The PI code is the information word of block 1.
 */
TEST_P(RdsEncoderCheckwordTest, ProtectsAnInformationBitWithItsRowOfTheGeneratorMatrix) {
    const auto& testCase{GetParam()};
    RdsEncoder rdsEncoder;
    rdsEncoder.setPi(testCase.informationWord);

    const std::vector<rds_receiver::Group> groups{programmeGroupsOf(rdsEncoder, 1)};

    EXPECT_EQ(groups.front().checkwords[0], testCase.expectedCheckBits ^ rds_receiver::OFFSET_WORDS[0]);
}

INSTANTIATE_TEST_SUITE_P(SingleBits, RdsEncoderCheckwordTest, ::testing::ValuesIn(makeCheckwordTestCases()),
                         [](const ::testing::TestParamInfo<CheckwordTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Every block of every group carries the checkword of its information word and of its place in the
 *        group: the offset words A, B, C and D (2.3, 2.4).
 *
 * 24 groups are eight turns of the group cycle.
 */
TEST(RdsEncoderGroupTest, GivesEveryBlockTheCheckwordOfItsPlaceInTheGroup) {
    RdsEncoder rdsEncoder;
    rdsEncoder.setPi(0xD3C5);
    rdsEncoder.setPs("Q0CAL");
    rdsEncoder.setRt("Unit tests on the air");

    const std::vector<rds_receiver::Group> groups{programmeGroupsOf(rdsEncoder, 24)};

    EXPECT_TRUE(std::ranges::all_of(groups, &rds_receiver::Group::valid));
}

/**
 * @brief Block 1 of every group is the PI code (figure 9).
 */
TEST(RdsEncoderGroupTest, SendsThePiCodeInBlock1OfEveryGroup) {
    constexpr uint16_t pi{0xD3C5};
    RdsEncoder rdsEncoder;
    rdsEncoder.setPi(pi);

    const std::vector<rds_receiver::Group> groups{programmeGroupsOf(rdsEncoder, 25)};

    EXPECT_TRUE(std::ranges::all_of(groups, [](const rds_receiver::Group& group) { return group.words[0] == pi; }));
}

/**
 * @brief Two type 0A groups and one type 2A group are sent in turn, the name first.
 *
 * The five most significant bits of block 2 are the group type code and the version bit B0 (figure 9): 00000
 * for 0A and 00100 for 2A.
 */
TEST(RdsEncoderGroupTest, SendsTwoType0AGroupsAndOneType2AGroupInTurn) {
    const std::vector<int> expectedTypes{0, 0, 4, 0, 0, 4, 0, 0, 4};
    RdsEncoder rdsEncoder;

    const std::vector<rds_receiver::Group> groups{programmeGroupsOf(rdsEncoder, expectedTypes.size())};

    EXPECT_EQ(block2FieldsOf(groups, 11, 0x1F), expectedTypes);
}

/**
 * @brief The programme groups of 5 seconds hold at least the sixteen type 2A groups that a RadioText of 64
 *        characters takes (3.1.3, table 4 note 2).
 */
TEST(RdsEncoderGroupTest, SendsSixteenType2AGroupsWithinFiveSeconds) {
    constexpr auto groupsInFiveSeconds{static_cast<std::size_t>(std::chrono::seconds{5} / GROUP_DURATION)};
    RdsEncoder rdsEncoder;

    const std::vector<int> typeCodes{block2FieldsOf(programmeGroupsOf(rdsEncoder, groupsInFiveSeconds), 12, 0xF)};

    EXPECT_GE(std::ranges::count(typeCodes, 2), 16);
}

/**
 * @brief A type 0A group names neither a traffic programme nor an announcement, no programme type, and music.
 *
 * Block 2 of figure 12 below the type code: TP, the five PTY bits, TA and M/S, here at the bits 10 .. 3. TP
 * and TA are 0 for a programme without traffic announcements (table 8), and the M/S bit is 1 when the switch is
 * not used (3.2.1.4).
 */
TEST(RdsEncoderType0ATest, SendsNoTrafficFlagsNoProgrammeTypeAndTheMusicBit) {
    const std::vector<int> expectedFields{0b00000001, 0b00000001, 0b00000001, 0b00000001};
    RdsEncoder rdsEncoder;

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, expectedFields.size())};

    EXPECT_EQ(block2FieldsOf(groups, 3, 0xFF), expectedFields);
}

/**
 * @brief The segment address C1 C0 of the type 0A groups counts the four segments of the name over and over
 *        (figure 12).
 */
TEST(RdsEncoderType0ATest, AddressesTheFourSegmentsOfTheNameInTurn) {
    const std::vector<int> expectedAddresses{0, 1, 2, 3, 0, 1, 2, 3};
    RdsEncoder rdsEncoder;

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, expectedAddresses.size())};

    EXPECT_EQ(block2FieldsOf(groups, 0, 0x3), expectedAddresses);
}

/**
 * @brief Block 3 of a type 0A group states that no alternative frequency exists: the AF code 224 and the filler
 *        code 205 (table 11, 3.2.1.6.3).
 */
TEST(RdsEncoderType0ATest, StatesThatNoAlternativeFrequencyExists) {
    constexpr uint16_t noAlternativeFrequency{(224U << 8U) | 205U};
    RdsEncoder rdsEncoder;

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, 4)};

    EXPECT_TRUE(std::ranges::all_of(
        groups, [](const rds_receiver::Group& group) { return group.words[2] == noAlternativeFrequency; }));
}

namespace {
    struct PsNameTestCase {
        std::string_view name;
        std::string_view ps;
        std::array<uint16_t, 4> expectedSegments{};
    };

    /**
     * @brief Render a PsNameTestCase as its name and the PS name for gtest listings and failure messages.
     */
    void PrintTo(const PsNameTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {ps=" << testCase.ps << "}";
    }

    /**
     * @brief PS names with the two characters of each of their four segments, the left one in the upper byte of
     *        block 4: a name of eight characters, a shorter one that is filled up with spaces (20 hex) and a
     *        longer one of which the first eight characters are sent.
     */
    std::vector<PsNameTestCase> makePsNameTestCases() {
        return {
            PsNameTestCase{
                .name = "EightCharacters", .ps = "ABCDEFGH", .expectedSegments = {0x4142, 0x4344, 0x4546, 0x4748}},
            PsNameTestCase{
                .name = "FiveCharacters", .ps = "Q0CAL", .expectedSegments = {0x5130, 0x4341, 0x4C20, 0x2020}},
            PsNameTestCase{
                .name = "TenCharacters", .ps = "ABCDEFGHIJ", .expectedSegments = {0x4142, 0x4344, 0x4546, 0x4748}},
        };
    }
}  // namespace

class RdsEncoderPsNameTest : public ::testing::TestWithParam<PsNameTestCase> {};

/**
 * @brief The PS name is sent two characters a type 0A group, from left to right with the segment address
 *        (figure 12, note 7).
 */
TEST_P(RdsEncoderPsNameTest, SendsTheNameTwoCharactersAGroup) {
    const auto& testCase{GetParam()};
    RdsEncoder rdsEncoder;
    rdsEncoder.setPs(testCase.ps);

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, 4)};

    std::array<uint16_t, 4> segments{};
    std::ranges::transform(groups, segments.begin(), [](const rds_receiver::Group& group) { return group.words[3]; });
    EXPECT_EQ(segments, testCase.expectedSegments);
}

INSTANTIATE_TEST_SUITE_P(Lengths, RdsEncoderPsNameTest, ::testing::ValuesIn(makePsNameTestCases()),
                         [](const ::testing::TestParamInfo<PsNameTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct DecoderIdentificationTestCase {
        std::string_view name;
        bool stereo{};
        std::vector<int> expectedBits;
    };

    /**
     * @brief Render a DecoderIdentificationTestCase as its name for gtest listings and failure messages.
     */
    void PrintTo(const DecoderIdentificationTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {stereo=" << std::boolalpha << testCase.stereo << "}";
    }

    /**
     * @brief The DI bits d3, d2, d1 and d0 as they travel with the segment addresses 0 to 3 (figure 12,
     *        note 5): d0 is 1 for stereo and 0 for mono, the other three stay 0 (table 9).
     */
    std::vector<DecoderIdentificationTestCase> makeDecoderIdentificationTestCases() {
        return {
            DecoderIdentificationTestCase{.name = "Mono", .stereo = false, .expectedBits = {0, 0, 0, 0}},
            DecoderIdentificationTestCase{.name = "Stereo", .stereo = true, .expectedBits = {0, 0, 0, 1}},
        };
    }
}  // namespace

class RdsEncoderDecoderIdentificationTest : public ::testing::TestWithParam<DecoderIdentificationTestCase> {};

/**
 * @brief The decoder identification is sent one bit a type 0A group, d3 first, and tells stereo from mono in
 *        its last bit.
 */
TEST_P(RdsEncoderDecoderIdentificationTest, MarksStereoInTheLastBitOfTheDecoderIdentification) {
    const auto& testCase{GetParam()};
    RdsEncoder rdsEncoder;
    rdsEncoder.setStereo(testCase.stereo);

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, 4)};

    EXPECT_EQ(block2FieldsOf(groups, 2, 0x1), testCase.expectedBits);
}

INSTANTIATE_TEST_SUITE_P(Transmissions, RdsEncoderDecoderIdentificationTest,
                         ::testing::ValuesIn(makeDecoderIdentificationTestCases()),
                         [](const ::testing::TestParamInfo<DecoderIdentificationTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief The characters of the RadioText that the next type 2A groups carry, two rotations of the longest
     *        text: four a group, the first two in block 3 and the other two in block 4, placed by the segment
     *        address. The text ends with the highest address sent, and a question mark stands for a character
     *        of an address below it that was not sent.
     */
    std::string radioTextOf(RdsEncoder& rdsEncoder) {
        const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 2, 32)};
        std::string text;
        for (const rds_receiver::Group& group: groups) {
            const std::size_t first{(static_cast<std::size_t>(group.words[1]) & 0xFU) * 4};
            text.resize(std::max(text.size(), first + 4), '?');
            text[first]     = static_cast<char>(group.words[2] >> 8U);
            text[first + 1] = static_cast<char>(group.words[2] & 0xFFU);
            text[first + 2] = static_cast<char>(group.words[3] >> 8U);
            text[first + 3] = static_cast<char>(group.words[3] & 0xFFU);
        }
        return text;
    }

    struct RadioTextTestCase {
        std::string_view name;
        std::string_view rt;
        std::string_view expectedText;  ///< The characters of every segment that is sent.
    };

    /**
     * @brief Render a RadioTextTestCase as its name and the length of the text for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RadioTextTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {length=" << testCase.rt.size() << "}";
    }

    /**
     * @brief RadioTexts with what is sent for them: the length of the text sets the number of its segments
     *        (3.1.5.3). A text shorter than 64 characters ends with the code 0D hex, and spaces fill its last
     *        segment; one of 64 characters is sent as it is, and of a longer one the first 64 characters.
     */
    std::vector<RadioTextTestCase> makeRadioTextTestCases() {
        return {
            RadioTextTestCase{.name = "NoCharacter", .rt = "", .expectedText = "\r   "},
            RadioTextTestCase{.name = "ThreeCharacters", .rt = "ABC", .expectedText = "ABC\r"},
            RadioTextTestCase{.name = "FourCharacters", .rt = "ABCD", .expectedText = "ABCD\r   "},
            RadioTextTestCase{.name = "FiveCharacters", .rt = "HELLO", .expectedText = "HELLO\r  "},
            RadioTextTestCase{.name         = "SixtyCharacters",
                              .rt           = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwx",
                              .expectedText = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwx\r   "},
            RadioTextTestCase{.name         = "SixtyThreeCharacters",
                              .rt           = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+",
                              .expectedText = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+\r"},
            RadioTextTestCase{.name         = "SixtyFourCharacters",
                              .rt           = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-",
                              .expectedText = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-"},
            RadioTextTestCase{.name         = "SixtySixCharacters",
                              .rt           = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-*/",
                              .expectedText = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-"},
        };
    }
}  // namespace

class RdsEncoderRadioTextTest : public ::testing::TestWithParam<RadioTextTestCase> {};

/**
 * @brief The RadioText is sent four characters a type 2A group, from left to right with the segment address
 *        (figure 16), in the segments its length needs and no further one (3.1.5.3).
 */
TEST_P(RdsEncoderRadioTextTest, SendsTheTextFourCharactersAGroup) {
    const auto& testCase{GetParam()};
    RdsEncoder rdsEncoder;
    rdsEncoder.setRt(testCase.rt);

    EXPECT_EQ(radioTextOf(rdsEncoder), testCase.expectedText);
}

/**
 * @brief Block 2 of the type 2A groups is the type code 0010, version A, and the segment address C3 .. C0,
 *        which counts the segments of the text over and over; TP, PTY and the text A/B flag stay 0
 *        (figure 16).
 */
TEST_P(RdsEncoderRadioTextTest, AddressesTheSegmentsOfTheTextInTurn) {
    const auto& testCase{GetParam()};
    const std::size_t segments{testCase.expectedText.size() / 4};
    std::vector<int> expectedBlocks;
    for (std::size_t sent{0}; sent <= segments; ++sent) {
        expectedBlocks.push_back(static_cast<int>(0x2000U | (sent % segments)));
    }
    RdsEncoder rdsEncoder;
    rdsEncoder.setRt(testCase.rt);

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 2, expectedBlocks.size())};

    EXPECT_EQ(block2FieldsOf(groups, 0, 0xFFFF), expectedBlocks);
}

INSTANTIATE_TEST_SUITE_P(Lengths, RdsEncoderRadioTextTest, ::testing::ValuesIn(makeRadioTextTestCases()),
                         [](const ::testing::TestParamInfo<RadioTextTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A dollar sign of the PS name is sent with its code of figure E.1, AB hex (column 10, line 11); its ASCII
 *        code 24 hex is the currency sign there.
 */
TEST(RdsEncoderCharacterTest, SendsTheDollarSignOfTheNameWithItsCodeOfFigureE1) {
    constexpr std::array<uint16_t, 4> expectedSegments{0x5553, 0xAB35, 0x2020, 0x2020};
    RdsEncoder rdsEncoder;
    rdsEncoder.setPs("US$5");

    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, 4)};

    std::array<uint16_t, 4> segments{};
    std::ranges::transform(groups, segments.begin(), [](const rds_receiver::Group& group) { return group.words[3]; });
    EXPECT_EQ(segments, expectedSegments);
}

/**
 * @brief A dollar sign of the RadioText is sent with its code of figure E.1 as well.
 */
TEST(RdsEncoderCharacterTest, SendsTheDollarSignOfTheTextWithItsCodeOfFigureE1) {
    const std::string expectedText{'\xAB', '5', '\r', ' '};
    RdsEncoder rdsEncoder;
    rdsEncoder.setRt("$5");

    EXPECT_EQ(radioTextOf(rdsEncoder), expectedText);
}

/**
 * @brief A new text starts with the segment address 0000 and takes the segments of its own length (3.1.5.3),
 *        also when a longer text before it was left unfinished.
 */
TEST(RdsEncoderType2ATest, StartsANewTextWithTheFirstSegmentAddress) {
    const std::vector<int> expectedBlocks{0x2000, 0x2001, 0x2000};
    RdsEncoder rdsEncoder;
    rdsEncoder.setRt("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-");
    // The first three of the sixteen segments of the text.
    groupsOfType(rdsEncoder, 2, 3);

    rdsEncoder.setRt("HELLO");
    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 2, expectedBlocks.size())};

    EXPECT_EQ(block2FieldsOf(groups, 0, 0xFFFF), expectedBlocks);
}

/**
 * @brief An encoder that has been given nothing sends the PI code 0000, a name of spaces and a text without a
 *        character.
 */
TEST(RdsEncoderGroupTest, SendsANameOfSpacesAndAnEmptyTextUntilTheyAreSet) {
    RdsEncoder rdsEncoder;

    const std::string text{radioTextOf(rdsEncoder)};
    const std::vector<rds_receiver::Group> groups{groupsOfType(rdsEncoder, 0, 4)};

    EXPECT_EQ(text, "\r   ");
    EXPECT_TRUE(std::ranges::all_of(
        groups, [](const rds_receiver::Group& group) { return group.words[0] == 0x0000 && group.words[3] == 0x2020; }));
}

namespace {
    struct ClockTimeTestCase {
        std::string_view name;
        std::chrono::year_month_day utcDate;
        int hourOfDay{};
        int minuteOfHour{};
        std::optional<int> localOffsetHalfHours;
        std::array<uint16_t, 3> expectedBlocks{};
    };

    /**
     * @brief Render a ClockTimeTestCase as its name and the UTC time for gtest listings and failure messages.
     */
    void PrintTo(const ClockTimeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {utc=" << static_cast<int>(testCase.utcDate.year()) << "-"
            << static_cast<unsigned>(testCase.utcDate.month()) << "-" << static_cast<unsigned>(testCase.utcDate.day())
            << " " << testCase.hourOfDay << ":" << testCase.minuteOfHour << "}";
    }

    /**
     * @brief Minutes with the blocks 2, 3 and 4 of their type 4A group (figure 20).
     *
     * The Modified Julian Day follows annex G: MJD = 14956 + D + int[(Y - L) * 365.25] +
     * int[(M + 1 + L * 12) * 30.6001], with Y counted from 1900 and L = 1 in January and February. For
     * 11 December 2026 that is 14956 + 11 + 46021 + 397 = 61385. The two upper bits of its 17 are the last bits
     * of block 2, behind the type code 0100; block 3 holds its other 15 bits and the upper bit of the hour;
     * block 4 the other four bits of the hour, the six of the minute, the sense of the local offset (1 for a
     * negative one) and its five bits in half hours:
     *
     * - 2026-12-11 12:35, +1 h: MJD 61385 = 0 1110 1111 1100 1001b, hour 01100b, minute 100011b, offset 00010b;
     * - 1999-12-31 23:59, -5 h: MJD 51543, hour 10111b, minute 111011b, offset 1 01010b;
     * - 2040-02-29 00:00, 0 h: MJD 66213 = 1 0000 0010 1010 0101b, the leap day of a year whose MJD needs
     *   the 17th bit;
     * - 2027-01-01 16:00, +12 h: MJD 61406 with the largest offset;
     * - a local offset that is not known or that the group cannot carry: every CT code is zero (3.1.5.6).
     */
    std::vector<ClockTimeTestCase> makeClockTimeTestCases() {
        return {
            ClockTimeTestCase{.name                 = "MiddayAnHourAhead",
                              .utcDate              = std::chrono::year{2026} / std::chrono::December / 11,
                              .hourOfDay            = 12,
                              .minuteOfHour         = 35,
                              .localOffsetHalfHours = 2,
                              .expectedBlocks       = {0x4001, 0xDF92, 0xC8C2}},
            ClockTimeTestCase{.name                 = "LastMinuteOfAYearFiveHoursBehind",
                              .utcDate              = std::chrono::year{1999} / std::chrono::December / 31,
                              .hourOfDay            = 23,
                              .minuteOfHour         = 59,
                              .localOffsetHalfHours = -10,
                              .expectedBlocks       = {0x4001, 0x92AF, 0x7EEA}},
            ClockTimeTestCase{.name                 = "MidnightOfALeapDay",
                              .utcDate              = std::chrono::year{2040} / std::chrono::February / 29,
                              .hourOfDay            = 0,
                              .minuteOfHour         = 0,
                              .localOffsetHalfHours = 0,
                              .expectedBlocks       = {0x4002, 0x054A, 0x0000}},
            ClockTimeTestCase{.name                 = "AfternoonTwelveHoursAhead",
                              .utcDate              = std::chrono::year{2027} / std::chrono::January / 1,
                              .hourOfDay            = 16,
                              .minuteOfHour         = 0,
                              .localOffsetHalfHours = 24,
                              .expectedBlocks       = {0x4001, 0xDFBD, 0x0018}},
            ClockTimeTestCase{.name                 = "LocalOffsetNotKnown",
                              .utcDate              = std::chrono::year{2026} / std::chrono::December / 11,
                              .hourOfDay            = 12,
                              .minuteOfHour         = 35,
                              .localOffsetHalfHours = std::nullopt,
                              .expectedBlocks       = {0x4000, 0x0000, 0x0000}},
        };
    }
}  // namespace

class RdsEncoderClockTimeTest : public ::testing::TestWithParam<ClockTimeTestCase> {};

/**
 * @brief A clock-time group carries the Modified Julian Day, the UTC hour and minute and the local offset of
 *        its minute, or zeros when the local time cannot be given exactly.
 */
TEST_P(RdsEncoderClockTimeTest, CarriesTheDateTheTimeAndTheLocalOffsetOfTheMinute) {
    const auto& testCase{GetParam()};
    std::array<uint16_t, RDS_BLOCKS_PER_GROUP> blocks{};

    RdsEncoder::fillCtGroup(std::chrono::sys_days{testCase.utcDate},
                            testCase.hourOfDay,
                            testCase.minuteOfHour,
                            testCase.localOffsetHalfHours,
                            blocks);

    const std::array<uint16_t, 3> clockTimeBlocks{blocks[1], blocks[2], blocks[3]};
    EXPECT_EQ(clockTimeBlocks, testCase.expectedBlocks);
}

INSTANTIATE_TEST_SUITE_P(Instants, RdsEncoderClockTimeTest, ::testing::ValuesIn(makeClockTimeTestCases()),
                         [](const ::testing::TestParamInfo<ClockTimeTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A group announces the minute that begins half a group after its end: one of 104 bits at 1187.5 bit/s (1.5)
 *        lasts 87.579 ms, so one that starts 131.368 ms before a minute edge ends half a group before it and is the
 *        first to announce the minute that begins there (3.1.5.6 notes 3 and 4); one that starts a microsecond
 *        earlier still announces the minute before.
 */
TEST(RdsEncoderClockTimeMinuteTest, AnnouncesTheMinuteBeginningHalfAGroupAfterTheEndOfTheGroup) {
    constexpr std::chrono::sys_time<std::chrono::minutes> minuteEdge{
        std::chrono::sys_days{std::chrono::year{2026} / std::chrono::December / 16} + std::chrono::hours{22} +
        std::chrono::minutes{41}};

    const auto minuteOfTheFirstStart{RdsEncoder::clockTimeMinute(minuteEdge - std::chrono::microseconds{131'368})};
    const auto minuteOfAnEarlierStart{RdsEncoder::clockTimeMinute(minuteEdge - std::chrono::microseconds{131'369})};

    EXPECT_EQ((minuteOfTheFirstStart - minuteEdge).count(), 0);
    EXPECT_EQ((minuteOfAnEarlierStart - minuteEdge).count(), -1);
}

namespace {
    /**
     * @brief The UTC minute a clock-time group carries: its Modified Julian Day, hour and minute (figure 20).
     */
    std::chrono::sys_time<std::chrono::minutes> announcedMinuteOf(const rds_receiver::Group& group) {
        constexpr std::chrono::sys_days mjdEpoch{std::chrono::year{1858} / std::chrono::November / 17};
        const unsigned block2{group.words[1]};
        const unsigned block3{group.words[2]};
        const unsigned block4{group.words[3]};
        const auto mjd{static_cast<int>(((block2 & 0x3U) << 15U) | (block3 >> 1U))};
        const auto hour{static_cast<int>(((block3 & 0x1U) << 4U) | (block4 >> 12U))};
        const auto minute{static_cast<int>((block4 >> 6U) & 0x3FU)};
        return mjdEpoch + std::chrono::days{mjd} + std::chrono::hours{hour} + std::chrono::minutes{minute};
    }
}  // namespace

/**
 * @brief The clock-time group is timed by the start of its transmission: with a delay that starts the next group a
 *        group before a minute edge a day ahead, that group ends at the edge and announces the minute beginning there.
 *
 * Where the local time of the time zone cannot be carried, every CT code is zero and the test is skipped.
 */
TEST(RdsEncoderTransmissionDelayTest, AnnouncesTheMinuteAtTheEndOfTheDelayedGroup) {
    std::array<int, RDS_BITS_PER_GROUP> bits{};
    RdsEncoder rdsEncoder;
    rdsEncoder.nextGroupBits(bits);
    const auto now{std::chrono::system_clock::now()};
    const auto minuteEdge{std::chrono::ceil<std::chrono::minutes>(now) + std::chrono::days{1}};
    rdsEncoder.setTransmissionDelay(minuteEdge - GROUP_DURATION - now);

    rdsEncoder.nextGroupBits(bits);

    const rds_receiver::Group group{rds_receiver::groupOf(bits)};
    ASSERT_EQ(group.typeCode(), CLOCK_TIME_TYPE_CODE);
    if (group.words[2] == 0 && group.words[3] == 0) {
        GTEST_SKIP() << "the local time of this time zone cannot be carried: every CT code is zero";
    }
    EXPECT_EQ((announcedMinuteOf(group) - minuteEdge).count(), 0);
}

namespace {
    struct ClockStepTestCase {
        std::string_view name;
        std::chrono::days step{};
        std::chrono::milliseconds endBehindTheEdge{};
        bool expectedClockTime{};
    };

    /**
     * @brief Render a ClockStepTestCase as its name, the step, the end of the first group behind it and whether that
     *        group is a clock-time group, for gtest listings and failure messages.
     */
    void PrintTo(const ClockStepTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {step=" << testCase.step.count()
            << " d, endBehindTheEdge=" << testCase.endBehindTheEdge.count()
            << " ms, expectedClockTime=" << testCase.expectedClockTime << "}";
    }

    /**
     * @brief Steps of the system clock by a day and a stall of the input across one minute edge, with the end of the
     *        first group behind them.
     *
     * The group before them ends a second before a minute edge. A group that ends 20 s or 40 s into a minute, or
     * 110 ms behind its edge, follows a step or a stall that carried the clock past the edge; one that ends 50 ms
     * behind the edge is the group of the edge (3.1.5.6 note 4: within 0.1 s).
     */
    std::vector<ClockStepTestCase> makeClockStepTestCases() {
        return {
            ClockStepTestCase{.name              = "StalledTwentySecondsLate",
                              .step              = std::chrono::days{0},
                              .endBehindTheEdge  = std::chrono::milliseconds{20'000},
                              .expectedClockTime = false},
            ClockStepTestCase{.name              = "ForwardTwentySecondsLate",
                              .step              = std::chrono::days{1},
                              .endBehindTheEdge  = std::chrono::milliseconds{20'000},
                              .expectedClockTime = false},
            ClockStepTestCase{.name              = "BackFortySecondsLate",
                              .step              = std::chrono::days{-1},
                              .endBehindTheEdge  = std::chrono::milliseconds{40'000},
                              .expectedClockTime = false},
            ClockStepTestCase{.name              = "ForwardHundredTenMillisecondsLate",
                              .step              = std::chrono::days{1},
                              .endBehindTheEdge  = std::chrono::milliseconds{110},
                              .expectedClockTime = false},
            ClockStepTestCase{.name              = "ForwardFiftyMillisecondsLate",
                              .step              = std::chrono::days{1},
                              .endBehindTheEdge  = std::chrono::milliseconds{50},
                              .expectedClockTime = true},
        };
    }
}  // namespace

class RdsEncoderClockStepTest : public ::testing::TestWithParam<ClockStepTestCase> {};

/**
 * @brief Behind a step of the system clock or a stall of the input a minute is announced only by a group that ends
 *        within 0.1 s behind its edge (3.1.5.6 note 4), and the next minute edge has its clock-time group.
 *
 * The encoder starts a group at the system clock plus the transmission delay, so a delay set a day ahead or back
 * stands for a step of the clock, and one that moves the group from before a minute edge to 20 s behind it for a
 * stalled input. A group that ends seconds into a minute would announce the start of that minute (note 3) and set
 * the clocks of receivers behind by as much. The group after it is moved to end at the next minute edge, which it
 * announces.
 *
 * Where the local time of the time zone cannot be carried, every CT code is zero and the announced minute is not
 * checked.
 */
TEST_P(RdsEncoderClockStepTest, AnnouncesAMinuteOnlyByTheGroupAtItsEdge) {
    const auto& testCase{GetParam()};
    std::array<int, RDS_BITS_PER_GROUP> bits{};
    RdsEncoder rdsEncoder;
    const auto now{std::chrono::system_clock::now()};
    const auto minuteEdge{std::chrono::ceil<std::chrono::minutes>(now) + testCase.step};
    rdsEncoder.setTransmissionDelay(minuteEdge - testCase.step - std::chrono::seconds{1} - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);

    rdsEncoder.setTransmissionDelay(minuteEdge + testCase.endBehindTheEdge - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);
    const rds_receiver::Group groupBehindTheStep{rds_receiver::groupOf(bits)};
    rdsEncoder.setTransmissionDelay(minuteEdge + std::chrono::minutes{1} - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);
    const rds_receiver::Group groupOfTheNextEdge{rds_receiver::groupOf(bits)};

    EXPECT_EQ(groupBehindTheStep.typeCode() == CLOCK_TIME_TYPE_CODE, testCase.expectedClockTime);
    ASSERT_EQ(groupOfTheNextEdge.typeCode(), CLOCK_TIME_TYPE_CODE);
    if (groupOfTheNextEdge.words[2] == 0 && groupOfTheNextEdge.words[3] == 0) {
        GTEST_SKIP() << "the local time of this time zone cannot be carried: every CT code is zero";
    }
    EXPECT_EQ((announcedMinuteOf(groupOfTheNextEdge) - minuteEdge).count(), 1);
}

INSTANTIATE_TEST_SUITE_P(Landings, RdsEncoderClockStepTest, ::testing::ValuesIn(makeClockStepTestCases()),
                         [](const ::testing::TestParamInfo<ClockStepTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A minute edge that a step of the system clock back brings round again is announced again.
 *
 * The group that ends at an edge a day ahead announces its minute. A step back to 10 s before that edge lands 50 s
 * into the minute before, which no group announces; the group that then ends at the edge again announces it again,
 * so a receiver set from the clock before the step is corrected at once. Announcing the minute before right behind
 * the step would set receivers 50 s behind.
 */
TEST(RdsEncoderClockStepBackTest, AnnouncesAnEdgeAgainThatTheClockReachesAgain) {
    std::array<int, RDS_BITS_PER_GROUP> bits{};
    RdsEncoder rdsEncoder;
    rdsEncoder.nextGroupBits(bits);
    const auto now{std::chrono::system_clock::now()};
    const auto minuteEdge{std::chrono::ceil<std::chrono::minutes>(now) + std::chrono::days{1}};

    rdsEncoder.setTransmissionDelay(minuteEdge - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);
    const rds_receiver::Group groupOfTheEdge{rds_receiver::groupOf(bits)};
    rdsEncoder.setTransmissionDelay(minuteEdge - std::chrono::seconds{10} - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);
    const rds_receiver::Group groupBehindTheStep{rds_receiver::groupOf(bits)};
    rdsEncoder.setTransmissionDelay(minuteEdge - GROUP_DURATION - now);
    rdsEncoder.nextGroupBits(bits);
    const rds_receiver::Group groupOfTheEdgeAgain{rds_receiver::groupOf(bits)};

    EXPECT_EQ(groupOfTheEdge.typeCode(), CLOCK_TIME_TYPE_CODE);
    EXPECT_NE(groupBehindTheStep.typeCode(), CLOCK_TIME_TYPE_CODE);
    EXPECT_EQ(groupOfTheEdgeAgain.typeCode(), CLOCK_TIME_TYPE_CODE);
}
