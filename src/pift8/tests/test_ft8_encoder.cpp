/**
 * @file test_ft8_encoder.cpp
 * @brief Unit tests for the FT8 channel symbols and their frequency waveform.
 *
 * The expected values come from the FT8 protocol as WSJT-X 2.6.1 implements it: the channel symbols of ft8code,
 * the parity checks of ldpc_174_91_c_parity.f90, the CRC of crc14.cpp and the frequency pulses of gen_ft8wave.f90.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ft8_encoder.h"
#include "ft8_message.h"

namespace {
    /**
     * @brief Payload of the free text RPITX-UI TEST.
     */
    constexpr std::string_view FREE_TEXT_PAYLOAD{
        "01011101100001100101011110010100011111011111101001100010111000100001100000000"};

    /**
     * @brief The 79 channel symbols of FREE_TEXT_PAYLOAD as ft8code of WSJT-X 2.6.1 prints them.
     */
    constexpr std::string_view FREE_TEXT_TONES{
        "3140652372021375607477320641020001043140652021226561774120651247565113533140652"};

    /**
     * @brief Tones of a string of 79 digits.
     */
    pift8::Tones tonesOf(std::string_view digits) {
        pift8::Tones tones{};
        std::ranges::transform(digits, tones.begin(), [](char digit) { return static_cast<uint8_t>(digit - '0'); });
        return tones;
    }
}  // namespace

/**
 * @brief A payload becomes the channel symbols WSJT-X sends for it.
 */
TEST(Ft8EncoderTest, EncodesAPayloadIntoTheChannelSymbolsOfWsjtx) {
    const pift8::Tones tones{pift8::encodeTones(pift8::payloadOf(FREE_TEXT_PAYLOAD))};

    EXPECT_EQ(tones, tonesOf(FREE_TEXT_TONES));
}

namespace {
    /**
     * @brief Bits of a codeword: the payload, its CRC of 14 bits and 83 parity bits.
     */
    constexpr std::size_t CODEWORD_BITS{174};

    /**
     * @brief Codeword of a transmission.
     */
    using Codeword = std::array<bool, CODEWORD_BITS>;

    /**
     * @brief Parity checks of the LDPC (174, 91) code: the bits of the codeword, counted from 1, that add up to
     *        zero modulo two in each of the 83 checks; 0 fills a check of six bits.
     */
    constexpr std::array<std::array<uint8_t, 7>, 83> PARITY_CHECKS{{
        {4, 31, 59, 91, 92, 96, 153},    {5, 32, 60, 93, 115, 146, 0},     {6, 24, 61, 94, 122, 151, 0},
        {7, 33, 62, 95, 96, 143, 0},     {8, 25, 63, 83, 93, 96, 148},     {6, 32, 64, 97, 126, 138, 0},
        {5, 34, 65, 78, 98, 107, 154},   {9, 35, 66, 99, 139, 146, 0},     {10, 36, 67, 100, 107, 126, 0},
        {11, 37, 67, 87, 101, 139, 158}, {12, 38, 68, 102, 105, 155, 0},   {13, 39, 69, 103, 149, 162, 0},
        {8, 40, 70, 82, 104, 114, 145},  {14, 41, 71, 88, 102, 123, 156},  {15, 42, 59, 106, 123, 159, 0},
        {1, 33, 72, 106, 107, 157, 0},   {16, 43, 73, 108, 141, 160, 0},   {17, 37, 74, 81, 109, 131, 154},
        {11, 44, 75, 110, 121, 166, 0},  {45, 55, 64, 111, 130, 161, 173}, {8, 46, 71, 112, 119, 166, 0},
        {18, 36, 76, 89, 113, 114, 143}, {19, 38, 77, 104, 116, 163, 0},   {20, 47, 70, 92, 138, 165, 0},
        {2, 48, 74, 113, 128, 160, 0},   {21, 45, 78, 83, 117, 121, 151},  {22, 47, 58, 118, 127, 164, 0},
        {16, 39, 62, 112, 134, 158, 0},  {23, 43, 79, 120, 131, 145, 0},   {19, 35, 59, 73, 110, 125, 161},
        {20, 36, 63, 94, 136, 161, 0},   {14, 31, 79, 98, 132, 164, 0},    {3, 44, 80, 124, 127, 169, 0},
        {19, 46, 81, 117, 135, 167, 0},  {7, 49, 58, 90, 100, 105, 168},   {12, 50, 61, 118, 119, 144, 0},
        {13, 51, 64, 114, 118, 157, 0},  {24, 52, 76, 129, 148, 149, 0},   {25, 53, 69, 90, 101, 130, 156},
        {20, 46, 65, 80, 120, 140, 170}, {21, 54, 77, 100, 140, 171, 0},   {35, 82, 133, 142, 171, 174, 0},
        {14, 30, 83, 113, 125, 170, 0},  {4, 29, 68, 120, 134, 173, 0},    {1, 4, 52, 57, 86, 136, 152},
        {26, 51, 56, 91, 122, 137, 168}, {52, 84, 110, 115, 145, 168, 0},  {7, 50, 81, 99, 132, 173, 0},
        {23, 55, 67, 95, 172, 174, 0},   {26, 41, 77, 109, 141, 148, 0},   {2, 27, 41, 61, 62, 115, 133},
        {27, 40, 56, 124, 125, 126, 0},  {18, 49, 55, 124, 141, 167, 0},   {6, 33, 85, 108, 116, 156, 0},
        {28, 48, 70, 85, 105, 129, 158}, {9, 54, 63, 131, 147, 155, 0},    {22, 53, 68, 109, 121, 174, 0},
        {3, 13, 48, 78, 95, 123, 0},     {31, 69, 133, 150, 155, 169, 0},  {12, 43, 66, 89, 97, 135, 159},
        {5, 39, 75, 102, 136, 167, 0},   {2, 54, 86, 101, 135, 164, 0},    {15, 56, 87, 108, 119, 171, 0},
        {10, 44, 82, 91, 111, 144, 149}, {23, 34, 71, 94, 127, 153, 0},    {11, 49, 88, 92, 142, 157, 0},
        {29, 34, 87, 97, 147, 162, 0},   {30, 50, 60, 86, 137, 142, 162},  {10, 53, 66, 84, 112, 128, 165},
        {22, 57, 85, 93, 140, 159, 0},   {28, 32, 72, 103, 132, 166, 0},   {28, 29, 84, 88, 117, 143, 150},
        {1, 26, 45, 80, 128, 147, 0},    {17, 27, 89, 103, 116, 153, 0},   {51, 57, 98, 163, 165, 172, 0},
        {21, 37, 73, 138, 152, 169, 0},  {16, 47, 76, 130, 137, 154, 0},   {3, 24, 30, 72, 104, 139, 0},
        {9, 40, 90, 106, 134, 151, 0},   {15, 58, 60, 74, 111, 150, 163},  {18, 42, 79, 144, 146, 152, 0},
        {25, 38, 65, 99, 122, 160, 0},   {17, 42, 75, 129, 170, 172, 0},
    }};

