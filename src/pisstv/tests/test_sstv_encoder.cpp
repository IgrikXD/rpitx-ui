/**
 * @file test_sstv_encoder.cpp
 * @brief Unit tests for the SSTV calibration header and scan line encoder.
 *
 * The expected tones come from "Proposal for SSTV Mode Specifications" (JL Barber N7CXI, Dayton SSTV forum, 2000).
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "cli_value_table.h"
#include "sstv_encoder.h"
#include "sstv_mode.h"

namespace {
    /**
     * @brief Frequencies of tones in Hz, in their order.
     */
    std::vector<float> frequenciesOf(const std::vector<pisstv::Tone>& tones) {
        std::vector<float> frequencies(tones.size());
        std::ranges::transform(tones, frequencies.begin(), &pisstv::Tone::frequency);
        return frequencies;
    }

    /**
     * @brief Durations of tones in milliseconds, in their order.
     */
    std::vector<double> durationsOf(const std::vector<pisstv::Tone>& tones) {
        std::vector<double> durations(tones.size());
        std::ranges::transform(tones, durations.begin(), &pisstv::Tone::durationMs);
        return durations;
    }

    struct CalibrationHeaderTestCase {
        std::string_view name;
        pisstv::SstvMode mode{};
        std::string_view
            expectedVisBits;  ///< The seven bits of the VIS code, least significant first, and the parity bit.
        bool expectedStartSync{};
    };

    /**
     * @brief Render a CalibrationHeaderTestCase as its name and the expected VIS bits for gtest listings and
     *        failure messages.
     */
    void PrintTo(const CalibrationHeaderTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedVisBits=" << testCase.expectedVisBits << ", startSync=" << std::boolalpha
            << testCase.expectedStartSync << "}";
    }

    /**
     * @brief The VIS codes of the paper bit by bit, least significant bit first, with the parity bit that makes
     *        the number of ones even.
     *
     * Martin M1 44 = 0101100b, three ones; Martin M2 40 = 0101000b, two; Scottie S1 60 = 0111100b, four;
     * Scottie S2 56 = 0111000b, three; Robot 36 8 = 0001000b, one; Robot 72 12 = 0001100b, two;
     * PD-90 99 = 1100011b, four; PD-120 95 = 1011111b, six; PD-180 96 = 1100000b, two. Only the first line of a
     * Scottie picture begins with a sync pulse of its own.
     */
    std::vector<CalibrationHeaderTestCase> makeCalibrationHeaderTestCases() {
        return {
            CalibrationHeaderTestCase{.name              = "MartinM1",
                                      .mode              = pisstv::SstvMode::MartinM1,
                                      .expectedVisBits   = "00110101",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "MartinM2",
                                      .mode              = pisstv::SstvMode::MartinM2,
                                      .expectedVisBits   = "00010100",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "ScottieS1",
                                      .mode              = pisstv::SstvMode::ScottieS1,
                                      .expectedVisBits   = "00111100",
                                      .expectedStartSync = true},
            CalibrationHeaderTestCase{.name              = "ScottieS2",
                                      .mode              = pisstv::SstvMode::ScottieS2,
                                      .expectedVisBits   = "00011101",
                                      .expectedStartSync = true},
            CalibrationHeaderTestCase{.name              = "Robot36",
                                      .mode              = pisstv::SstvMode::Robot36,
                                      .expectedVisBits   = "00010001",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "Robot72",
                                      .mode              = pisstv::SstvMode::Robot72,
                                      .expectedVisBits   = "00110000",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "Pd90",
                                      .mode              = pisstv::SstvMode::Pd90,
                                      .expectedVisBits   = "11000110",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "Pd120",
                                      .mode              = pisstv::SstvMode::Pd120,
                                      .expectedVisBits   = "11111010",
                                      .expectedStartSync = false},
            CalibrationHeaderTestCase{.name              = "Pd180",
                                      .mode              = pisstv::SstvMode::Pd180,
                                      .expectedVisBits   = "00000110",
                                      .expectedStartSync = false},
        };
    }

    /**
     * @brief Frequencies of the calibration header of the paper: leader 1900 Hz, break 1200 Hz, leader, start bit
     *        1200 Hz, the eight bits (1100 Hz for a one, 1300 Hz for a zero), stop bit 1200 Hz and, for a Scottie
     *        mode, the starting sync pulse of 1200 Hz.
     */
    std::vector<float> headerFrequencies(const CalibrationHeaderTestCase& testCase) {
        std::vector<float> frequencies{1900.0F, 1200.0F, 1900.0F, 1200.0F};
        for (const char bit: testCase.expectedVisBits) {
            frequencies.push_back(bit == '1' ? 1100.0F : 1300.0F);
        }
        frequencies.push_back(1200.0F);
        if (testCase.expectedStartSync) {
            frequencies.push_back(1200.0F);
        }
        return frequencies;
    }

    /**
     * @brief Durations of the calibration header of the paper in milliseconds: leader 300, break 10, leader 300,
     *        ten bits of 30 and, for a Scottie mode, the starting sync pulse of 9.
     */
    std::vector<double> headerDurations(const CalibrationHeaderTestCase& testCase) {
        std::vector<double> durations{300.0, 10.0, 300.0};
        durations.insert(durations.end(), 10, 30.0);
        if (testCase.expectedStartSync) {
            durations.push_back(9.0);
        }
        return durations;
    }
}  // namespace

