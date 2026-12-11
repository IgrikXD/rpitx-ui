/**
 * @file test_baudot_encoder.cpp
 * @brief Unit tests for the encoding of text into the Baudot code (ITA2): the code table against Table 1 of
 *        Recommendation ITU-T S.1 and the shift codes and the framing of a message.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "baudot_encoder.h"

namespace {
    using pirtty::BaudotCase;
    using pirtty::charToBaudot;
    using pirtty::encodeMessage;

    /**
     * @brief Code of a combination of Table 1/S.1, given as its units 1 - 5 the way the table prints them: Z for
     *        the stop polarity (binary 1), A for the start polarity (binary 0).
     *
     * Unit 1, the one transmitted first, is bit 0 of the code.
     */
    constexpr uint8_t codeOf(std::string_view units) noexcept {
        uint8_t code{0};
        for (std::size_t unit{0}; unit < units.size(); ++unit) {
            if (units[unit] == 'Z') {
                code = static_cast<uint8_t>(code | (1U << unit));
            }
        }
        return code;
    }

    struct BaudotCodeTestCase {
        std::string_view name;
        char character{};
        std::string_view units;  ///< Units 1 - 5 of the combination in Table 1/S.1.
    };

    /**
     * @brief Render a BaudotCodeTestCase as its name and the units of its combination for gtest listings and
     *        failure messages.
     */
    void PrintTo(const BaudotCodeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {units=" << testCase.units << "}";
    }

    /**
     * @brief The letter case of combinations No. 1 - 26 of Table 1/S.1.
     */
    std::vector<BaudotCodeTestCase> makeLetterTestCases() {
        return {
            BaudotCodeTestCase{.name = "A", .character = 'A', .units = "ZZAAA"},
            BaudotCodeTestCase{.name = "B", .character = 'B', .units = "ZAAZZ"},
            BaudotCodeTestCase{.name = "C", .character = 'C', .units = "AZZZA"},
            BaudotCodeTestCase{.name = "D", .character = 'D', .units = "ZAAZA"},
            BaudotCodeTestCase{.name = "E", .character = 'E', .units = "ZAAAA"},
            BaudotCodeTestCase{.name = "F", .character = 'F', .units = "ZAZZA"},
            BaudotCodeTestCase{.name = "G", .character = 'G', .units = "AZAZZ"},
            BaudotCodeTestCase{.name = "H", .character = 'H', .units = "AAZAZ"},
            BaudotCodeTestCase{.name = "I", .character = 'I', .units = "AZZAA"},
            BaudotCodeTestCase{.name = "J", .character = 'J', .units = "ZZAZA"},
            BaudotCodeTestCase{.name = "K", .character = 'K', .units = "ZZZZA"},
            BaudotCodeTestCase{.name = "L", .character = 'L', .units = "AZAAZ"},
            BaudotCodeTestCase{.name = "M", .character = 'M', .units = "AAZZZ"},
            BaudotCodeTestCase{.name = "N", .character = 'N', .units = "AAZZA"},
            BaudotCodeTestCase{.name = "O", .character = 'O', .units = "AAAZZ"},
            BaudotCodeTestCase{.name = "P", .character = 'P', .units = "AZZAZ"},
            BaudotCodeTestCase{.name = "Q", .character = 'Q', .units = "ZZZAZ"},
            BaudotCodeTestCase{.name = "R", .character = 'R', .units = "AZAZA"},
            BaudotCodeTestCase{.name = "S", .character = 'S', .units = "ZAZAA"},
            BaudotCodeTestCase{.name = "T", .character = 'T', .units = "AAAAZ"},
            BaudotCodeTestCase{.name = "U", .character = 'U', .units = "ZZZAA"},
            BaudotCodeTestCase{.name = "V", .character = 'V', .units = "AZZZZ"},
            BaudotCodeTestCase{.name = "W", .character = 'W', .units = "ZZAAZ"},
            BaudotCodeTestCase{.name = "X", .character = 'X', .units = "ZAZZZ"},
            BaudotCodeTestCase{.name = "Y", .character = 'Y', .units = "ZAZAZ"},
            BaudotCodeTestCase{.name = "Z", .character = 'Z', .units = "ZAAAZ"},
            BaudotCodeTestCase{.name = "LowerCaseQ", .character = 'q', .units = "ZZZAZ"},
        };
    }

    /**
     * @brief The figure case of combinations No. 1 - 26: the assignments of Table 1/S.1, and on the combinations
     *        of D, F, G, H, J, S, V and Z those of the US teleprinters, which amateur RTTY uses.
     */
    std::vector<BaudotCodeTestCase> makeFigureTestCases() {
        return {
            BaudotCodeTestCase{.name = "Hyphen", .character = '-', .units = "ZZAAA"},
            BaudotCodeTestCase{.name = "QuestionMark", .character = '?', .units = "ZAAZZ"},
            BaudotCodeTestCase{.name = "Colon", .character = ':', .units = "AZZZA"},
            BaudotCodeTestCase{.name = "DollarOfTheUsTeleprinters", .character = '$', .units = "ZAAZA"},
            BaudotCodeTestCase{.name = "Three", .character = '3', .units = "ZAAAA"},
            BaudotCodeTestCase{.name = "ExclamationMarkOfTheUsTeleprinters", .character = '!', .units = "ZAZZA"},
            BaudotCodeTestCase{.name = "AmpersandOfTheUsTeleprinters", .character = '&', .units = "AZAZZ"},
            BaudotCodeTestCase{.name = "NumberSignOfTheUsTeleprinters", .character = '#', .units = "AAZAZ"},
            BaudotCodeTestCase{.name = "Eight", .character = '8', .units = "AZZAA"},
            BaudotCodeTestCase{.name = "ApostropheOfTheUsTeleprinters", .character = '\'', .units = "ZZAZA"},
            BaudotCodeTestCase{.name = "OpeningParenthesis", .character = '(', .units = "ZZZZA"},
            BaudotCodeTestCase{.name = "ClosingParenthesis", .character = ')', .units = "AZAAZ"},
            BaudotCodeTestCase{.name = "FullStop", .character = '.', .units = "AAZZZ"},
            BaudotCodeTestCase{.name = "Comma", .character = ',', .units = "AAZZA"},
            BaudotCodeTestCase{.name = "Nine", .character = '9', .units = "AAAZZ"},
            BaudotCodeTestCase{.name = "Zero", .character = '0', .units = "AZZAZ"},
            BaudotCodeTestCase{.name = "One", .character = '1', .units = "ZZZAZ"},
            BaudotCodeTestCase{.name = "Four", .character = '4', .units = "AZAZA"},
            BaudotCodeTestCase{.name = "BellOfTheUsTeleprinters", .character = '\a', .units = "ZAZAA"},
            BaudotCodeTestCase{.name = "Five", .character = '5', .units = "AAAAZ"},
            BaudotCodeTestCase{.name = "Seven", .character = '7', .units = "ZZZAA"},
            BaudotCodeTestCase{.name = "SemicolonOfTheUsTeleprinters", .character = ';', .units = "AZZZZ"},
            BaudotCodeTestCase{.name = "Two", .character = '2', .units = "ZZAAZ"},
            BaudotCodeTestCase{.name = "Slash", .character = '/', .units = "ZAZZZ"},
            BaudotCodeTestCase{.name = "Six", .character = '6', .units = "ZAZAZ"},
            BaudotCodeTestCase{.name = "QuotationMarkOfTheUsTeleprinters", .character = '"', .units = "ZAAAZ"},
        };
    }

    /**
     * @brief Combinations No. 27, 28 and 31 of Table 1/S.1, which print the same in either case.
     */
    std::vector<BaudotCodeTestCase> makeCaseIndependentTestCases() {
        return {
            BaudotCodeTestCase{.name = "CarriageReturn", .character = '\r', .units = "AAAZA"},
            BaudotCodeTestCase{.name = "LineFeed", .character = '\n', .units = "AZAAA"},
            BaudotCodeTestCase{.name = "Space", .character = ' ', .units = "AAZAA"},
        };
    }
}  // namespace

