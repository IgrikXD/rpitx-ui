/**
 * @file test_dvbs2_code_rate.cpp
 * @brief Unit tests for the code rate table of DVB-S2.
 *
 * The expected values come from EN 302 307-1 V1.4.1: tables 5b and 12 and the address tables of annex C.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "dvbs2_code_rate.h"

namespace {
    using pidvb::DVBS2_CODE_RATES;
    using pidvb::Dvbs2CodeRate;

    struct CodeRateTestCase {
        std::string_view name;
        std::string_view rate;
        unsigned expectedModcod{};
        std::size_t expectedBasebandFrameBits{};  ///< Kbch.
        std::size_t expectedInformationBits{};    ///< kldpc.
        std::size_t expectedLongRows{};
        std::size_t expectedLongRowSize{};
        std::size_t expectedAddressCount{};
        uint32_t expectedFingerprint{};
    };

    /**
     * @brief Render a CodeRateTestCase as its name and the expected parameters for gtest listings and failure
     *        messages.
     */
    void PrintTo(const CodeRateTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modcod=" << testCase.expectedModcod
            << ", Kbch=" << testCase.expectedBasebandFrameBits << ", kldpc=" << testCase.expectedInformationBits
            << ", addresses=" << testCase.expectedAddressCount << ", fingerprint=" << testCase.expectedFingerprint
            << "}";
    }

    /**
     * @brief The ten code rates of QPSK in short frames as the standard defines them.
     *
     * MODCOD is the number of table 12, Kbch and kldpc are the uncoded blocks of the BCH and the LDPC code of
     * table 5b. The table of annex C of a code rate starts with rows of more than three addresses and goes on
     * with rows of three. Its fingerprint is the sum of every address times its position in the table, counted
     * from 1, modulo 65521, computed from the tables as the standard prints them.
     */
    std::vector<CodeRateTestCase> makeCodeRateTestCases() {
        return {
            CodeRateTestCase{.name                      = "Rate1of4",
                             .rate                      = "1/4",
                             .expectedModcod            = 1,
                             .expectedBasebandFrameBits = 3'072,
                             .expectedInformationBits   = 3'240,
                             .expectedLongRows          = 4,
                             .expectedLongRowSize       = 12,
                             .expectedAddressCount      = 63,
                             .expectedFingerprint       = 35'739},
            CodeRateTestCase{.name                      = "Rate1of3",
                             .rate                      = "1/3",
                             .expectedModcod            = 2,
                             .expectedBasebandFrameBits = 5'232,
                             .expectedInformationBits   = 5'400,
                             .expectedLongRows          = 5,
                             .expectedLongRowSize       = 12,
                             .expectedAddressCount      = 90,
                             .expectedFingerprint       = 60'927},
            CodeRateTestCase{.name                      = "Rate2of5",
                             .rate                      = "2/5",
                             .expectedModcod            = 3,
                             .expectedBasebandFrameBits = 6'312,
                             .expectedInformationBits   = 6'480,
                             .expectedLongRows          = 6,
                             .expectedLongRowSize       = 12,
                             .expectedAddressCount      = 108,
                             .expectedFingerprint       = 49'058},
            CodeRateTestCase{.name                      = "Rate1of2",
                             .rate                      = "1/2",
                             .expectedModcod            = 4,
                             .expectedBasebandFrameBits = 7'032,
                             .expectedInformationBits   = 7'200,
                             .expectedLongRows          = 5,
                             .expectedLongRowSize       = 8,
                             .expectedAddressCount      = 85,
                             .expectedFingerprint       = 11'077},
            CodeRateTestCase{.name                      = "Rate3of5",
                             .rate                      = "3/5",
                             .expectedModcod            = 5,
                             .expectedBasebandFrameBits = 9'552,
                             .expectedInformationBits   = 9'720,
                             .expectedLongRows          = 9,
                             .expectedLongRowSize       = 12,
                             .expectedAddressCount      = 162,
                             .expectedFingerprint       = 43'098},
            CodeRateTestCase{.name                      = "Rate2of3",
                             .rate                      = "2/3",
                             .expectedModcod            = 6,
                             .expectedBasebandFrameBits = 10'632,
                             .expectedInformationBits   = 10'800,
                             .expectedLongRows          = 3,
                             .expectedLongRowSize       = 13,
                             .expectedAddressCount      = 120,
                             .expectedFingerprint       = 35'114},
            CodeRateTestCase{.name                      = "Rate3of4",
                             .rate                      = "3/4",
                             .expectedModcod            = 7,
                             .expectedBasebandFrameBits = 11'712,
                             .expectedInformationBits   = 11'880,
                             .expectedLongRows          = 1,
                             .expectedLongRowSize       = 12,
                             .expectedAddressCount      = 108,
                             .expectedFingerprint       = 47'814},
            CodeRateTestCase{.name                      = "Rate4of5",
                             .rate                      = "4/5",
                             .expectedModcod            = 8,
                             .expectedBasebandFrameBits = 12'432,
                             .expectedInformationBits   = 12'600,
                             .expectedLongRows          = 0,
                             .expectedLongRowSize       = 0,
                             .expectedAddressCount      = 105,
                             .expectedFingerprint       = 58'525},
            CodeRateTestCase{.name                      = "Rate5of6",
                             .rate                      = "5/6",
                             .expectedModcod            = 9,
                             .expectedBasebandFrameBits = 13'152,
                             .expectedInformationBits   = 13'320,
                             .expectedLongRows          = 1,
                             .expectedLongRowSize       = 13,
                             .expectedAddressCount      = 121,
                             .expectedFingerprint       = 33'428},
            CodeRateTestCase{.name                      = "Rate8of9",
                             .rate                      = "8/9",
                             .expectedModcod            = 10,
                             .expectedBasebandFrameBits = 14'232,
                             .expectedInformationBits   = 14'400,
                             .expectedLongRows          = 5,
                             .expectedLongRowSize       = 4,
                             .expectedAddressCount      = 125,
                             .expectedFingerprint       = 23'507},
        };
    }

    /**
     * @brief Code rate of the code rate table with the given --fec value; throws when the table does not hold it.
     */
    const Dvbs2CodeRate& rateNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(DVBS2_CODE_RATES, name, &Dvbs2CodeRate::name)};
        if (entry == DVBS2_CODE_RATES.end()) {
            throw std::invalid_argument{"DVBS2_CODE_RATES has no entry " + std::string{name}};
        }
        return *entry;
    }

    /**
     * @brief Fingerprint of a table of addresses: the sum of every address times its position, counted from 1,
     *        modulo 65521.
     */
    uint32_t fingerprintOf(std::span<const uint16_t> addresses) {
        uint32_t fingerprint{0};
        for (std::size_t position{0}; position < addresses.size(); ++position) {
            fingerprint = (fingerprint + (static_cast<uint32_t>(position + 1) * addresses[position])) % 65'521U;
        }
        return fingerprint;
    }
}  // namespace

class Dvbs2CodeRateTest : public ::testing::TestWithParam<CodeRateTestCase> {};

/**
 * @brief A code rate is announced by its MODCOD and fills the blocks the two codes of the standard take.
 */
TEST_P(Dvbs2CodeRateTest, HoldsTheModcodAndTheBlockSizesOfTheStandard) {
    const auto& testCase{GetParam()};

    const Dvbs2CodeRate& codeRate{rateNamed(testCase.rate)};

    EXPECT_EQ(codeRate.modcod, testCase.expectedModcod);
    EXPECT_EQ(codeRate.bbframeSize * 8, testCase.expectedBasebandFrameBits);
    EXPECT_EQ(codeRate.informationBits(), testCase.expectedInformationBits);
}

/**
 * @brief The parity bit addresses of a code rate are those of its table of annex C, row by row.
 */
TEST_P(Dvbs2CodeRateTest, HoldsTheParityBitAddressesOfAnnexC) {
    const auto& testCase{GetParam()};

    const Dvbs2CodeRate& codeRate{rateNamed(testCase.rate)};

    EXPECT_EQ(codeRate.longRows, testCase.expectedLongRows);
    EXPECT_EQ(codeRate.longRowSize, testCase.expectedLongRowSize);
    EXPECT_EQ(codeRate.addresses.size(), testCase.expectedAddressCount);
    EXPECT_EQ(fingerprintOf(codeRate.addresses), testCase.expectedFingerprint);
}

INSTANTIATE_TEST_SUITE_P(CodeRates, Dvbs2CodeRateTest, ::testing::ValuesIn(makeCodeRateTestCases()),
                         [](const ::testing::TestParamInfo<CodeRateTestCase>& info) {
                             return std::string{info.param.name};
                         });
