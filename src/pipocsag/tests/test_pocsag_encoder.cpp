/**
 * @file test_pocsag_encoder.cpp
 * @brief Unit tests for the encoding of a pager call against Recommendation ITU-R M.584-2, Annex 1 (Radio-paging
 *        code No. 1): the preamble, the batches, the codewords and the two message formats.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "pocsag_encoder.h"

namespace {
    using pipocsag::encodeTransmission;
    using pipocsag::Function;
    using pipocsag::isEncodable;
    using pipocsag::isPagerAddress;
    using pipocsag::MessageType;

    /**
     * @brief Word of the preamble: the reversals 1010... of 1.1 of the Recommendation.
     */
    constexpr uint32_t PREAMBLE_WORD{0xAAAAAAAA};

    /**
     * @brief Number of words of the preamble: the 576 bits of 1.1 of the Recommendation.
     */
    constexpr std::size_t PREAMBLE_WORDS{576 / 32};

    /**
     * @brief Synchronization codeword, Table 1 of the Recommendation.
     */
    constexpr uint32_t SYNC_CODEWORD{0b0111'1100'1101'0010'0001'0101'1101'1000};

    /**
     * @brief Idle codeword, Table 2 of the Recommendation with its bit 10 a 0.
     *
     * The table prints bit 10 as a 1; those 32 bits are not divisible by the generating polynomial, so they
     * are not the "valid address codeword" that 1.3.4 calls the idle codeword. With bit 10 a 0 they are.
     */
    constexpr uint32_t IDLE_CODEWORD{0b0111'1010'1000'1001'1100'0001'1001'0111};

    /**
     * @brief Number of words of a batch: the synchronization codeword and 8 frames of 2 codewords (1.2).
     */
    constexpr std::size_t BATCH_WORDS{17};

    /**
     * @brief Generating polynomial of 1.4 of the Recommendation: x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1.
     */
    constexpr uint32_t GENERATING_POLYNOMIAL{0b111'0110'1001};

    /**
     * @brief Whether word is a codeword of 1.4 of the Recommendation: its first 31 bits are divisible modulo 2
     *        by the generating polynomial and its 32 bits have even parity.
     */
    constexpr bool isCodeword(uint32_t word) noexcept {
        uint32_t remainder{word >> 1};
        for (int bit{30}; bit >= 10; --bit) {
            if (((remainder >> bit) & 1U) != 0) {
                remainder ^= GENERATING_POLYNOMIAL << (bit - 10);
            }
        }
        return remainder == 0 && std::popcount(word) % 2 == 0;
    }
    static_assert(isCodeword(SYNC_CODEWORD) && isCodeword(IDLE_CODEWORD),
                  "the two fixed codewords are codewords of the code");
    static_assert(isCodeword(0b0111'1010'1100'1001'1100'0001'1001'0111) == false,
                  "Table 2 as printed, with its bit 10 a 1, is not a codeword");

    /**
     * @brief The 21 information bits of a codeword: the flag bit (bit 1) and bits 2 - 21 behind it.
     */
    constexpr uint32_t informationBits(uint32_t codeword) noexcept {
        return codeword >> 11;
    }

    /**
     * @brief Words of a transmission behind its preamble: the batches.
     */
    std::span<const uint32_t> batchesOf(const std::vector<uint32_t>& words) {
        return std::span{words}.subspan(PREAMBLE_WORDS);
    }

    /**
     * @brief Codewords of the batches of a transmission in the order sent, the synchronization codewords left out.
     */
    std::vector<uint32_t> codewordsOf(const std::vector<uint32_t>& words) {
        const auto batches{batchesOf(words)};
        std::vector<uint32_t> codewords;
        for (std::size_t index{0}; index < batches.size(); ++index) {
            if (index % BATCH_WORDS != 0) {
                codewords.push_back(batches[index]);
            }
        }
        return codewords;
    }

    /**
     * @brief Address in frame 0 that the address tests are built on.
     */
    constexpr uint32_t FRAME_ZERO_ADDRESS{1'000'000};
}  // namespace

/**
 * @brief A transmission starts with 576 bits of reversals, followed by the synchronization codeword.
 */
TEST(PocsagTransmissionTest, StartsWithThePreambleAndTheSynchronizationCodeword) {
    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS, Function::A, MessageType::ToneOnly, "")};

    ASSERT_GT(words.size(), PREAMBLE_WORDS);
    EXPECT_TRUE(std::all_of(words.begin(),
                            words.begin() + static_cast<std::ptrdiff_t>(PREAMBLE_WORDS),
                            [](uint32_t word) { return word == PREAMBLE_WORD; }));
    EXPECT_EQ(words[PREAMBLE_WORDS], SYNC_CODEWORD);
}

