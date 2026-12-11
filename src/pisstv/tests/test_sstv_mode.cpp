/**
 * @file test_sstv_mode.cpp
 * @brief Unit tests for the SSTV mode table.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "sstv_mode.h"

namespace {
    using pisstv::pictureTimeMs;
    using pisstv::rowsPerSequence;
    using pisstv::SSTV_MODES;
    using pisstv::SstvMode;

    struct SstvModeTestCase {
        std::string_view name;
        std::string_view modeName;
        uint8_t expectedVisCode{};
        int expectedWidth{};
        int expectedHeight{};
        double expectedScanTimeMs{};
        int expectedRowsPerSequence{};
        double expectedPictureSeconds{};
        double printedStepSeconds{};  ///< Unit of the last digit the paper prints of the transmission time.
    };

    /**
     * @brief Render an SstvModeTestCase as its name and the expected mode for gtest listings and failure messages.
     */
    void PrintTo(const SstvModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {visCode=" << static_cast<int>(testCase.expectedVisCode)
            << ", size=" << testCase.expectedWidth << "x" << testCase.expectedHeight
            << ", scanTimeMs=" << testCase.expectedScanTimeMs
            << ", rowsPerSequence=" << testCase.expectedRowsPerSequence
            << ", pictureSeconds=" << testCase.expectedPictureSeconds << "}";
    }

    /**
     * @brief The nine modes as "Proposal for SSTV Mode Specifications" (JL Barber N7CXI, 2000) lists them: VIS
     *        code, display resolution, color scan time and transmission time without the calibration header.
     *
     * The paper gives the Robot modes their 240 lines only; they are 320 pixels wide. Its timing sequences show
     * one line of the Martin, Scottie and Robot 72 modes and two complete lines of the Robot 36 and PD modes.
     */
    std::vector<SstvModeTestCase> makeSstvModeTestCases() {
        return {
            SstvModeTestCase{.name                    = "MartinM1",
                             .modeName                = "martin-m1",
                             .expectedVisCode         = 44,
                             .expectedWidth           = 320,
                             .expectedHeight          = 256,
                             .expectedScanTimeMs      = 146.432,
                             .expectedRowsPerSequence = 1,
                             .expectedPictureSeconds  = 114.3,
                             .printedStepSeconds      = 0.1},
            SstvModeTestCase{.name                    = "MartinM2",
                             .modeName                = "martin-m2",
                             .expectedVisCode         = 40,
                             .expectedWidth           = 320,
                             .expectedHeight          = 256,
                             .expectedScanTimeMs      = 73.216,
                             .expectedRowsPerSequence = 1,
                             .expectedPictureSeconds  = 58.06,
                             .printedStepSeconds      = 0.01},
            SstvModeTestCase{.name                    = "ScottieS1",
                             .modeName                = "scottie-s1",
                             .expectedVisCode         = 60,
                             .expectedWidth           = 320,
                             .expectedHeight          = 256,
                             .expectedScanTimeMs      = 138.240,
                             .expectedRowsPerSequence = 1,
                             .expectedPictureSeconds  = 109.6,
                             .printedStepSeconds      = 0.1},
            SstvModeTestCase{.name                    = "ScottieS2",
                             .modeName                = "scottie-s2",
                             .expectedVisCode         = 56,
                             .expectedWidth           = 320,
                             .expectedHeight          = 256,
                             .expectedScanTimeMs      = 88.064,
                             .expectedRowsPerSequence = 1,
                             .expectedPictureSeconds  = 71.1,
                             .printedStepSeconds      = 0.1},
            SstvModeTestCase{.name                    = "Robot36",
                             .modeName                = "robot-36",
                             .expectedVisCode         = 8,
                             .expectedWidth           = 320,
                             .expectedHeight          = 240,
                             .expectedScanTimeMs      = 88.0,
                             .expectedRowsPerSequence = 2,
                             .expectedPictureSeconds  = 36.0,
                             .printedStepSeconds      = 1.0},
            SstvModeTestCase{.name                    = "Robot72",
                             .modeName                = "robot-72",
                             .expectedVisCode         = 12,
                             .expectedWidth           = 320,
                             .expectedHeight          = 240,
                             .expectedScanTimeMs      = 138.0,
                             .expectedRowsPerSequence = 1,
                             .expectedPictureSeconds  = 72.0,
                             .printedStepSeconds      = 1.0},
            SstvModeTestCase{.name                    = "Pd90",
                             .modeName                = "pd-90",
                             .expectedVisCode         = 99,
                             .expectedWidth           = 320,
                             .expectedHeight          = 256,
                             .expectedScanTimeMs      = 170.240,
                             .expectedRowsPerSequence = 2,
                             .expectedPictureSeconds  = 90.0,
                             .printedStepSeconds      = 0.1},
            SstvModeTestCase{.name                    = "Pd120",
                             .modeName                = "pd-120",
                             .expectedVisCode         = 95,
                             .expectedWidth           = 640,
                             .expectedHeight          = 496,
                             .expectedScanTimeMs      = 121.600,
                             .expectedRowsPerSequence = 2,
                             .expectedPictureSeconds  = 126.1,
                             .printedStepSeconds      = 0.1},
            SstvModeTestCase{.name                    = "Pd180",
                             .modeName                = "pd-180",
                             .expectedVisCode         = 96,
                             .expectedWidth           = 640,
                             .expectedHeight          = 496,
                             .expectedScanTimeMs      = 183.040,
                             .expectedRowsPerSequence = 2,
                             .expectedPictureSeconds  = 187.1,
                             .printedStepSeconds      = 0.1},
        };
    }

    /**
     * @brief Mode of the mode table with the given --mode value; throws when the table does not hold it.
     */
    const SstvMode& modeNamed(std::string_view name) {
        const auto* const entry{std::ranges::find(SSTV_MODES, name, &SstvMode::name)};
        if (entry == SSTV_MODES.end()) {
            throw std::invalid_argument{"SSTV_MODES has no entry " + std::string{name}};
        }
        return *entry;
    }
}  // namespace