    /**
     * @brief Codeword the data symbols of tones carry: three bits per symbol, most significant first, through
     *        the Gray code that maps the values 0 .. 7 to the tones 0, 1, 3, 2, 5, 6, 4, 7. The data symbols are
     *        the 29 behind the first and the 29 behind the second Costas array.
     */
    Codeword codewordOf(const pift8::Tones& tones) {
        constexpr std::array<uint8_t, 8> valueOfTone{0, 1, 3, 2, 6, 4, 5, 7};
        Codeword codeword{};
        std::size_t bit{0};
        for (std::size_t symbol{7}; symbol < 72; ++symbol) {
            if (symbol >= 36 && symbol < 43) {
                continue;
            }
            const uint8_t value{valueOfTone[tones[symbol]]};
            codeword[bit++] = (value & 4U) != 0;
            codeword[bit++] = (value & 2U) != 0;
            codeword[bit++] = (value & 1U) != 0;
        }
        return codeword;
    }

    /**
     * @brief CRC of a payload: the remainder of its 77 bits, extended by five zero bits and multiplied by x^14,
     *        after division by the polynomial 0x6757, most significant bit first.
     */
    std::array<bool, 14> crcOf(const pift8::Payload& payload) {
        constexpr std::array<bool, 15> polynomial{
            true, true, false, false, true, true, true, false, true, false, true, false, true, true, true};
        std::array<bool, pift8::PAYLOAD_BITS + 19> dividend{};
        std::ranges::copy(payload, dividend.begin());
        for (std::size_t bit{0}; bit + polynomial.size() <= dividend.size(); ++bit) {
            if (dividend[bit]) {
                for (std::size_t term{0}; term < polynomial.size(); ++term) {
                    dividend[bit + term] = dividend[bit + term] != polynomial[term];
                }
            }
        }
        std::array<bool, 14> crc{};
        std::ranges::copy(dividend.end() - 14, dividend.end(), crc.begin());
        return crc;
    }

    /**
     * @brief Number of the 83 parity checks a codeword fails.
     */
    std::size_t failedParityChecksOf(const Codeword& codeword) {
        return static_cast<std::size_t>(std::ranges::count_if(PARITY_CHECKS, [&codeword](const auto& check) {
            bool sum{false};
            for (const uint8_t bit: check) {
                if (bit != 0) {
                    sum = sum != codeword[bit - 1U];
                }
            }
            return sum;
        }));
    }

    /**
     * @brief Payloads that set every bit of a payload alone and together: all zeros, all ones and the 77
     *        payloads of a single one.
     */
    std::vector<pift8::Payload> everyBitPayloads() {
        std::vector<pift8::Payload> payloads(2);
        payloads[1].fill(true);
        for (std::size_t bit{0}; bit < pift8::PAYLOAD_BITS; ++bit) {
            payloads.emplace_back();
            payloads.back()[bit] = true;
        }
        return payloads;
    }
}  // namespace

/**
 * @brief The codeword starts with the payload as it is, so a receiver reads the message from the first 77 bits.
 */
