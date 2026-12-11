/**
 * @file test_spectrum_painter.cpp
 * @brief Unit tests for the mapping of a picture row to frequency / amplitude samples.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>

#include <complex>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "spectrum_painter.h"

namespace {
    using pispectrumpaint::amplitudeLevel;
    using pispectrumpaint::frequencyOffset;
    using pispectrumpaint::paintRow;

    struct AmplitudeLevelTestCase {
        std::string_view name;
        uint8_t gray{};
        float expectedAmplitude{};
    };

    /**
     * @brief Render an AmplitudeLevelTestCase as its name, the gray value and the expected amplitude value for
     *        gtest listings and failure messages.
     */
    void PrintTo(const AmplitudeLevelTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {gray=" << static_cast<int>(testCase.gray)
            << ", expectedAmplitude=" << testCase.expectedAmplitude << "}";
    }

    /**
     * @brief The first and the last gray value of every amplitude step.
     *
     * The six carrier-on levels divide the 255 gray steps into parts of 42.5, and a gray value takes the nearest
     * level: level n begins at 42.5 * n - 21.25, at the gray values 22, 64, 107, 149, 192 and 234. Level n keys
     * the carrier with pad drive strength n + 1, which the engine takes as the amplitude value n + 2; below level
     * 1 the carrier is off, amplitude value 0.
     */
    std::vector<AmplitudeLevelTestCase> makeAmplitudeLevelTestCases() {
        return {
            AmplitudeLevelTestCase{.name = "Black", .gray = 0, .expectedAmplitude = 0.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfCarrierOff", .gray = 21, .expectedAmplitude = 0.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength2", .gray = 22, .expectedAmplitude = 3.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfDriveStrength2", .gray = 63, .expectedAmplitude = 3.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength3", .gray = 64, .expectedAmplitude = 4.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfDriveStrength3", .gray = 106, .expectedAmplitude = 4.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength4", .gray = 107, .expectedAmplitude = 5.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfDriveStrength4", .gray = 148, .expectedAmplitude = 5.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength5", .gray = 149, .expectedAmplitude = 6.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfDriveStrength5", .gray = 191, .expectedAmplitude = 6.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength6", .gray = 192, .expectedAmplitude = 7.0F},
            AmplitudeLevelTestCase{.name = "LastGrayOfDriveStrength6", .gray = 233, .expectedAmplitude = 7.0F},
            AmplitudeLevelTestCase{.name = "FirstGrayOfDriveStrength7", .gray = 234, .expectedAmplitude = 8.0F},
            AmplitudeLevelTestCase{.name = "White", .gray = 255, .expectedAmplitude = 8.0F},
        };
    }
}  // namespace

class SpectrumPainterAmplitudeLevelTest : public ::testing::TestWithParam<AmplitudeLevelTestCase> {};

/**
 * @brief Black switches the carrier off and the gray values above it take the nearest of the six strongest pad
 *        drive strengths, white the strongest one.
 */
TEST_P(SpectrumPainterAmplitudeLevelTest, MapsAGrayValueToTheNearestOfTheSixDriveStrengths) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(amplitudeLevel(testCase.gray), testCase.expectedAmplitude);
}