/**
 * @brief A message longer than a batch goes on behind the synchronization codeword of the next batch.
 *
 * Frame 7 leaves one codeword of the first batch behind the address codeword, and 40 characters of 7 bits fill
 * 14 message codewords: one closes the first batch and thirteen follow the second synchronization codeword,
 * with idle codewords behind them. 1.2 of the Recommendation: "the synchronization codeword must not be
 * displaced by message codewords". A message codeword has its flag bit, the first information bit, set.
 */
TEST(PocsagTransmissionTest, KeepsTheSynchronizationCodewordAtTheStartOfEveryBatch) {
    constexpr uint32_t frameSevenAddress{FRAME_ZERO_ADDRESS + 7};
    const std::string message(40, 'A');

    const auto words{encodeTransmission(frameSevenAddress, Function::D, MessageType::Alphanumeric, message)};
    const auto batches{batchesOf(words)};

    ASSERT_EQ(batches.size(), 2 * BATCH_WORDS);
    EXPECT_EQ(batches[0], SYNC_CODEWORD);
    EXPECT_EQ(batches[BATCH_WORDS], SYNC_CODEWORD);
    EXPECT_EQ(std::ranges::count(batches, SYNC_CODEWORD), 2);
    const auto codewords{codewordsOf(words)};
    EXPECT_TRUE(std::all_of(codewords.begin() + 15, codewords.begin() + 29, [](uint32_t codeword) {
        return informationBits(codeword) >> 20U == 1U;
    }));
    EXPECT_TRUE(std::all_of(
        codewords.begin() + 29, codewords.end(), [](uint32_t codeword) { return codeword == IDLE_CODEWORD; }));
}

/**
 * @brief Every codeword of a transmission is divisible by the generating polynomial and has even parity.
 *
 * The call holds an address codeword, message codewords of varied content and idle codewords.
 */
TEST(PocsagTransmissionTest, SendsOnlyCodewordsOfTheCode) {
    const std::string message{"The quick brown fox jumps over the lazy dog"};

    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS + 3, Function::D, MessageType::Alphanumeric, message)};

    EXPECT_TRUE(std::ranges::all_of(batchesOf(words), isCodeword));
}

/**
 * @brief The message ends with an idle codeword, and idle codewords complete the batch.
 *
 * 1.2 of the Recommendation: "Message termination is indicated by the next address codeword or idle codeword",
 * "wherever there is no meaningful codeword to be transmitted, an idle codeword is transmitted" and "The last
 * codeword in any transmission should be an idle codeword". "A" takes one message codeword behind the address
 * codeword of frame 0.
 */
TEST(PocsagTransmissionTest, EndsTheMessageAndCompletesTheBatchWithIdleCodewords) {
    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS, Function::D, MessageType::Alphanumeric, "A")};
    const auto codewords{codewordsOf(words)};

    ASSERT_EQ(codewords.size(), 16U);
    EXPECT_TRUE(std::all_of(
        codewords.begin() + 2, codewords.end(), [](uint32_t codeword) { return codeword == IDLE_CODEWORD; }));
}

/**
 * @brief A call whose ending idle codeword is the last codeword of a batch is not followed by a batch of idle
 *        codewords.
 *
 * In frame 7 the address codeword is the fifteenth codeword of the batch and the idle codeword that ends a
 * tone-only call the sixteenth.
 */
