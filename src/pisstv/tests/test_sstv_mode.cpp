/**
 * @file test_sstv_mode.cpp
 * @brief Unit tests for the SSTV mode table.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "cli_value_table.h"
#include "sstv_mode.h"

namespace {
    struct SstvModeTestCase {
        std::string_view name;
        pisstv::SstvMode mode{};
        uint8_t expectedVisCode{};
        int expectedWidth{};
        int expectedHeight{};
        double expectedScanTimeMs{};
        double expectedPictureSeconds{};
        double printedStepSeconds{};  ///< Unit of the last digit the paper prints of the transmission time.
    };

    /**
     * @brief Render an SstvModeTestCase as its name and the expected mode for gtest listings and failure messages.
     */
    void PrintTo(const SstvModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {visCode=" << static_cast<int>(testCase.expectedVisCode)
            << ", size=" << testCase.expectedWidth << "x" << testCase.expectedHeight
            << ", scanTimeMs=" << testCase.expectedScanTimeMs << ", pictureSeconds=" << testCase.expectedPictureSeconds
            << "}";
    }

    /**
     * @brief The nine modes as "Proposal for SSTV Mode Specifications" (JL Barber N7CXI, 2000) lists them: VIS
     *        code, display resolution, color scan time and transmission time without the calibration header.
     *
     * The paper gives the Robot modes their 240 lines only; they are 320 pixels wide.
     */
    std::vector<SstvModeTestCase> makeSstvModeTestCases() {
        return {
            SstvModeTestCase{.name                   = "MartinM1",
                             .mode                   = pisstv::SstvMode::MartinM1,
                             .expectedVisCode        = 44,
                             .expectedWidth          = 320,
                             .expectedHeight         = 256,
                             .expectedScanTimeMs     = 146.432,
                             .expectedPictureSeconds = 114.3,
                             .printedStepSeconds     = 0.1},
            SstvModeTestCase{.name                   = "MartinM2",
                             .mode                   = pisstv::SstvMode::MartinM2,
                             .expectedVisCode        = 40,
                             .expectedWidth          = 320,
                             .expectedHeight         = 256,
                             .expectedScanTimeMs     = 73.216,
                             .expectedPictureSeconds = 58.06,
                             .printedStepSeconds     = 0.01},
            SstvModeTestCase{.name                   = "ScottieS1",
                             .mode                   = pisstv::SstvMode::ScottieS1,
                             .expectedVisCode        = 60,
                             .expectedWidth          = 320,
                             .expectedHeight         = 256,
                             .expectedScanTimeMs     = 138.240,
                             .expectedPictureSeconds = 109.6,
                             .printedStepSeconds     = 0.1},
            SstvModeTestCase{.name                   = "ScottieS2",
                             .mode                   = pisstv::SstvMode::ScottieS2,
                             .expectedVisCode        = 56,
                             .expectedWidth          = 320,
                             .expectedHeight         = 256,
                             .expectedScanTimeMs     = 88.064,
                             .expectedPictureSeconds = 71.1,
                             .printedStepSeconds     = 0.1},
            SstvModeTestCase{.name                   = "Robot36",
                             .mode                   = pisstv::SstvMode::Robot36,
                             .expectedVisCode        = 8,
                             .expectedWidth          = 320,
                             .expectedHeight         = 240,
                             .expectedScanTimeMs     = 88.0,
                             .expectedPictureSeconds = 36.0,
                             .printedStepSeconds     = 1.0},
            SstvModeTestCase{.name                   = "Robot72",
                             .mode                   = pisstv::SstvMode::Robot72,
                             .expectedVisCode        = 12,
                             .expectedWidth          = 320,
                             .expectedHeight         = 240,
                             .expectedScanTimeMs     = 138.0,
                             .expectedPictureSeconds = 72.0,
                             .printedStepSeconds     = 1.0},
            SstvModeTestCase{.name                   = "Pd90",
                             .mode                   = pisstv::SstvMode::Pd90,
                             .expectedVisCode        = 99,
                             .expectedWidth          = 320,
                             .expectedHeight         = 256,
                             .expectedScanTimeMs     = 170.240,
                             .expectedPictureSeconds = 90.0,
                             .printedStepSeconds     = 0.1},
            SstvModeTestCase{.name                   = "Pd120",
                             .mode                   = pisstv::SstvMode::Pd120,
                             .expectedVisCode        = 95,
                             .expectedWidth          = 640,
                             .expectedHeight         = 496,
                             .expectedScanTimeMs     = 121.600,
                             .expectedPictureSeconds = 126.1,
                             .printedStepSeconds     = 0.1},
            SstvModeTestCase{.name                   = "Pd180",
                             .mode                   = pisstv::SstvMode::Pd180,
                             .expectedVisCode        = 96,
                             .expectedWidth          = 640,
                             .expectedHeight         = 496,
                             .expectedScanTimeMs     = 183.040,
                             .expectedPictureSeconds = 187.1,
                             .printedStepSeconds     = 0.1},
        };
    }
}  // namespace

class SstvModeTest : public ::testing::TestWithParam<SstvModeTestCase> {};

/**
 * @brief Every mode carries the VIS code, the picture size and the color scan time of the paper.
 */
TEST_P(SstvModeTest, HoldsTheVisCodeThePictureSizeAndTheScanTime) {
    const auto& testCase{GetParam()};

    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode)};

    EXPECT_EQ(mode.visCode, testCase.expectedVisCode);
    EXPECT_EQ(mode.width, testCase.expectedWidth);
    EXPECT_EQ(mode.height, testCase.expectedHeight);
    EXPECT_DOUBLE_EQ(mode.scanTimeMs, testCase.expectedScanTimeMs);
}

/**
 * @brief The picture of a mode lasts the transmission time of the paper, within the rounding of the printed
 *        value.
 */
TEST_P(SstvModeTest, LastsTheTransmissionTimeOfThePaper) {
    const auto& testCase{GetParam()};

    const double pictureSeconds{pisstv::pictureTimeMs(rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode)) / 1000.0};

    EXPECT_NEAR(pictureSeconds, testCase.expectedPictureSeconds, testCase.printedStepSeconds / 2.0);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, SstvModeTest, ::testing::ValuesIn(makeSstvModeTestCases()),
                         [](const ::testing::TestParamInfo<SstvModeTestCase>& info) {
                             return std::string{info.param.name};
                         });