TEST(Ft8EncoderTest, SendsThePayloadAsTheFirstBitsOfTheCodeword) {
    const std::vector<pift8::Payload> payloads{everyBitPayloads()};

    for (std::size_t index{0}; index < payloads.size(); ++index) {
        SCOPED_TRACE("payload " + std::to_string(index));
        const Codeword codeword{codewordOf(pift8::encodeTones(payloads[index]))};
        EXPECT_TRUE(std::ranges::equal(payloads[index], std::span{codeword}.first(pift8::PAYLOAD_BITS)));
    }
}

/**
 * @brief The 14 bits behind the payload are its CRC.
 */
TEST(Ft8EncoderTest, ProtectsThePayloadWithItsCrc) {
    const std::vector<pift8::Payload> payloads{everyBitPayloads()};

    for (std::size_t index{0}; index < payloads.size(); ++index) {
        SCOPED_TRACE("payload " + std::to_string(index));
        const Codeword codeword{codewordOf(pift8::encodeTones(payloads[index]))};
        EXPECT_TRUE(std::ranges::equal(crcOf(payloads[index]), std::span{codeword}.subspan(pift8::PAYLOAD_BITS, 14)));
    }
}

/**
 * @brief The codeword of every payload satisfies all 83 parity checks of the LDPC code: the payloads of a single
 *        one reach every column of the generator matrix.
 */
TEST(Ft8EncoderTest, SatisfiesEveryParityCheckOfTheLdpcCode) {
    const std::vector<pift8::Payload> payloads{everyBitPayloads()};

    for (std::size_t index{0}; index < payloads.size(); ++index) {
        SCOPED_TRACE("payload " + std::to_string(index));
        EXPECT_EQ(failedParityChecksOf(codewordOf(pift8::encodeTones(payloads[index]))), 0U);
    }
}

namespace {
    /**
     * @brief Frequency pulse of a symbol at a time from its centre, in symbols: a rectangle of one symbol
     *        smoothed by a Gaussian filter of bandwidth-time product 2 (gfsk_pulse of WSJT-X).
     */
    double frequencyPulse(double symbolsFromCentre) {
        constexpr double bandwidthTime{2.0};
        const double scale{std::numbers::pi * std::sqrt(2.0 / std::numbers::ln2) * bandwidthTime};
        return 0.5 * (std::erf(scale * (symbolsFromCentre + 0.5)) - std::erf(scale * (symbolsFromCentre - 0.5)));
    }

    /**
     * @brief Frequency of a sample of a transmission above its lowest tone in Hz, as gen_ft8wave of WSJT-X adds
     *        up the pulses of the symbols: the pulse of symbol s is centred (s + 0.5) * 1920 - 1 samples into
     *        the transmission, and a symbol of the first and of the last tone stand before and behind the 79.
     */
    double frequencyOf(const pift8::Tones& tones, std::size_t sample) {
        const auto symbol{static_cast<int>(sample / pift8::SYMBOL_SAMPLES)};
        double frequency{0.0};
        for (int neighbour{symbol - 1}; neighbour <= symbol + 1; ++neighbour) {
            const auto tone{
                tones[static_cast<std::size_t>(std::clamp(neighbour, 0, static_cast<int>(pift8::SYMBOL_COUNT) - 1))]};
            const double centre{((neighbour + 0.5) * static_cast<double>(pift8::SYMBOL_SAMPLES)) - 1.0};
            frequency += tone * frequencyPulse((static_cast<double>(sample) - centre) /
                                               static_cast<double>(pift8::SYMBOL_SAMPLES));
        }
        return frequency * 6.25;
    }
}  // namespace

/**
 * @brief The waveform holds one frequency for every sample of the 79 symbols of 0.16 s at 12000 samples a second.
 */
TEST(Ft8WaveformTest, HoldsAFrequencyForEverySampleOfTheTransmission) {
    const pift8::Tones tones{tonesOf(FREE_TEXT_TONES)};

    const std::vector<float> waveform{pift8::frequencyWaveform(tones)};

    EXPECT_EQ(waveform.size(), 79U * 1'920U);
}

/**
 * @brief Every sample of the waveform is the sum of the Gaussian frequency pulses of its symbol and of the two
 *        beside it, 6.25 Hz per tone, as WSJT-X generates it.
 *
 * The frequencies reach 43.75 Hz and are held in single precision: a thousandth of a hertz is far more than the
 * rounding. Every seventh sample is compared: 7 has no common divisor with the 1920 samples of a symbol, so
 * every place within a symbol comes up in one symbol or another.
 */
TEST(Ft8WaveformTest, AddsUpTheGaussianFrequencyPulsesOfTheSymbols) {
    const pift8::Tones tones{tonesOf(FREE_TEXT_TONES)};

    const std::vector<float> waveform{pift8::frequencyWaveform(tones)};

    constexpr std::size_t sampleStride{7};
    double largestDifference{0.0};
    for (std::size_t sample{0}; sample < waveform.size(); sample += sampleStride) {
        largestDifference = std::max(largestDifference, std::abs(waveform[sample] - frequencyOf(tones, sample)));
    }
    EXPECT_LT(largestDifference, 1e-3);
}