class SstvEncoderCalibrationHeaderTest : public ::testing::TestWithParam<CalibrationHeaderTestCase> {};

/**
 * @brief The header announces a mode with its VIS code between a start and a stop bit, least significant bit
 *        first and closed by the even parity bit.
 */
TEST_P(SstvEncoderCalibrationHeaderTest, SendsTheVisCodeOfTheModeBehindTheLeader) {
    const auto& testCase{GetParam()};
    std::vector<pisstv::Tone> tones;

    pisstv::appendCalibrationHeader(rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode), tones);

    EXPECT_EQ(frequenciesOf(tones), headerFrequencies(testCase));
}

/**
 * @brief Every tone of the header lasts as long as the paper gives it.
 */
TEST_P(SstvEncoderCalibrationHeaderTest, GivesEveryToneOfTheHeaderItsDuration) {
    const auto& testCase{GetParam()};
    std::vector<pisstv::Tone> tones;

    pisstv::appendCalibrationHeader(rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode), tones);

    EXPECT_EQ(durationsOf(tones), headerDurations(testCase));
}

INSTANTIATE_TEST_SUITE_P(TableEntries, SstvEncoderCalibrationHeaderTest,
                         ::testing::ValuesIn(makeCalibrationHeaderTestCases()),
                         [](const ::testing::TestParamInfo<CalibrationHeaderTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Largest distance of a scan tone from the tone of the paper in Hz.
     *
     * The paper prints the factor of its Y, R-Y and B-Y equations as .003906, 1 / 256 with four digits: a
     * conversion that divides by 256 is up to 0.014 of a level and 0.044 Hz away. A level is 3.14 Hz wide.
     */
    constexpr float SCAN_TOLERANCE_HZ{0.1F};

    /**
     * @brief Largest distance of the duration of a scan from the scan time in milliseconds: the durations of its
     *        640 tones at most are summed, each rounded by less than 1e-13 ms.
     */
    constexpr double SCAN_TOLERANCE_MS{1e-9};

    /**
     * @brief Tone of a level of a picture component by the paper: Frequency = 1500 + (ColorByte * 3.1372549).
     */
    constexpr float toneOfLevel(double level) {
        return static_cast<float>(1500.0 + (level * 3.1372549));
    }

    /**
     * @brief Red, green and blue levels of a pixel.
     */
    struct Pixel {
        uint8_t red{};
        uint8_t green{};
        uint8_t blue{};
    };

    /**
     * @brief Black pixel: every level 0.
     */
    constexpr Pixel BLACK{.red = 0, .green = 0, .blue = 0};

    /**
     * @brief White pixel: every level 255.
     */
    constexpr Pixel WHITE{.red = 255, .green = 255, .blue = 255};

    /**
     * @brief Pixel of the primary color red at its full level.
     */
    constexpr Pixel RED{.red = 255, .green = 0, .blue = 0};

    /**
     * @brief Pixel of the primary color green at its full level.
     */
    constexpr Pixel GREEN{.red = 0, .green = 255, .blue = 0};

    /**
     * @brief Pixel of the primary color blue at its full level.
     */
    constexpr Pixel BLUE{.red = 0, .green = 0, .blue = 255};

    /**
     * @brief Picture rows of mode, each filled with one color: the bytes of rowColors.size() rows.
     */
    std::vector<uint8_t> uniformRows(const pisstv::SstvModeSpec& mode, const std::vector<Pixel>& rowColors) {
        std::vector<uint8_t> rows;
        for (const Pixel& color: rowColors) {
            for (int column{0}; column < mode.width; ++column) {
                rows.insert(rows.end(), {color.red, color.green, color.blue});
            }
        }
        return rows;
    }

    /**
     * @brief Run of consecutive tones of one frequency.
     */
    struct ToneRun {
        float frequency{};
        double durationMs{};  ///< Sum of the durations of the tones.
        std::size_t toneCount{};
    };

    /**
     * @brief Join the consecutive tones of one frequency: the scan of a row of one color becomes one run.
     */
    std::vector<ToneRun> toneRuns(const std::vector<pisstv::Tone>& tones) {
        std::vector<ToneRun> runs;
        for (const pisstv::Tone& tone: tones) {
            if (runs.empty() || runs.back().frequency != tone.frequency) {
                runs.push_back({.frequency = tone.frequency});
            }
            runs.back().durationMs += tone.durationMs;
            ++runs.back().toneCount;
        }
        return runs;
    }

    struct SequenceTestCase {
        std::string_view name;
        pisstv::SstvMode mode{};
        std::vector<Pixel> rowColors;  ///< Color of every pixel of each row of the pass.
        std::vector<ToneRun> expectedRuns;
    };

    /**
     * @brief Render a SequenceTestCase as its name and mode for gtest listings and failure messages.
     */
    void PrintTo(const SequenceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {mode=" << rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode).name
            << ", runs=" << testCase.expectedRuns.size() << "}";
    }

    /**
     * @brief The timing sequences of the paper, one mode of each family, for rows of one color.
     *
     * The RGB modes scan green, blue and red of a row whose pixels are red 51, green 102, blue 204: tones of
     * 1660, 1820 and 2140 Hz. The Y, R-Y, B-Y modes get a red row and, where a pass carries two rows, a blue one
     * behind it. By the equations of Appendix B of the paper red is Y 81.477, R-Y 239.993, B-Y 90.206 and blue
     * is Y 40.964; R-Y and B-Y averaged over the red and the blue row are 174.890 and 165.099.
     *
     * The porch in front of the B-Y scan of Robot 72 is expected at 1900 Hz, where the paper prints 1500 Hz: the
     * module sends it as MMSSTV and QSSTV do.
     */
    std::vector<SequenceTestCase> makeSequenceTestCases() {
        constexpr Pixel rgbPixel{.red = 51, .green = 102, .blue = 204};
        return {
            SequenceTestCase{.name         = "MartinM1",
                             .mode         = pisstv::SstvMode::MartinM1,
                             .rowColors    = {rgbPixel},
                             .expectedRuns = {{.frequency = 1200.0F, .durationMs = 4.862, .toneCount = 1},
                                              {.frequency = 1500.0F, .durationMs = 0.572, .toneCount = 1},
                                              {.frequency = 1820.0F, .durationMs = 146.432, .toneCount = 320},
                                              {.frequency = 1500.0F, .durationMs = 0.572, .toneCount = 1},
                                              {.frequency = 2140.0F, .durationMs = 146.432, .toneCount = 320},
                                              {.frequency = 1500.0F, .durationMs = 0.572, .toneCount = 1},
                                              {.frequency = 1660.0F, .durationMs = 146.432, .toneCount = 320},
                                              {.frequency = 1500.0F, .durationMs = 0.572, .toneCount = 1}}},
            SequenceTestCase{.name         = "ScottieS2",
                             .mode         = pisstv::SstvMode::ScottieS2,
                             .rowColors    = {rgbPixel},
                             .expectedRuns = {{.frequency = 1500.0F, .durationMs = 1.5, .toneCount = 1},
                                              {.frequency = 1820.0F, .durationMs = 88.064, .toneCount = 320},
                                              {.frequency = 1500.0F, .durationMs = 1.5, .toneCount = 1},
                                              {.frequency = 2140.0F, .durationMs = 88.064, .toneCount = 320},
                                              {.frequency = 1200.0F, .durationMs = 9.0, .toneCount = 1},
                                              {.frequency = 1500.0F, .durationMs = 1.5, .toneCount = 1},
                                              {.frequency = 1660.0F, .durationMs = 88.064, .toneCount = 320}}},
            SequenceTestCase{
                .name         = "Robot36",
                .mode         = pisstv::SstvMode::Robot36,
                .rowColors    = {RED, BLUE},
                .expectedRuns = {{.frequency = 1200.0F, .durationMs = 9.0, .toneCount = 1},
                                 {.frequency = 1500.0F, .durationMs = 3.0, .toneCount = 1},
                                 {.frequency = toneOfLevel(81.477), .durationMs = 88.0, .toneCount = 320},
                                 {.frequency = 1500.0F, .durationMs = 4.5, .toneCount = 1},
                                 {.frequency = 1900.0F, .durationMs = 1.5, .toneCount = 1},
                                 {.frequency = toneOfLevel(174.890), .durationMs = 44.0, .toneCount = 320},
                                 {.frequency = 1200.0F, .durationMs = 9.0, .toneCount = 1},
                                 {.frequency = 1500.0F, .durationMs = 3.0, .toneCount = 1},
                                 {.frequency = toneOfLevel(40.964), .durationMs = 88.0, .toneCount = 320},
                                 {.frequency = 2300.0F, .durationMs = 4.5, .toneCount = 1},
                                 {.frequency = 1900.0F, .durationMs = 1.5, .toneCount = 1},
                                 {.frequency = toneOfLevel(165.099), .durationMs = 44.0, .toneCount = 320}}},
            SequenceTestCase{
                .name         = "Robot72",
                .mode         = pisstv::SstvMode::Robot72,
                .rowColors    = {RED},
                .expectedRuns = {{.frequency = 1200.0F, .durationMs = 9.0, .toneCount = 1},
                                 {.frequency = 1500.0F, .durationMs = 3.0, .toneCount = 1},
                                 {.frequency = toneOfLevel(81.477), .durationMs = 138.0, .toneCount = 320},
                                 {.frequency = 1500.0F, .durationMs = 4.5, .toneCount = 1},
                                 {.frequency = 1900.0F, .durationMs = 1.5, .toneCount = 1},
                                 {.frequency = toneOfLevel(239.993), .durationMs = 69.0, .toneCount = 320},
                                 {.frequency = 2300.0F, .durationMs = 4.5, .toneCount = 1},
                                 {.frequency = 1900.0F, .durationMs = 1.5, .toneCount = 1},
                                 {.frequency = toneOfLevel(90.206), .durationMs = 69.0, .toneCount = 320}}},
            SequenceTestCase{
                .name         = "Pd120",
                .mode         = pisstv::SstvMode::Pd120,
                .rowColors    = {RED, BLUE},
                .expectedRuns = {{.frequency = 1200.0F, .durationMs = 20.0, .toneCount = 1},
                                 {.frequency = 1500.0F, .durationMs = 2.08, .toneCount = 1},
                                 {.frequency = toneOfLevel(81.477), .durationMs = 121.6, .toneCount = 640},
                                 {.frequency = toneOfLevel(174.890), .durationMs = 121.6, .toneCount = 640},
                                 {.frequency = toneOfLevel(165.099), .durationMs = 121.6, .toneCount = 640},
                                 {.frequency = toneOfLevel(40.964), .durationMs = 121.6, .toneCount = 640}}},
        };
    }
}  // namespace

class SstvEncoderSequenceTest : public ::testing::TestWithParam<SequenceTestCase> {};

/**
 * @brief One pass of the timing sequence sends the sync pulses, porches and separators of the paper around the
 *        scans, every scan with one tone per pixel that share the scan time of its component.
 *
 * The colors of the rows tell the scans apart: the order of the components, the row a luma scan is taken from
 * and the two rows a color difference scan of Robot 36 and of the PD modes is averaged over.
 */
TEST_P(SstvEncoderSequenceTest, FollowsTheTimingSequenceOfThePaper) {
    const auto& testCase{GetParam()};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode)};
    std::vector<pisstv::Tone> tones;

    pisstv::appendSequence(mode, uniformRows(mode, testCase.rowColors), tones);

    const std::vector<ToneRun> runs{toneRuns(tones)};
    ASSERT_EQ(runs.size(), testCase.expectedRuns.size());
    for (std::size_t index{0}; index < runs.size(); ++index) {
        SCOPED_TRACE("run " + std::to_string(index));
        EXPECT_NEAR(runs[index].frequency, testCase.expectedRuns[index].frequency, SCAN_TOLERANCE_HZ);
        EXPECT_NEAR(runs[index].durationMs, testCase.expectedRuns[index].durationMs, SCAN_TOLERANCE_MS);
        EXPECT_EQ(runs[index].toneCount, testCase.expectedRuns[index].toneCount);
    }
}

