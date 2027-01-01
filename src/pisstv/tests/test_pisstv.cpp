/**
 * @file test_pisstv.cpp
 * @brief Unit tests for the command line and the picture size check of the slow-scan television (SSTV) transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "active_transmitter.h"
#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "cli_value_table.h"
#include "command_line.h"
#include "pisstv.h"
#include "pnm_reader.h"
#include "sstv_mode.h"

class PisstvParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the picture path of a command line are stored as given, without a
 *        diagnostic: stdin is not read.
 */
TEST_F(PisstvParseArgsTest, StoresTheFrequencyAndThePicturePath) {
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisstv::parseArgs, {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'230'000U);
    EXPECT_EQ(params.imagePath, "picture.ppm");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief --ppm is stored as the crystal error of the board for this transmission.
 *
 * -12.5 ppm tells the sign and the fraction from a value cut to a whole or a positive number.
 */
TEST_F(PisstvParseArgsTest, StoresTheCrystalError) {
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisstv::parseArgs, {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--ppm", "-12.5"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    ASSERT_TRUE(params.crystalError.has_value());
    EXPECT_DOUBLE_EQ(params.crystalError.value(), -12.5);
}

/**
 * @brief Without --mode and --loop the picture is sent once in the Martin M1 mode; without --ppm the crystal error
 *        stored for the board applies.
 */
TEST_F(PisstvParseArgsTest, DefaultsToASinglePictureInTheMartinM1Mode) {
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisstv::parseArgs, {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, pisstv::SstvMode::MartinM1);
    EXPECT_FALSE(params.loop);
    EXPECT_EQ(params.crystalError, std::nullopt);
}

/**
 * @brief --stdin takes the place of the picture path.
 */
TEST_F(PisstvParseArgsTest, TakesThePictureFromStdin) {
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{
        parseCommandLine(pisstv::parseArgs, {"pisstv", "--freq", "14.23e6", "--stdin"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the picture of a file to be sent again and again.
 */
TEST_F(PisstvParseArgsTest, StoresTheLoopRequestForAPictureFile) {
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisstv::parseArgs, {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--loop"}, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_TRUE(params.loop);
}

namespace {
    struct RefusedCommandLineTestCase {
        std::string_view name;
        std::vector<std::string> arguments;
        std::string_view expectedDiagnostic;
    };

    /**
     * @brief Render a RefusedCommandLineTestCase as its name and the text expected in the diagnostic for gtest
     *        listings and failure messages.
     */
    void PrintTo(const RefusedCommandLineTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedDiagnostic=" << testCase.expectedDiagnostic << "}";
    }

    /**
     * @brief Command lines the transmitter cannot run: without the frequency or with one that carries a unit, with a
     *        crystal error beyond 200 ppm or in hexadecimal, with no picture source or with both, with a picture that
     *        is no regular file, with a loop over stdin and with a mode outside the mode table.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pisstv", "--image", "picture.ppm"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pisstv", "--freq", "14.23MHz", "--image", "picture.ppm"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorBeyondTheCorrectedRange",
                .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--ppm", "200.5"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{
                .name               = "CrystalErrorInHexadecimal",
                .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--ppm", "0x10"},
                .expectedDiagnostic = "--ppm"},
            RefusedCommandLineTestCase{.name               = "NoPictureSource",
                                       .arguments          = {"pisstv", "--freq", "14.23e6"},
                                       .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{
                .name               = "FileAndStdin",
                .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--stdin"},
                .expectedDiagnostic = "--stdin"},
            RefusedCommandLineTestCase{.name               = "PictureThatIsADevice",
                                       .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "/dev/null"},
                                       .expectedDiagnostic = "--image"},
            RefusedCommandLineTestCase{.name               = "LoopOverStdin",
                                       .arguments          = {"pisstv", "--freq", "14.23e6", "--stdin", "--loop"},
                                       .expectedDiagnostic = "--loop"},
            RefusedCommandLineTestCase{
                .name               = "UnknownMode",
                .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--mode", "martin-m3"},
                .expectedDiagnostic = "--mode: martin-m3 not in {martin-m1,martin-m2,scottie-s1,scottie-s2,robot-36,"
                                      "robot-72,pd-90,pd-120,pd-180}"},
        };
    }
}  // namespace

class PisstvRefusedCommandLineTest : public CapturedStreamsMixin<::testing::TestWithParam<RefusedCommandLineTestCase>> {
};

/**
 * @brief A command line the transmitter cannot run is refused with a diagnostic that names the option at fault.
 */
TEST_P(PisstvRefusedCommandLineTest, NamesTheOptionAtFault) {
    const auto& testCase{GetParam()};
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(pisstv::parseArgs, testCase.arguments, params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(InvalidInputs, PisstvRefusedCommandLineTest,
                         ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct SstvModeTestCase {
        std::string_view name;
        std::string_view modeValue;
        pisstv::SstvMode expectedMode{};
    };

    /**
     * @brief Render an SstvModeTestCase as its name, the --mode value and the expected mode for gtest listings
     *        and failure messages.
     */
    void PrintTo(const SstvModeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedMode=" << rpitx::cli::rowOf(pisstv::SSTV_MODES, testCase.expectedMode).name << "}";
    }

    /**
     * @brief The nine --mode values, scottie-s2 in another letter case.
     */
    std::vector<SstvModeTestCase> makeSstvModeTestCases() {
        return {
            SstvModeTestCase{.name = "MartinM1", .modeValue = "martin-m1", .expectedMode = pisstv::SstvMode::MartinM1},
            SstvModeTestCase{.name = "MartinM2", .modeValue = "martin-m2", .expectedMode = pisstv::SstvMode::MartinM2},
            SstvModeTestCase{
                .name = "ScottieS1", .modeValue = "scottie-s1", .expectedMode = pisstv::SstvMode::ScottieS1},
            SstvModeTestCase{.name = "Robot36", .modeValue = "robot-36", .expectedMode = pisstv::SstvMode::Robot36},
            SstvModeTestCase{.name = "Robot72", .modeValue = "robot-72", .expectedMode = pisstv::SstvMode::Robot72},
            SstvModeTestCase{.name = "Pd90", .modeValue = "pd-90", .expectedMode = pisstv::SstvMode::Pd90},
            SstvModeTestCase{.name = "Pd120", .modeValue = "pd-120", .expectedMode = pisstv::SstvMode::Pd120},
            SstvModeTestCase{.name = "Pd180", .modeValue = "pd-180", .expectedMode = pisstv::SstvMode::Pd180},
            SstvModeTestCase{
                .name = "MixedCase", .modeValue = "Scottie-S2", .expectedMode = pisstv::SstvMode::ScottieS2},
        };
    }
}  // namespace

class PisstvModeTest : public ::testing::TestWithParam<SstvModeTestCase> {};

/**
 * @brief Every --mode value selects its mode of the mode table, whatever the case of its letters.
 */
TEST_P(PisstvModeTest, SelectsTheModeOfTheValue) {
    const auto& testCase{GetParam()};
    pisstv::SstvParameters params;

    const rpitx::cli::ParseResult result{parseCommandLine(
        pisstv::parseArgs,
        {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--mode", std::string{testCase.modeValue}},
        params)};

    EXPECT_EQ(result, rpitx::cli::ParseResult::Ok);
    EXPECT_EQ(params.mode, testCase.expectedMode);
}

INSTANTIATE_TEST_SUITE_P(TableEntries, PisstvModeTest, ::testing::ValuesIn(makeSstvModeTestCases()),
                         [](const ::testing::TestParamInfo<SstvModeTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Header of a binary PPM picture of width x height pixels.
     */
    std::string pictureHeader(int width, int height) {
        return "P6\n" + std::to_string(width) + " " + std::to_string(height) + "\n255\n";
    }

    /**
     * @brief Binary PPM picture of width x height black pixels.
     */
    std::string blackPicture(int width, int height) {
        return pictureHeader(width, height) +
               std::string(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3, '\0');
    }

    /**
     * @brief Reader of PPM pictures held in memory; seekable tells whether the input can be rewound.
     */
    rpitx::image::PnmReader readerOf(std::string pictures, bool seekable) {
        return rpitx::image::PnmReader{
            std::make_unique<std::istringstream>(std::move(pictures)), rpitx::image::PnmFormat::Pixmap, seekable, ""};
    }
}  // namespace

class PisstvPictureHeaderTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A picture of the picture size of the mode is accepted without a diagnostic.
 */
TEST_F(PisstvPictureHeaderTest, AcceptsAPictureOfThePictureSizeOfTheMode) {
    constexpr bool seekable{true};
    rpitx::image::PnmReader reader{readerOf(pictureHeader(320, 256), seekable)};

    const rpitx::image::PnmReadStatus status{
        pisstv::readPictureHeader(reader, rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1))};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Ok);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief The end of the input is reported as such, without a diagnostic.
 */
TEST_F(PisstvPictureHeaderTest, ReportsTheEndOfTheInput) {
    constexpr bool seekable{true};
    rpitx::image::PnmReader reader{readerOf("", seekable)};

    const rpitx::image::PnmReadStatus status{
        pisstv::readPictureHeader(reader, rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1))};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::End);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A header the reader refuses, here that of a graymap, is reported with the pisstv prefix and the
 *        diagnostic of the reader.
 */
TEST_F(PisstvPictureHeaderTest, ReportsAHeaderTheReaderRefuses) {
    constexpr bool seekable{true};
    rpitx::image::PnmReader reader{readerOf("P5\n320 256\n255\n", seekable)};

    const rpitx::image::PnmReadStatus status{
        pisstv::readPictureHeader(reader, rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1))};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Error);
    EXPECT_EQ(capturedStderr(), "[ERROR] pisstv: " + std::string{reader.lastError()} + "\n");
}

namespace {
    struct PictureSizeTestCase {
        std::string_view name;
        int width{};
        int height{};
        std::string_view expectedSize;
    };

    /**
     * @brief Render a PictureSizeTestCase as its name and the picture size for gtest listings and failure
     *        messages.
     */
    void PrintTo(const PictureSizeTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {size=" << testCase.expectedSize << "}";
    }

    /**
     * @brief Pictures that differ from the 320x256 pixels of Martin M1 in one dimension.
     */
    std::vector<PictureSizeTestCase> makePictureSizeTestCases() {
        return {
            PictureSizeTestCase{.name = "Narrower", .width = 319, .height = 256, .expectedSize = "319x256"},
            PictureSizeTestCase{.name = "Wider", .width = 321, .height = 256, .expectedSize = "321x256"},
            PictureSizeTestCase{.name = "Shorter", .width = 320, .height = 240, .expectedSize = "320x240"},
            PictureSizeTestCase{.name = "Taller", .width = 320, .height = 257, .expectedSize = "320x257"},
        };
    }
}  // namespace

class PisstvPictureSizeTest : public CapturedStreamsMixin<::testing::TestWithParam<PictureSizeTestCase>> {};

/**
 * @brief A picture of another size than the picture size of the mode is refused with a diagnostic that names
 *        both sizes: a mode sends pictures of its own size only.
 */
TEST_P(PisstvPictureSizeTest, RefusesAPictureOfAnotherSize) {
    const auto& testCase{GetParam()};
    constexpr bool seekable{true};
    rpitx::image::PnmReader reader{readerOf(pictureHeader(testCase.width, testCase.height), seekable)};

    const rpitx::image::PnmReadStatus status{
        pisstv::readPictureHeader(reader, rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1))};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Error);
    EXPECT_NE(capturedStderr().find(testCase.expectedSize), std::string::npos);
    EXPECT_NE(capturedStderr().find("320x256"), std::string::npos);
}

INSTANTIATE_TEST_SUITE_P(OneDimensionOff, PisstvPictureSizeTest, ::testing::ValuesIn(makePictureSizeTestCases()),
                         [](const ::testing::TestParamInfo<PictureSizeTestCase>& info) {
                             return std::string{info.param.name};
                         });

class PisstvNextPictureHeaderTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The picture that follows in the input is the next one.
 */
TEST_F(PisstvNextPictureHeaderTest, ReadsTheHeaderOfThePictureThatFollows) {
    constexpr bool seekable{false};
    constexpr bool loop{false};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1)};
    rpitx::image::PnmReader reader{readerOf(blackPicture(320, 256) + blackPicture(320, 256), seekable)};
    ASSERT_EQ(pisstv::readPictureHeader(reader, mode), rpitx::image::PnmReadStatus::Ok);

    const rpitx::image::PnmReadStatus status{pisstv::readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Ok);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief An input that is not looped ends behind its last picture, without a diagnostic.
 */
TEST_F(PisstvNextPictureHeaderTest, EndsBehindTheLastPictureOfAnInputThatIsNotLooped) {
    constexpr bool seekable{true};
    constexpr bool loop{false};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1)};
    rpitx::image::PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(pisstv::readPictureHeader(reader, mode), rpitx::image::PnmReadStatus::Ok);

    const rpitx::image::PnmReadStatus status{pisstv::readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::End);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A looped input starts again with its first picture behind the last one: all 256 rows are pending again.
 */
TEST_F(PisstvNextPictureHeaderTest, StartsALoopedInputAgainBehindItsLastPicture) {
    constexpr bool seekable{true};
    constexpr bool loop{true};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1)};
    rpitx::image::PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(pisstv::readPictureHeader(reader, mode), rpitx::image::PnmReadStatus::Ok);

    const rpitx::image::PnmReadStatus status{pisstv::readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Ok);
    EXPECT_EQ(reader.rowsRemaining(), 256);
}