TEST(PocsagTransmissionTest, AddsNoBatchBehindACallThatFillsItsBatch) {
    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS + 7, Function::A, MessageType::ToneOnly, "")};

    EXPECT_EQ(words.size(), PREAMBLE_WORDS + BATCH_WORDS);
}

/**
 * @brief A message whose last codeword is the last one of a batch is ended in a batch of its own.
 *
 * In frame 7 the address codeword is the fifteenth codeword of the batch and the message codeword of "A" the
 * sixteenth. The idle codeword that ends the message follows the synchronization codeword of a second batch,
 * which idle codewords complete.
 */
TEST(PocsagTransmissionTest, EndsAMessageThatFillsItsBatchInTheNextBatch) {
    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS + 7, Function::D, MessageType::Alphanumeric, "A")};

    ASSERT_EQ(words.size(), PREAMBLE_WORDS + (2 * BATCH_WORDS));
    const auto secondBatch{batchesOf(words).subspan(BATCH_WORDS)};
    EXPECT_EQ(secondBatch.front(), SYNC_CODEWORD);
    EXPECT_TRUE(std::ranges::all_of(secondBatch.subspan(1), [](uint32_t word) { return word == IDLE_CODEWORD; }));
}

namespace {
    struct FrameTestCase {
        std::string_view name;
        uint32_t address{};
        std::size_t expectedCodewordIndex{};
    };

    /**
     * @brief Render a FrameTestCase as its name, the address and the expected place of the address codeword for
     *        gtest listings and failure messages.
     */
    void PrintTo(const FrameTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {address=" << testCase.address
            << ", expectedCodewordIndex=" << testCase.expectedCodewordIndex << "}";
    }

    /**
     * @brief An address of every frame: the 3 least significant bits of the address number the frame, and
     *        frame n starts with codeword 2n of the batch.
     */
    std::vector<FrameTestCase> makeFrameTestCases() {
        return {
            FrameTestCase{.name = "Frame0", .address = FRAME_ZERO_ADDRESS, .expectedCodewordIndex = 0},
            FrameTestCase{.name = "Frame1", .address = FRAME_ZERO_ADDRESS + 1, .expectedCodewordIndex = 2},
            FrameTestCase{.name = "Frame2", .address = FRAME_ZERO_ADDRESS + 2, .expectedCodewordIndex = 4},
            FrameTestCase{.name = "Frame3", .address = FRAME_ZERO_ADDRESS + 3, .expectedCodewordIndex = 6},
            FrameTestCase{.name = "Frame4", .address = FRAME_ZERO_ADDRESS + 4, .expectedCodewordIndex = 8},
            FrameTestCase{.name = "Frame5", .address = FRAME_ZERO_ADDRESS + 5, .expectedCodewordIndex = 10},
            FrameTestCase{.name = "Frame6", .address = FRAME_ZERO_ADDRESS + 6, .expectedCodewordIndex = 12},
            FrameTestCase{.name = "Frame7", .address = FRAME_ZERO_ADDRESS + 7, .expectedCodewordIndex = 14},
        };
    }
}  // namespace

class PocsagFrameTest : public ::testing::TestWithParam<FrameTestCase> {};

/**
 * @brief The address codeword is sent at the start of the frame of the pager, behind idle codewords, and
 *        carries the 18 most significant bits of the address.
 *
 * 1.2 of the Recommendation: "each pager's address codewords must be transmitted only in the allocated frame".
 * All eight addresses share their 18 most significant bits, 125 000, which stand in bits 2 - 19 of the address
 * codeword in front of the function bits, here 00.
 */
TEST_P(PocsagFrameTest, SendsTheAddressCodewordInTheFrameOfThePager) {
    const auto& testCase{GetParam()};
    constexpr uint32_t expectedInformationBits{125'000U << 2U};
    const auto frameStart{static_cast<std::ptrdiff_t>(testCase.expectedCodewordIndex)};

    const auto words{encodeTransmission(testCase.address, Function::A, MessageType::ToneOnly, "")};
    const auto codewords{codewordsOf(words)};

    ASSERT_GT(codewords.size(), testCase.expectedCodewordIndex);
    EXPECT_TRUE(std::all_of(codewords.begin(), codewords.begin() + frameStart, [](uint32_t codeword) {
        return codeword == IDLE_CODEWORD;
    }));
    EXPECT_EQ(informationBits(codewords[testCase.expectedCodewordIndex]), expectedInformationBits);
}

INSTANTIATE_TEST_SUITE_P(Frames, PocsagFrameTest, ::testing::ValuesIn(makeFrameTestCases()),
                         [](const ::testing::TestParamInfo<FrameTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FunctionTestCase {
        std::string_view name;
        Function function{};
        uint32_t expectedFunctionBits{};
    };

    /**
     * @brief Render a FunctionTestCase as its name and the expected function bits for gtest listings and failure
     *        messages.
     */
    void PrintTo(const FunctionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedFunctionBits=" << testCase.expectedFunctionBits << "}";
    }

    /**
     * @brief The four addresses of a pager: function bits 00, 01, 10 and 11.
     */
    std::vector<FunctionTestCase> makeFunctionTestCases() {
        return {
            FunctionTestCase{.name = "A", .function = Function::A, .expectedFunctionBits = 0b00},
            FunctionTestCase{.name = "B", .function = Function::B, .expectedFunctionBits = 0b01},
            FunctionTestCase{.name = "C", .function = Function::C, .expectedFunctionBits = 0b10},
            FunctionTestCase{.name = "D", .function = Function::D, .expectedFunctionBits = 0b11},
        };
    }
}  // namespace

class PocsagFunctionTest : public ::testing::TestWithParam<FunctionTestCase> {};

/**
 * @brief Bits 20 and 21 of the address codeword are the function bits; its flag bit is a 0.
 */
TEST_P(PocsagFunctionTest, PutsTheFunctionBitsBehindTheAddressBits) {
    const auto& testCase{GetParam()};
    constexpr uint32_t flagBit{1U << 20U};

    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS, testCase.function, MessageType::ToneOnly, "")};
    const uint32_t addressCodeword{codewordsOf(words).front()};