INSTANTIATE_TEST_SUITE_P(ModeFamilies, SstvEncoderSequenceTest, ::testing::ValuesIn(makeSequenceTestCases()),
                         [](const ::testing::TestParamInfo<SequenceTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A scan sends the pixels of a row from the first to the last, every level of a color byte at its own
 *        frequency between 1500 Hz for 0 and 2300 Hz for 255.
 *
 * The green level of the pixels of a Martin M1 row counts up with the column and starts again behind 255, so the
 * 320 pixels carry all 256 levels. The green scan follows the sync pulse and the sync porch: tones 2 .. 321.
 */
TEST(SstvEncoderScanTest, SendsEveryLevelOfAColorByteAtItsFrequency) {
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1)};
    constexpr std::size_t greenScanStart{2};
    std::vector<uint8_t> row;
    for (int column{0}; column < mode.width; ++column) {
        row.insert(row.end(), {0, static_cast<uint8_t>(column % 256), 0});
    }
    std::vector<pisstv::Tone> tones;

    pisstv::appendSequence(mode, row, tones);

    ASSERT_GE(tones.size(), greenScanStart + static_cast<std::size_t>(mode.width));
    for (int column{0}; column < mode.width; ++column) {
        SCOPED_TRACE("column " + std::to_string(column));
        EXPECT_NEAR(tones[greenScanStart + static_cast<std::size_t>(column)].frequency,
                    toneOfLevel(column % 256),
                    SCAN_TOLERANCE_HZ);
    }
}