class BaudotLetterTest : public ::testing::TestWithParam<BaudotCodeTestCase> {};

/**
 * @brief A letter, in either case of the Latin alphabet, has the code of its combination and prints in letter case.
 */
TEST_P(BaudotLetterTest, HasTheCodeOfItsCombinationInLetterCase) {
    const auto& testCase{GetParam()};

    const auto baudotCharacter{charToBaudot(testCase.character)};

    ASSERT_TRUE(baudotCharacter.has_value());
    EXPECT_EQ(baudotCharacter.value().code, codeOf(testCase.units));
    EXPECT_EQ(baudotCharacter.value().letterCase, BaudotCase::Letters);
}

INSTANTIATE_TEST_SUITE_P(TableOneOfS1, BaudotLetterTest, ::testing::ValuesIn(makeLetterTestCases()),
                         [](const ::testing::TestParamInfo<BaudotCodeTestCase>& info) {
                             return std::string{info.param.name};
                         });

class BaudotFigureTest : public ::testing::TestWithParam<BaudotCodeTestCase> {};

/**
 * @brief A digit or a punctuation mark has the code of its combination and prints in figure case.
 */
TEST_P(BaudotFigureTest, HasTheCodeOfItsCombinationInFigureCase) {
    const auto& testCase{GetParam()};

    const auto baudotCharacter{charToBaudot(testCase.character)};

    ASSERT_TRUE(baudotCharacter.has_value());
    EXPECT_EQ(baudotCharacter.value().code, codeOf(testCase.units));
    EXPECT_EQ(baudotCharacter.value().letterCase, BaudotCase::Figures);
}

