/**
 * @file test_pisstv.cpp
 * @brief Unit tests for the command line and the picture size check of the slow-scan television transmitter.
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
#include <memory>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "captured_streams_mixin.h"
#include "cli_parse_result.h"
#include "pisstv.h"
#include "pnm_reader.h"
#include "sstv_mode.h"

namespace {
    using pisstv::readNextPictureHeader;
    using pisstv::readPictureHeader;
    using pisstv::SSTV_MODES;
    using pisstv::SstvMode;
    using pisstv::SstvParameters;
    using rpitx::cli::ParseResult;
    using rpitx::image::PnmFormat;
    using rpitx::image::PnmReader;
    using rpitx::image::PnmReadStatus;

    /**
     * @brief Project arguments onto the `char* argv[]` contract of main; arguments has to outlive the result.
     */
    std::vector<char*> toArgv(std::vector<std::string>& arguments) {
        std::vector<char*> argv;
        argv.reserve(arguments.size());
        for (auto& argument: arguments) {
            argv.push_back(argument.data());
        }
        return argv;
    }

    /**
     * @brief Drive parseArgs with an inline argument list.
     */
    ParseResult parseCommandLine(std::vector<std::string> arguments, SstvParameters& params) {
        auto argv{toArgv(arguments)};
        return pisstv::parseArgs(static_cast<int>(argv.size()), argv.data(), params);
    }

    /**
     * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
     */
    std::string_view diagnosticOf(std::string_view capturedStderr) {
        return capturedStderr.substr(0, capturedStderr.find('\n'));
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

class PisstvParseArgsTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief The carrier frequency and the picture path of a command line are stored as given.
 */
TEST_F(PisstvParseArgsTest, StoresTheFrequencyAndThePicturePath) {
    SstvParameters params;

    const ParseResult result{parseCommandLine({"pisstv", "--freq", "14.23e6", "--image", "picture.ppm"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.transmissionFrequency, 14'230'000U);
    EXPECT_EQ(params.imagePath, "picture.ppm");
    EXPECT_FALSE(params.useStdin);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief Without --mode and --loop the picture is sent once in the Martin M1 mode.
 */
TEST_F(PisstvParseArgsTest, DefaultsToASinglePictureInTheMartinM1Mode) {
    SstvParameters params;

    const ParseResult result{parseCommandLine({"pisstv", "--freq", "14.23e6", "--image", "picture.ppm"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode->name, "martin-m1");
    EXPECT_FALSE(params.loop);
}

/**
 * @brief --stdin takes the place of the picture path.
 */
TEST_F(PisstvParseArgsTest, TakesThePictureFromStdin) {
    SstvParameters params;

    const ParseResult result{parseCommandLine({"pisstv", "--freq", "14.23e6", "--stdin"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_TRUE(params.useStdin);
}

/**
 * @brief --loop asks for the picture of a file to be sent again and again.
 */
TEST_F(PisstvParseArgsTest, StoresTheLoopRequestForAPictureFile) {
    SstvParameters params;

    const ParseResult result{
        parseCommandLine({"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--loop"}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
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
     * @brief Command lines the transmitter cannot run: without the frequency or with one that is no number of
     *        hertz, with no picture source or with both, with a picture that is no file, with a loop over stdin
     *        and with a mode outside the mode table.
     */
    std::vector<RefusedCommandLineTestCase> makeRefusedCommandLineTestCases() {
        return {
            RefusedCommandLineTestCase{.name               = "MissingFrequency",
                                       .arguments          = {"pisstv", "--image", "picture.ppm"},
                                       .expectedDiagnostic = "--freq"},
            RefusedCommandLineTestCase{.name               = "FrequencyWithAUnit",
                                       .arguments          = {"pisstv", "--freq", "14.23MHz", "--image", "picture.ppm"},
                                       .expectedDiagnostic = "--freq"},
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
                .name               = "ModeOutsideTheModeTable",
                .arguments          = {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--mode", "martin-m3"},
                .expectedDiagnostic = "--mode"},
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
    SstvParameters params;

    const ParseResult result{parseCommandLine(testCase.arguments, params)};

    EXPECT_EQ(result, ParseResult::Error);
    EXPECT_NE(diagnosticOf(capturedStderr()).find(testCase.expectedDiagnostic), std::string_view::npos);
}

INSTANTIATE_TEST_SUITE_P(Refusals, PisstvRefusedCommandLineTest, ::testing::ValuesIn(makeRefusedCommandLineTestCases()),
                         [](const ::testing::TestParamInfo<RefusedCommandLineTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ModeOptionTestCase {
        std::string_view name;
        std::string_view modeValue;
        std::string_view expectedModeName;
    };

    /**
     * @brief Render a ModeOptionTestCase as its name, the --mode value and the expected mode for gtest listings
     *        and failure messages.
     */
    void PrintTo(const ModeOptionTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {modeValue=" << testCase.modeValue
            << ", expectedModeName=" << testCase.expectedModeName << "}";
    }

    /**
     * @brief The nine --mode values, and two of them in another letter case.
     */
    std::vector<ModeOptionTestCase> makeModeOptionTestCases() {
        return {
            ModeOptionTestCase{.name = "MartinM1", .modeValue = "martin-m1", .expectedModeName = "martin-m1"},
            ModeOptionTestCase{.name = "MartinM2", .modeValue = "martin-m2", .expectedModeName = "martin-m2"},
            ModeOptionTestCase{.name = "ScottieS1", .modeValue = "scottie-s1", .expectedModeName = "scottie-s1"},
            ModeOptionTestCase{.name = "ScottieS2", .modeValue = "scottie-s2", .expectedModeName = "scottie-s2"},
            ModeOptionTestCase{.name = "Robot36", .modeValue = "robot-36", .expectedModeName = "robot-36"},
            ModeOptionTestCase{.name = "Robot72", .modeValue = "robot-72", .expectedModeName = "robot-72"},
            ModeOptionTestCase{.name = "Pd90", .modeValue = "pd-90", .expectedModeName = "pd-90"},
            ModeOptionTestCase{.name = "Pd120", .modeValue = "pd-120", .expectedModeName = "pd-120"},
            ModeOptionTestCase{.name = "Pd180", .modeValue = "pd-180", .expectedModeName = "pd-180"},
            ModeOptionTestCase{.name = "UpperCase", .modeValue = "PD-120", .expectedModeName = "pd-120"},
            ModeOptionTestCase{.name = "MixedCase", .modeValue = "Scottie-S2", .expectedModeName = "scottie-s2"},
        };
    }
}  // namespace

class PisstvModeOptionTest : public ::testing::TestWithParam<ModeOptionTestCase> {};

/**
 * @brief Every --mode value selects its mode of the mode table, whatever the case of its letters.
 */
TEST_P(PisstvModeOptionTest, SelectsTheModeOfTheModeTable) {
    const auto& testCase{GetParam()};
    SstvParameters params;

    const ParseResult result{parseCommandLine(
        {"pisstv", "--freq", "14.23e6", "--image", "picture.ppm", "--mode", std::string{testCase.modeValue}}, params)};

    EXPECT_EQ(result, ParseResult::Ok);
    EXPECT_EQ(params.mode, &modeNamed(testCase.expectedModeName));
}

INSTANTIATE_TEST_SUITE_P(ModeTable, PisstvModeOptionTest, ::testing::ValuesIn(makeModeOptionTestCases()),
                         [](const ::testing::TestParamInfo<ModeOptionTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Binary PPM picture of width x height black pixels.
     */
    std::string blackPicture(int width, int height) {
        return "P6\n" + std::to_string(width) + " " + std::to_string(height) + "\n255\n" +
               std::string(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3, '\0');
    }

    /**
     * @brief Reader of PPM pictures held in memory; seekable tells whether the input can be rewound.
     */
    PnmReader readerOf(std::string pictures, bool seekable) {
        return PnmReader{std::make_unique<std::istringstream>(std::move(pictures)), PnmFormat::Pixmap, seekable, ""};
    }
}  // namespace

class PisstvPictureHeaderTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A picture of the picture size of the mode is accepted without a diagnostic.
 */
TEST_F(PisstvPictureHeaderTest, AcceptsAPictureOfThePictureSizeOfTheMode) {
    constexpr bool seekable{true};
    PnmReader reader{readerOf(blackPicture(320, 256), seekable)};

    const PnmReadStatus status{readPictureHeader(reader, modeNamed("martin-m1"))};

    EXPECT_EQ(status, PnmReadStatus::Ok);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief The end of the input is reported as such, without a diagnostic.
 */
TEST_F(PisstvPictureHeaderTest, ReportsTheEndOfTheInput) {
    constexpr bool seekable{true};
    PnmReader reader{readerOf("", seekable)};

    const PnmReadStatus status{readPictureHeader(reader, modeNamed("martin-m1"))};

    EXPECT_EQ(status, PnmReadStatus::End);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief An input that is not a PPM picture is refused with a diagnostic that names the format: a graymap has
 *        no colors to send.
 */
TEST_F(PisstvPictureHeaderTest, RefusesAnInputThatIsNotAPixmap) {
    constexpr bool seekable{true};
    PnmReader reader{readerOf("P5\n320 256\n255\n", seekable)};

    const PnmReadStatus status{readPictureHeader(reader, modeNamed("martin-m1"))};

    EXPECT_EQ(status, PnmReadStatus::Error);
    EXPECT_TRUE(capturedStderr().starts_with("[ERROR] pisstv: "));
    EXPECT_NE(capturedStderr().find("PPM"), std::string::npos);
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
     * @brief Pictures that differ from the 320x256 pixels of Martin M1 in one dimension, and the picture of the
     *        PD-120 mode that differs in both.
     */
    std::vector<PictureSizeTestCase> makePictureSizeTestCases() {
        return {
            PictureSizeTestCase{.name = "Narrower", .width = 319, .height = 256, .expectedSize = "319x256"},
            PictureSizeTestCase{.name = "Wider", .width = 321, .height = 256, .expectedSize = "321x256"},
            PictureSizeTestCase{.name = "Shorter", .width = 320, .height = 240, .expectedSize = "320x240"},
            PictureSizeTestCase{.name = "Taller", .width = 320, .height = 257, .expectedSize = "320x257"},
            PictureSizeTestCase{.name = "PictureOfPd120", .width = 640, .height = 496, .expectedSize = "640x496"},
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
    PnmReader reader{readerOf(blackPicture(testCase.width, testCase.height), seekable)};

    const PnmReadStatus status{readPictureHeader(reader, modeNamed("martin-m1"))};

    EXPECT_EQ(status, PnmReadStatus::Error);
    EXPECT_NE(capturedStderr().find(testCase.expectedSize), std::string::npos);
    EXPECT_NE(capturedStderr().find("320x256"), std::string::npos);
}

INSTANTIATE_TEST_SUITE_P(PictureSizes, PisstvPictureSizeTest, ::testing::ValuesIn(makePictureSizeTestCases()),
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
    const SstvMode& mode{modeNamed("martin-m1")};
    PnmReader reader{readerOf(blackPicture(320, 256) + blackPicture(320, 256), seekable)};
    ASSERT_EQ(readPictureHeader(reader, mode), PnmReadStatus::Ok);

    const PnmReadStatus status{readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, PnmReadStatus::Ok);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief An input that is not looped ends behind its last picture, without a diagnostic.
 */
TEST_F(PisstvNextPictureHeaderTest, EndsBehindTheLastPictureOfAnInputThatIsNotLooped) {
    constexpr bool seekable{true};
    constexpr bool loop{false};
    const SstvMode& mode{modeNamed("martin-m1")};
    PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(readPictureHeader(reader, mode), PnmReadStatus::Ok);

    const PnmReadStatus status{readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, PnmReadStatus::End);
    EXPECT_TRUE(capturedStderr().empty());
}

/**
 * @brief A looped input starts again with its first picture behind the last one: all 256 rows are pending again.
 */
TEST_F(PisstvNextPictureHeaderTest, StartsALoopedInputAgainBehindItsLastPicture) {
    constexpr bool seekable{true};
    constexpr bool loop{true};
    const SstvMode& mode{modeNamed("martin-m1")};
    PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(readPictureHeader(reader, mode), PnmReadStatus::Ok);

    const PnmReadStatus status{readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, PnmReadStatus::Ok);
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
    const SstvMode& mode{modeNamed("martin-m1")};
    PnmReader reader{readerOf(blackPicture(320, 256), seekable)};
    ASSERT_EQ(readPictureHeader(reader, mode), PnmReadStatus::Ok);

    const PnmReadStatus status{readNextPictureHeader(reader, mode, loop)};

    EXPECT_EQ(status, PnmReadStatus::Error);
}

namespace {
    /**
     * @brief Drive run with an inline argument list that ends it before the transmission is set up.
     */
    int runCommandLine(std::vector<std::string> arguments) {
        auto argv{toArgv(arguments)};
        return pisstv::run(static_cast<int>(argv.size()), argv.data());
    }
}  // namespace

class PisstvRunTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A help request ends run with status 0 and the help on stdout.
 */
TEST_F(PisstvRunTest, ReturnsZeroForAHelpRequest) {
    const int status{runCommandLine({"pisstv", "--help"})};

    EXPECT_EQ(status, 0);
    EXPECT_NE(capturedStdout().find("Usage:"), std::string::npos);
}

/**
 * @brief A command line that parseArgs refuses ends run with status 1 before anything is printed on stdout.
 *
 * Nothing is printed on stdout, where the start-up line goes right before the transmission is set up, and
 * the diagnostic of the refusal is the only one on stderr: nothing ran behind it.
 */
TEST_F(PisstvRunTest, ReturnsOneForARefusedCommandLine) {
    const int status{runCommandLine({"pisstv"})};

    EXPECT_EQ(status, 1);
    EXPECT_TRUE(capturedStdout().empty());
    EXPECT_EQ(capturedStderr().rfind("[ERROR]"), 0U);
}