class SstvModeTest : public ::testing::TestWithParam<SstvModeTestCase> {};

/**
 * @brief Every mode carries the VIS code, the picture size and the color scan time of the paper.
 */
TEST_P(SstvModeTest, HoldsTheVisCodeThePictureSizeAndTheScanTime) {
    const auto& testCase{GetParam()};

    const SstvMode& mode{modeNamed(testCase.modeName)};

    EXPECT_EQ(mode.visCode, testCase.expectedVisCode);
    EXPECT_EQ(mode.width, testCase.expectedWidth);
    EXPECT_EQ(mode.height, testCase.expectedHeight);
    EXPECT_DOUBLE_EQ(mode.scanTimeMs, testCase.expectedScanTimeMs);
}

/**
 * @brief One pass of the timing sequence carries as many picture rows as the paper shows lines of the mode.
 */
TEST_P(SstvModeTest, CarriesTheRowsOfItsTimingSequence) {
    const auto& testCase{GetParam()};

    EXPECT_EQ(rowsPerSequence(modeNamed(testCase.modeName)), testCase.expectedRowsPerSequence);
}

/**
 * @brief The picture of a mode lasts the transmission time of the paper, within the rounding of the printed
 *        value.
 */
TEST_P(SstvModeTest, LastsTheTransmissionTimeOfThePaper) {
    const auto& testCase{GetParam()};

    const double pictureSeconds{pictureTimeMs(modeNamed(testCase.modeName)) / 1000.0};

    EXPECT_NEAR(pictureSeconds, testCase.expectedPictureSeconds, testCase.printedStepSeconds / 2.0);
}

INSTANTIATE_TEST_SUITE_P(ModeTable, SstvModeTest, ::testing::ValuesIn(makeSstvModeTestCases()),
                         [](const ::testing::TestParamInfo<SstvModeTestCase>& info) {
                             return std::string{info.param.name};
                         });