namespace {
    struct ColorTestCase {
        std::string_view name;
        Pixel color;
        double expectedLuma{};
        double expectedChromaRed{};
        double expectedChromaBlue{};
    };

    /**
     * @brief Render a ColorTestCase as its name and the expected levels for gtest listings and failure messages.
     */
    void PrintTo(const ColorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {Y=" << testCase.expectedLuma << ", R-Y=" << testCase.expectedChromaRed
            << ", B-Y=" << testCase.expectedChromaBlue << "}";
    }

    /**
     * @brief Black, white and the three primary colors with their levels by Appendix B of the paper:
     *
     *     Y  = 16.0 + (.003906 * ((65.738 * R) + (129.057 * G) + (25.064 * B)))
     *     RY = 128.0 + (.003906 * ((112.439 * R) + (-94.154 * G) + (-18.285 * B)))
     *     BY = 128.0 + (.003906 * ((-37.945 * R) + (-74.494 * G) + (112.439 * B)))
     *
     * Black and white leave both color differences at 128; a primary color brings one coefficient of every
     * equation into play, e.g. red Y = 16 + .003906 * 65.738 * 255 = 81.477. Rounded to whole levels they are the
     * levels of Recommendation ITU-R BT.601: black 16, white 235, red 81 / 240 / 90, green 145 / 34 / 54 and
     * blue 41 / 110 / 240.
     */
    std::vector<ColorTestCase> makeColorTestCases() {
        return {
            ColorTestCase{.name               = "Black",
                          .color              = BLACK,
                          .expectedLuma       = 16.0,
                          .expectedChromaRed  = 128.0,
                          .expectedChromaBlue = 128.0},
            ColorTestCase{.name               = "White",
                          .color              = WHITE,
                          .expectedLuma       = 234.986,
                          .expectedChromaRed  = 128.0,
                          .expectedChromaBlue = 128.0},
            ColorTestCase{.name               = "Red",
                          .color              = RED,
                          .expectedLuma       = 81.477,
                          .expectedChromaRed  = 239.993,
                          .expectedChromaBlue = 90.206},
            ColorTestCase{.name               = "Green",
                          .color              = GREEN,
                          .expectedLuma       = 144.545,
                          .expectedChromaRed  = 34.220,
                          .expectedChromaBlue = 53.802},
            ColorTestCase{.name               = "Blue",
                          .color              = BLUE,
                          .expectedLuma       = 40.964,
                          .expectedChromaRed  = 109.788,
                          .expectedChromaBlue = 239.993},
        };
    }
}  // namespace

class SstvEncoderColorTest : public ::testing::TestWithParam<ColorTestCase> {};

/**
 * @brief The Y, R-Y and B-Y scans carry the levels the equations of the paper give the color of the row.
 *
 * A Robot 72 line of one color is nine runs of tones: the luma scan is the third, the R-Y scan the sixth and the
 * B-Y scan the ninth.
 */
TEST_P(SstvEncoderColorTest, ScalesLumaAndColorDifferencesAsThePaper) {
    const auto& testCase{GetParam()};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::Robot72)};
    std::vector<pisstv::Tone> tones;

    pisstv::appendSequence(mode, uniformRows(mode, {testCase.color}), tones);

    const std::vector<ToneRun> runs{toneRuns(tones)};
    ASSERT_EQ(runs.size(), 9U);
    EXPECT_NEAR(runs[2].frequency, toneOfLevel(testCase.expectedLuma), SCAN_TOLERANCE_HZ);
    EXPECT_NEAR(runs[5].frequency, toneOfLevel(testCase.expectedChromaRed), SCAN_TOLERANCE_HZ);
    EXPECT_NEAR(runs[8].frequency, toneOfLevel(testCase.expectedChromaBlue), SCAN_TOLERANCE_HZ);
}