/**
 * @brief A looped input that cannot be rewound is an error behind its last picture, not the end of the input.
 *
 * The transmitter refuses to loop such an input before it reads a picture, so only the status is checked.
 */
TEST_F(PisstvNextPictureHeaderTest, RefusesALoopedInputThatCannotBeRewound) {
    constexpr bool seekable{false};
    constexpr bool loop{true};
    const pisstv::SstvModeSpec mode{rpitx::cli::rowOf(pisstv::SSTV_MODES, pisstv::SstvMode::MartinM1)};
    rpitx::image::PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(pisstv::readPictureHeader(reader, mode), rpitx::image::PnmReadStatus::Ok);

    const rpitx::image::PnmReadStatus status{pisstv::readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, rpitx::image::PnmReadStatus::Error);
}

class PisstvRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PisstvRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine(pisstv::run, {"pisstv", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before the start-up line.
 *
 * Stdout, where the start-up line goes, stays empty, and stderr holds a single [ERROR]: nothing ran behind
 * the refusal.
 */
TEST_F(PisstvRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine(pisstv::run, {"pisstv"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}

/**
 * @brief run refuses to start without the transmitter lock: it throws ahead of the start-up line, and main prints the
 *        reason.
 *
 * As root the stand-in for an active transmitter holds the lock; without root rights the lock file cannot be opened.
 * No board can generate a carrier of 1 Hz, so even a run without the lock would transmit nothing.
 */
TEST_F(PisstvRunTest, RefusesToStartWithoutTheTransmitterLock) {
    const ActiveTransmitter activeTransmitter;

    EXPECT_THROW(runCommandLine(pisstv::run, {"pisstv", "--freq", "1", "--image", "picture.ppm"}), std::runtime_error);
    EXPECT_TRUE(capturedStdout().empty());
}