INSTANTIATE_TEST_SUITE_P(TableOneOfS1, BaudotFigureTest, ::testing::ValuesIn(makeFigureTestCases()),
                         [](const ::testing::TestParamInfo<BaudotCodeTestCase>& info) {
                             return std::string{info.param.name};
                         });

class BaudotCaseIndependentTest : public ::testing::TestWithParam<BaudotCodeTestCase> {};

/**
 * @brief The carriage return, the line feed and the space have the code of their combination and need no shift.
 */
TEST_P(BaudotCaseIndependentTest, HasTheCodeOfItsCombinationInBothCases) {
    const auto& testCase{GetParam()};

    const auto baudotCharacter{charToBaudot(testCase.character)};

    ASSERT_TRUE(baudotCharacter.has_value());
    EXPECT_EQ(baudotCharacter.value().code, codeOf(testCase.units));
    EXPECT_EQ(baudotCharacter.value().letterCase, BaudotCase::Both);
}

INSTANTIATE_TEST_SUITE_P(TableOneOfS1, BaudotCaseIndependentTest, ::testing::ValuesIn(makeCaseIndependentTestCases()),
                         [](const ::testing::TestParamInfo<BaudotCodeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct MissingCharacterTestCase {
        std::string_view name;
        char character{};
    };

    /**
     * @brief Render a MissingCharacterTestCase as its name and the code of its character for gtest listings and
     *        failure messages.
     */
    void PrintTo(const MissingCharacterTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {character=" << static_cast<int>(static_cast<unsigned char>(testCase.character))
            << "}";
    }

    /**
     * @brief Characters the alphabet of the US teleprinters does not have: the + and = that Table 1/S.1 puts where
     *        the US teleprinters have " and ;, other printable characters, a control character and a byte beyond
     *        ASCII.
     */
    std::vector<MissingCharacterTestCase> makeMissingCharacterTestCases() {
        return {
            MissingCharacterTestCase{.name = "PlusOfTableOne", .character = '+'},
            MissingCharacterTestCase{.name = "EqualsSignOfTableOne", .character = '='},
            MissingCharacterTestCase{.name = "Asterisk", .character = '*'},
            MissingCharacterTestCase{.name = "CommercialAt", .character = '@'},
            MissingCharacterTestCase{.name = "Underscore", .character = '_'},
            MissingCharacterTestCase{.name = "HorizontalTab", .character = '\t'},
            MissingCharacterTestCase{.name = "NonAsciiByte", .character = '\xC3'},
        };
    }
}  // namespace

class BaudotMissingCharacterTest : public ::testing::TestWithParam<MissingCharacterTestCase> {};

/**
 * @brief A character the alphabet does not have has no code.
 */
TEST_P(BaudotMissingCharacterTest, HasNoCode) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(charToBaudot(testCase.character), std::nullopt);
}

INSTANTIATE_TEST_SUITE_P(OutsideTheAlphabet, BaudotMissingCharacterTest,
                         ::testing::ValuesIn(makeMissingCharacterTestCases()),
                         [](const ::testing::TestParamInfo<MissingCharacterTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Combination No. 29 of Table 1/S.1, the letter-shift.
     */
    constexpr uint8_t LETTER_SHIFT{codeOf("ZZZZZ")};

    /**
     * @brief Combination No. 30 of Table 1/S.1, the figure-shift.
     */
    constexpr uint8_t FIGURE_SHIFT{codeOf("ZZAZZ")};

    /**
     * @brief Combination No. 27 of Table 1/S.1, the carriage return.
     */
    constexpr uint8_t CARRIAGE_RETURN{codeOf("AAAZA")};

    /**
     * @brief Combination No. 28 of Table 1/S.1, the line feed.
     */
    constexpr uint8_t LINE_FEED{codeOf("AZAAA")};

    /**
     * @brief Combination No. 31 of Table 1/S.1, the space.
     */
    constexpr uint8_t SPACE{codeOf("AAZAA")};

    /**
     * @brief Combination No. 1 of Table 1/S.1: A in letter case.
     */
    constexpr uint8_t LETTER_A{codeOf("ZZAAA")};

    /**
     * @brief Combination No. 2 of Table 1/S.1: B in letter case.
     */
    constexpr uint8_t LETTER_B{codeOf("ZAAZZ")};

    /**
     * @brief Combination No. 17 of Table 1/S.1: 1 in figure case.
     */
    constexpr uint8_t FIGURE_ONE{codeOf("ZZZAZ")};

    /**
     * @brief Combination No. 23 of Table 1/S.1: 2 in figure case.
     */
    constexpr uint8_t FIGURE_TWO{codeOf("ZZAAZ")};

    struct EncodedMessageTestCase {
        std::string_view name;
        std::string_view message;
        std::vector<uint8_t> expectedCodes;
    };

    /**
     * @brief Render an EncodedMessageTestCase as its name and its message for gtest listings and failure messages.
     */
    void PrintTo(const EncodedMessageTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\"}";
    }

    /**
     * @brief Messages that need no shift, one shift, a shift back and a shift repeated behind a space.
     *
     * Every transmission opens with two letter-shifts, a carriage return and a line feed and ends with a
     * carriage return and a line feed.
     */
    std::vector<EncodedMessageTestCase> makeEncodedMessageTestCases() {
        return {
            EncodedMessageTestCase{
                .name          = "EmptyMessage",
                .message       = "",
                .expectedCodes = {LETTER_SHIFT, LETTER_SHIFT, CARRIAGE_RETURN, LINE_FEED, CARRIAGE_RETURN, LINE_FEED}},
            EncodedMessageTestCase{.name          = "LettersNeedNoShift",
                                   .message       = "AB",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     LETTER_A,
                                                     LETTER_B,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "LowerCaseLettersAreSentAsUpperCase",
                                   .message       = "ab",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     LETTER_A,
                                                     LETTER_B,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "FiguresShareOneFigureShift",
                                   .message       = "A12",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     LETTER_A,
                                                     FIGURE_SHIFT,
                                                     FIGURE_ONE,
                                                     FIGURE_TWO,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "LetterBehindAFigureNeedsALetterShift",
                                   .message       = "1A",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     FIGURE_SHIFT,
                                                     FIGURE_ONE,
                                                     LETTER_SHIFT,
                                                     LETTER_A,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "SpaceInLetterCaseNeedsNoShift",
                                   .message       = "A B",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     LETTER_A,
                                                     SPACE,
                                                     LETTER_B,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "FigureBehindASpaceInFigureCaseRepeatsTheFigureShift",
                                   .message       = "1 2",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     FIGURE_SHIFT,
                                                     FIGURE_ONE,
                                                     SPACE,
                                                     FIGURE_SHIFT,
                                                     FIGURE_TWO,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "LetterBehindASpaceInFigureCaseNeedsALetterShift",
                                   .message       = "1 A",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     FIGURE_SHIFT,
                                                     FIGURE_ONE,
                                                     SPACE,
                                                     LETTER_SHIFT,
                                                     LETTER_A,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
            EncodedMessageTestCase{.name          = "CharacterOutsideTheAlphabetIsSkipped",
                                   .message       = "A*B",
                                   .expectedCodes = {LETTER_SHIFT,
                                                     LETTER_SHIFT,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED,
                                                     LETTER_A,
                                                     LETTER_B,
                                                     CARRIAGE_RETURN,
                                                     LINE_FEED}},
        };
    }
}  // namespace

class BaudotEncodedMessageTest : public ::testing::TestWithParam<EncodedMessageTestCase> {};

/**
 * @brief A message is sent on a line of its own behind two letter-shifts, with a shift code wherever the receiver
 *        may be in the other case.
 *
 * Recommendation ITU-T S.1 (4.4) has a transmission begin with a shift, and a combination prints in the case of
 * the last shift received. A receiver that unshifts on space is back in letter case behind a space and one that
 * does not is still in figure case, so a letter or a figure behind a space in figure case gets its shift again.
 */
TEST_P(BaudotEncodedMessageTest, FramesTheMessageAndShiftsTheCase) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(encodeMessage(testCase.message), testCase.expectedCodes);
}

INSTANTIATE_TEST_SUITE_P(Messages, BaudotEncodedMessageTest, ::testing::ValuesIn(makeEncodedMessageTestCases()),
                         [](const ::testing::TestParamInfo<EncodedMessageTestCase>& info) {
                             return std::string{info.param.name};
                         });