INSTANTIATE_TEST_SUITE_P(BlackWhiteAndPrimaries, SstvEncoderColorTest, ::testing::ValuesIn(makeColorTestCases()),
                         [](const ::testing::TestParamInfo<ColorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct RowsSizeTestCase {
        std::string_view name;
        pisstv::SstvMode mode{};
        std::size_t rowsSize{};
    };

    /**
     * @brief Render a RowsSizeTestCase as its name, mode and number of bytes for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RowsSizeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {mode=" << rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode).name
            << ", rowsSize=" << testCase.rowsSize << "}";
    }

    /**
     * @brief Numbers of bytes that are not the rows of one pass: a Martin M1 pass takes one row of 320 pixels,
     *        960 bytes; a Robot 36 pass two of them, 1920 bytes; a PD-120 pass two rows of 640 pixels, 3840 bytes.
     */
    std::vector<RowsSizeTestCase> makeRowsSizeTestCases() {
        return {
            RowsSizeTestCase{.name = "NoRow", .mode = pisstv::SstvMode::MartinM1, .rowsSize = 0},
            RowsSizeTestCase{.name = "RowOneByteShort", .mode = pisstv::SstvMode::MartinM1, .rowsSize = 959},
            RowsSizeTestCase{.name = "RowOneByteLong", .mode = pisstv::SstvMode::MartinM1, .rowsSize = 961},
            RowsSizeTestCase{.name = "TwoRowsForAModeOfOne", .mode = pisstv::SstvMode::MartinM1, .rowsSize = 1'920},
            RowsSizeTestCase{.name = "OneRowForAModeOfTwo", .mode = pisstv::SstvMode::Robot36, .rowsSize = 960},
            RowsSizeTestCase{.name = "RowsOfHalfTheWidth", .mode = pisstv::SstvMode::Pd120, .rowsSize = 1'920},
        };
    }
}  // namespace

class SstvEncoderRowsSizeTest : public ::testing::TestWithParam<RowsSizeTestCase> {};

/**
 * @brief Rows that are not the rows of one pass of the mode are refused.
 */
TEST_P(SstvEncoderRowsSizeTest, ThrowsOnRowsOfAnotherSize) {
    const auto& testCase{GetParam()};
    const std::vector<uint8_t> rows(testCase.rowsSize);
    std::vector<pisstv::Tone> tones;

    EXPECT_THROW(pisstv::appendSequence(rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.mode), rows, tones),
                 std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(WrongByteCounts, SstvEncoderRowsSizeTest, ::testing::ValuesIn(makeRowsSizeTestCases()),
                         [](const ::testing::TestParamInfo<RowsSizeTestCase>& info) {
                             return std::string{info.param.name};
                         });