INSTANTIATE_TEST_SUITE_P(GrayValues, SpectrumPainterAmplitudeLevelTest,
                         ::testing::ValuesIn(makeAmplitudeLevelTestCases()),
                         [](const ::testing::TestParamInfo<AmplitudeLevelTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct FrequencyOffsetTestCase {
        std::string_view name;
        std::size_t column{};
        std::size_t width{};
        float bandwidth{};
        float expectedOffset{};
    };

    /**
     * @brief Render a FrequencyOffsetTestCase as its name, the pixel column, the row and the expected offset for
     *        gtest listings and failure messages.
     */
    void PrintTo(const FrequencyOffsetTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {column=" << testCase.column << ", width=" << testCase.width
            << ", bandwidth=" << testCase.bandwidth << ", expectedOffset=" << testCase.expectedOffset << "}";
    }

    /**
     * @brief Pixel columns of rows painted over a band that is centred on the carrier.
     *
     * Four pixels over 1000 Hz are 250 Hz wide each, with their centres 375 and 125 Hz below and above the
     * carrier. The 320 pixels of a row over 100 kHz are 312.5 Hz wide: the first and the last one are centred
     * 156.25 Hz inside the band edges of -50 and +50 kHz, the two middle ones 156.25 Hz below and above the
     * carrier. The only pixel of a row lies on the carrier.
     */
    std::vector<FrequencyOffsetTestCase> makeFrequencyOffsetTestCases() {
        return {
            FrequencyOffsetTestCase{
                .name = "FirstOfFourPixels", .column = 0, .width = 4, .bandwidth = 1'000.0F, .expectedOffset = -375.0F},
            FrequencyOffsetTestCase{.name           = "SecondOfFourPixels",
                                    .column         = 1,
                                    .width          = 4,
                                    .bandwidth      = 1'000.0F,
                                    .expectedOffset = -125.0F},
            FrequencyOffsetTestCase{
                .name = "ThirdOfFourPixels", .column = 2, .width = 4, .bandwidth = 1'000.0F, .expectedOffset = 125.0F},
            FrequencyOffsetTestCase{
                .name = "LastOfFourPixels", .column = 3, .width = 4, .bandwidth = 1'000.0F, .expectedOffset = 375.0F},
            FrequencyOffsetTestCase{.name           = "FirstPixelOfAWideRow",
                                    .column         = 0,
                                    .width          = 320,
                                    .bandwidth      = 100'000.0F,
                                    .expectedOffset = -49'843.75F},
            FrequencyOffsetTestCase{.name           = "PixelBelowTheCarrierOfAWideRow",
                                    .column         = 159,
                                    .width          = 320,
                                    .bandwidth      = 100'000.0F,
                                    .expectedOffset = -156.25F},
            FrequencyOffsetTestCase{.name           = "PixelAboveTheCarrierOfAWideRow",
                                    .column         = 160,
                                    .width          = 320,
                                    .bandwidth      = 100'000.0F,
                                    .expectedOffset = 156.25F},
            FrequencyOffsetTestCase{.name           = "LastPixelOfAWideRow",
                                    .column         = 319,
                                    .width          = 320,
                                    .bandwidth      = 100'000.0F,
                                    .expectedOffset = 49'843.75F},
            FrequencyOffsetTestCase{
                .name = "OnlyPixel", .column = 0, .width = 1, .bandwidth = 1'000.0F, .expectedOffset = 0.0F},
        };
    }
}  // namespace

class SpectrumPainterFrequencyOffsetTest : public ::testing::TestWithParam<FrequencyOffsetTestCase> {};

/**
 * @brief The pixels of a row share the painted band equally, each transmitted at the centre of its part.
 */
TEST_P(SpectrumPainterFrequencyOffsetTest, CentresEveryPixelInItsPartOfTheBand) {
    const auto& testCase{GetParam()};

    EXPECT_FLOAT_EQ(frequencyOffset(testCase.column, testCase.width, testCase.bandwidth), testCase.expectedOffset);
}

INSTANTIATE_TEST_SUITE_P(PixelColumns, SpectrumPainterFrequencyOffsetTest,
                         ::testing::ValuesIn(makeFrequencyOffsetTestCases()),
                         [](const ::testing::TestParamInfo<FrequencyOffsetTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A row becomes one sample per pixel, in the order of the pixels: the frequency offset of the pixel as
 *        the real part and the amplitude value of its gray as the imaginary part.
 *
 * Four pixels over 1000 Hz lie at -375, -125, 125 and 375 Hz. Black is carrier off, white drive strength 7
 * (amplitude value 8), the gray value 128 drive strength 4 (5) and the gray value 22 drive strength 2 (3).
 */
TEST(SpectrumPainterPaintRowTest, PaintsEveryPixelAtItsFrequencyWithItsAmplitude) {
    const std::vector<uint8_t> row{0, 255, 128, 22};
    const std::vector<std::complex<float>> expectedSamples{
        {-375.0F, 0.0F}, {-125.0F, 8.0F}, {125.0F, 5.0F}, {375.0F, 3.0F}};
    std::vector<std::complex<float>> samples(row.size());

    paintRow(row, 1'000.0F, samples);

    EXPECT_EQ(samples, expectedSamples);
}

namespace {
    struct RowSizeTestCase {
        std::string_view name;
        std::size_t rowSize{};
        std::size_t samplesSize{};
    };

    /**
     * @brief Render a RowSizeTestCase as its name and both sizes for gtest listings and failure messages.
     */
    void PrintTo(const RowSizeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {rowSize=" << testCase.rowSize << ", samplesSize=" << testCase.samplesSize << "}";
    }

    /**
     * @brief A row without pixels, and destinations that are shorter and longer than a row of four pixels.
     */
    std::vector<RowSizeTestCase> makeRowSizeTestCases() {
        return {
            RowSizeTestCase{.name = "EmptyRow", .rowSize = 0, .samplesSize = 0},
            RowSizeTestCase{.name = "NoSamples", .rowSize = 4, .samplesSize = 0},
            RowSizeTestCase{.name = "OneSampleShort", .rowSize = 4, .samplesSize = 3},
            RowSizeTestCase{.name = "OneSampleLong", .rowSize = 4, .samplesSize = 5},
        };
    }
}  // namespace

class SpectrumPainterRowSizeTest : public ::testing::TestWithParam<RowSizeTestCase> {};

/**
 * @brief An empty row and a destination of another size than the row are refused instead of written past.
 */
TEST_P(SpectrumPainterRowSizeTest, ThrowsOnAnEmptyRowOrADestinationOfAnotherSize) {
    const auto& testCase{GetParam()};
    const std::vector<uint8_t> row(testCase.rowSize);
    std::vector<std::complex<float>> samples(testCase.samplesSize);

    EXPECT_THROW(paintRow(row, 1'000.0F, samples), std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(RowSizes, SpectrumPainterRowSizeTest, ::testing::ValuesIn(makeRowSizeTestCases()),
                         [](const ::testing::TestParamInfo<RowSizeTestCase>& info) {
                             return std::string{info.param.name};
                         });