    EXPECT_EQ(informationBits(addressCodeword) & 0b11U, testCase.expectedFunctionBits);
    EXPECT_EQ(informationBits(addressCodeword) & flagBit, 0U);
}

INSTANTIATE_TEST_SUITE_P(Functions, PocsagFunctionTest, ::testing::ValuesIn(makeFunctionTestCases()),
                         [](const ::testing::TestParamInfo<FunctionTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct MessageTestCase {
        std::string_view name;
        MessageType type{};
        std::string_view message;
        std::vector<uint32_t> expectedInformationBits;  ///< Flag bit and message bits of every message codeword.
    };

    /**
     * @brief Render a MessageTestCase as its name and its message for gtest listings and failure messages.
     */
    void PrintTo(const MessageTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {message=\"" << testCase.message << "\"}";
    }

    /**
     * @brief Messages of the numeric-only format (2.1 and Table 3 of the Recommendation).
     *
     * A character has 4 bits, sent from bit No. 1 on, five characters fill a codeword and space characters
     * (1100) fill the rest of the last one. Behind the flag bit, 1, "123" is 1000 0100 1100 0011 0011.
     */
    std::vector<MessageTestCase> makeNumericMessageTestCases() {
        return {
            MessageTestCase{.name                    = "ThreeDigitsFilledWithSpaces",
                            .type                    = MessageType::Numeric,
                            .message                 = "123",
                            .expectedInformationBits = {0b1'1000'0100'1100'0011'0011}},
            MessageTestCase{.name                    = "FiveDigitsFillACodeword",
                            .type                    = MessageType::Numeric,
                            .message                 = "12345",
                            .expectedInformationBits = {0b1'1000'0100'1100'0010'1010}},
            MessageTestCase{.name                    = "SixthDigitOpensASecondCodeword",
                            .type                    = MessageType::Numeric,
                            .message                 = "123456",
                            .expectedInformationBits = {0b1'1000'0100'1100'0010'1010, 0b1'0110'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "Zero",
                            .type                    = MessageType::Numeric,
                            .message                 = "0",
                            .expectedInformationBits = {0b1'0000'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "Nine",
                            .type                    = MessageType::Numeric,
                            .message                 = "9",
                            .expectedInformationBits = {0b1'1001'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "UrgencyIndicator",
                            .type                    = MessageType::Numeric,
                            .message                 = "U",
                            .expectedInformationBits = {0b1'1101'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "Space",
                            .type                    = MessageType::Numeric,
                            .message                 = " ",
                            .expectedInformationBits = {0b1'0011'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "Hyphen",
                            .type                    = MessageType::Numeric,
                            .message                 = "-",
                            .expectedInformationBits = {0b1'1011'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "ClosingSquareBracket",
                            .type                    = MessageType::Numeric,
                            .message                 = "]",
                            .expectedInformationBits = {0b1'0111'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "ClosingRoundBracket",
                            .type                    = MessageType::Numeric,
                            .message                 = ")",
                            .expectedInformationBits = {0b1'0111'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "OpeningSquareBracket",
                            .type                    = MessageType::Numeric,
                            .message                 = "[",
                            .expectedInformationBits = {0b1'1111'0011'0011'0011'0011}},
            MessageTestCase{.name                    = "OpeningRoundBracket",
                            .type                    = MessageType::Numeric,
                            .message                 = "(",
                            .expectedInformationBits = {0b1'1111'0011'0011'0011'0011}},
        };
    }

    /**
     * @brief Messages of the alphanumeric format (2.2 of the Recommendation).
     *
     * A character has the 7 bits of the International Alphabet No. 5, sent from bit No. 1 on; the bits fill
     * the 20 message bits of one codeword after another, so that a character may be split, and Null bits fill
     * the rest of the last codeword. "A" is 100 0001, sent as 1000001.
     */
    std::vector<MessageTestCase> makeAlphanumericMessageTestCases() {
        return {
            MessageTestCase{.name                    = "OneCharacterFilledWithNull",
                            .type                    = MessageType::Alphanumeric,
                            .message                 = "A",
                            .expectedInformationBits = {0b1'1000001'0000000'000000}},
            MessageTestCase{.name                    = "TwoCharacters",
                            .type                    = MessageType::Alphanumeric,
                            .message                 = "AB",
                            .expectedInformationBits = {0b1'1000001'0100001'000000}},
            MessageTestCase{.name                    = "ThirdCharacterSplitBetweenTwoCodewords",
                            .type                    = MessageType::Alphanumeric,
                            .message                 = "ABC",
                            .expectedInformationBits = {0b1'1000001'0100001'110000, 0b1'1'0000000'0000000'00000}},
            MessageTestCase{.name                    = "CharacterWithItsSixHighestBitsSet",
                            .type                    = MessageType::Alphanumeric,
                            .message                 = "~",
                            .expectedInformationBits = {0b1'0111111'0000000'000000}},
            MessageTestCase{.name                    = "TwentyCharactersFillSevenCodewordsExactly",
                            .type                    = MessageType::Alphanumeric,
                            .message                 = "AAAAAAAAAAAAAAAAAAAA",
                            .expectedInformationBits = {0b1'1000001'1000001'100000,
                                                        0b1'1'1000001'1000001'10000,
                                                        0b1'01'1000001'1000001'1000,
                                                        0b1'001'1000001'1000001'100,
                                                        0b1'0001'1000001'1000001'10,
                                                        0b1'00001'1000001'1000001'1,
                                                        0b1'000001'1000001'1000001}},
        };
    }
}  // namespace

class PocsagMessageTest : public ::testing::TestWithParam<MessageTestCase> {};

/**
 * @brief The message codewords follow the address codeword directly and carry the characters of the message in
 *        the bit order and with the filling of its format, each behind a flag bit of 1.
 */
TEST_P(PocsagMessageTest, PacksTheCharactersIntoMessageCodewords) {
    const auto& testCase{GetParam()};

    const auto words{encodeTransmission(FRAME_ZERO_ADDRESS, Function::A, testCase.type, testCase.message)};
    const auto codewords{codewordsOf(words)};

    const std::size_t messageCodewords{testCase.expectedInformationBits.size()};
    ASSERT_GT(codewords.size(), messageCodewords + 1);
    std::vector<uint32_t> messageInformationBits(messageCodewords);
    std::ranges::transform(
        std::span{codewords}.subspan(1, messageCodewords), messageInformationBits.begin(), informationBits);
    EXPECT_EQ(messageInformationBits, testCase.expectedInformationBits);
    EXPECT_EQ(codewords[messageCodewords + 1], IDLE_CODEWORD);
}

INSTANTIATE_TEST_SUITE_P(NumericOnlyFormat, PocsagMessageTest, ::testing::ValuesIn(makeNumericMessageTestCases()),
                         [](const ::testing::TestParamInfo<MessageTestCase>& info) {
                             return std::string{info.param.name};
                         });
INSTANTIATE_TEST_SUITE_P(AlphanumericFormat, PocsagMessageTest, ::testing::ValuesIn(makeAlphanumericMessageTestCases()),
                         [](const ::testing::TestParamInfo<MessageTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct PagerAddressTestCase {
        std::string_view name;
        uint32_t address{};
        bool expectedPagerAddress{};
    };

    /**
     * @brief Render a PagerAddressTestCase as its name, the address and the expected answer for gtest listings
     *        and failure messages.
     */
    void PrintTo(const PagerAddressTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {address=" << testCase.address
            << ", expectedPagerAddress=" << testCase.expectedPagerAddress << "}";
    }

    /**
     * @brief Both ends of the 21-bit identity of a pager and of the two blocks of eight addresses whose address
     *        codeword is the idle codeword (function A) or the synchronization codeword (function C).
     *
     * Bits 2 - 19 of the idle codeword are 250 958 and those of the synchronization codeword 255 632; times
     * eight, the first addresses of the blocks are 2 007 664 and 2 045 056.
     */
    std::vector<PagerAddressTestCase> makePagerAddressTestCases() {
        return {
            PagerAddressTestCase{.name = "LowestIdentity", .address = 0, .expectedPagerAddress = true},
            PagerAddressTestCase{.name = "HighestIdentity", .address = 2'097'151, .expectedPagerAddress = true},
            PagerAddressTestCase{.name = "BeyondTwentyOneBits", .address = 2'097'152, .expectedPagerAddress = false},
            PagerAddressTestCase{.name = "BelowTheIdleBlock", .address = 2'007'663, .expectedPagerAddress = true},
            PagerAddressTestCase{.name = "FirstOfTheIdleBlock", .address = 2'007'664, .expectedPagerAddress = false},
            PagerAddressTestCase{.name = "LastOfTheIdleBlock", .address = 2'007'671, .expectedPagerAddress = false},
            PagerAddressTestCase{.name = "AboveTheIdleBlock", .address = 2'007'672, .expectedPagerAddress = true},
            PagerAddressTestCase{.name = "BelowTheSyncBlock", .address = 2'045'055, .expectedPagerAddress = true},
            PagerAddressTestCase{.name = "FirstOfTheSyncBlock", .address = 2'045'056, .expectedPagerAddress = false},
            PagerAddressTestCase{.name = "LastOfTheSyncBlock", .address = 2'045'063, .expectedPagerAddress = false},
            PagerAddressTestCase{.name = "AboveTheSyncBlock", .address = 2'045'064, .expectedPagerAddress = true},
        };
    }
}  // namespace

class PocsagPagerAddressTest : public ::testing::TestWithParam<PagerAddressTestCase> {};

/**
 * @brief A pager can have any 21-bit identity but the addresses of the idle and of the synchronization codeword.
 *
 * 1.3.4 of the Recommendation: the idle codeword "must not be allocated to pagers".
 */
TEST_P(PocsagPagerAddressTest, TellsAPagerAddressFromAReservedOne) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(isPagerAddress(testCase.address), testCase.expectedPagerAddress);
}

INSTANTIATE_TEST_SUITE_P(AddressRange, PocsagPagerAddressTest, ::testing::ValuesIn(makePagerAddressTestCases()),
                         [](const ::testing::TestParamInfo<PagerAddressTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct EncodableTestCase {
        std::string_view name;
        MessageType type{};
        std::string_view message;
        bool expectedEncodable{};
    };

    /**
     * @brief Render an EncodableTestCase as its name, its message and the expected answer for gtest listings and
     *        failure messages.
     */
    void PrintTo(const EncodableTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {message=\"" << testCase.message
            << "\", expectedEncodable=" << testCase.expectedEncodable << "}";
    }

    /**
     * @brief Messages inside and outside the character set of each format: the numeric-only set of Table 3 with
     *        the brackets in either shape, the 7-bit International Alphabet No. 5, and no message at all for a
     *        tone-only call.
     */
    std::vector<EncodableTestCase> makeEncodableTestCases() {
        return {
            EncodableTestCase{.name              = "NumericCharacterSet",
                              .type              = MessageType::Numeric,
                              .message           = "0123456789U -[]()",
                              .expectedEncodable = true},
            EncodableTestCase{.name              = "NumericWithALetter",
                              .type              = MessageType::Numeric,
                              .message           = "12A",
                              .expectedEncodable = false},
            EncodableTestCase{.name              = "NumericWithALowerCaseUrgencyIndicator",
                              .type              = MessageType::Numeric,
                              .message           = "u",
                              .expectedEncodable = false},
            EncodableTestCase{.name              = "AlphanumericSevenBitCharacters",
                              .type              = MessageType::Alphanumeric,
                              .message           = "Hello, World! \x7F",
                              .expectedEncodable = true},
            EncodableTestCase{.name              = "AlphanumericWithAnEightBitCharacter",
                              .type              = MessageType::Alphanumeric,
                              .message           = "caf\xE9",
                              .expectedEncodable = false},
            EncodableTestCase{.name              = "ToneOnlyWithoutAMessage",
                              .type              = MessageType::ToneOnly,
                              .message           = "",
                              .expectedEncodable = true},
            EncodableTestCase{.name              = "ToneOnlyWithAMessage",
                              .type              = MessageType::ToneOnly,
                              .message           = "1",
                              .expectedEncodable = false},
        };
    }
}  // namespace

class PocsagEncodableTest : public ::testing::TestWithParam<EncodableTestCase> {};

/**
 * @brief A message is encodable when its format has every one of its characters.
 */
TEST_P(PocsagEncodableTest, TellsWhetherTheFormatHasEveryCharacter) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(isEncodable(testCase.type, testCase.message), testCase.expectedEncodable);
}

INSTANTIATE_TEST_SUITE_P(CharacterSets, PocsagEncodableTest, ::testing::ValuesIn(makeEncodableTestCases()),
                         [](const ::testing::TestParamInfo<EncodableTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief An address no pager can have is refused with std::invalid_argument instead of sent as another codeword.
 */
TEST(PocsagTransmissionTest, RefusesAnAddressNoPagerCanHave) {
    constexpr uint32_t idleCodewordAddress{2'007'664};

    EXPECT_THROW(
        {
            [[maybe_unused]] const auto words{
                encodeTransmission(idleCodewordAddress, Function::A, MessageType::ToneOnly, "")};
        },
        std::invalid_argument);
}

/**
 * @brief A message with a character its format does not have is refused with std::invalid_argument.
 */
TEST(PocsagTransmissionTest, RefusesAMessageOutsideItsFormat) {
    EXPECT_THROW(
        {
            [[maybe_unused]] const auto words{
                encodeTransmission(FRAME_ZERO_ADDRESS, Function::A, MessageType::Numeric, "12A")};
        },
        std::invalid_argument);
}
