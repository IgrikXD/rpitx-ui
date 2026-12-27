/**
 * @file test_crystal_correction.cpp
 * @brief Unit tests for rpitx::clock::readCrystalError and rpitx::clock::applyCrystalError.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>
#include <librpitx/librpitx.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <ostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "crystal_correction.h"

namespace {
    /**
     * @brief Reads the clock correction of librpitx, which the clocks of a process share.
     */
    struct ClockCorrectionProbe : clkgpio {
        [[nodiscard]] static double correctionPpm() noexcept {
            return clk_ppm;
        }
    };

    /**
     * @brief Creates a fresh directory for the crystal error file of every test and removes it afterwards.
     */
    template <typename Base>
    class CrystalErrorFileMixin : public Base {
    protected:
        void SetUp() override {
            std::random_device randomDevice;
            directory_ = std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()));
            ASSERT_TRUE(std::filesystem::create_directory(directory_));
        }

        void TearDown() override {
            std::error_code removeError;
            std::filesystem::remove_all(directory_, removeError);
        }

        /**
         * @brief Path of the crystal error file of the test, written with the given content; without a content the
         *        file does not exist.
         */
        [[nodiscard]] std::string crystalErrorFile(std::optional<std::string_view> content) const {
            const auto path{directory_ / "crystal-ppm"};
            if (content != std::nullopt) {
                std::ofstream{path, std::ios::binary} << content.value();
            }
            return path.string();
        }

    private:
        std::filesystem::path directory_;
    };
}  // namespace

namespace {
    struct StoredCrystalErrorTestCase {
        std::string_view name;
        std::optional<std::string_view> content;  ///< std::nullopt for a board without the file.
        double expectedPpm{};
    };

    /**
     * @brief Render a StoredCrystalErrorTestCase as its name and the expected crystal error for gtest listings
     *        and failure messages.
     */
    void PrintTo(const StoredCrystalErrorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedPpm=" << testCase.expectedPpm << "}";
    }

    /**
     * @brief Files as echo, an editor or another system leave them: the number with and without a line end, with
     *        the line end of another system, with blanks around it and with empty lines in front of and behind it;
     *        and a board without the file, which has no crystal error stored.
     */
    std::vector<StoredCrystalErrorTestCase> makeStoredCrystalErrorTestCases() {
        return {
            StoredCrystalErrorTestCase{.name = "NumberWithALineEnd", .content = "10.4\n", .expectedPpm = 10.4},
            StoredCrystalErrorTestCase{.name = "NumberWithoutALineEnd", .content = "-32.5", .expectedPpm = -32.5},
            StoredCrystalErrorTestCase{.name = "LineEndOfAnotherSystem", .content = "10.4\r\n", .expectedPpm = 10.4},
            StoredCrystalErrorTestCase{.name = "BlanksAroundTheNumber", .content = " \t3 \n", .expectedPpm = 3.0},
            StoredCrystalErrorTestCase{
                .name = "EmptyLineInFrontOfTheNumber", .content = "\n10.4\n", .expectedPpm = 10.4},
            StoredCrystalErrorTestCase{.name = "EmptyLinesBehindTheNumber", .content = "10.4\n\n", .expectedPpm = 10.4},
            StoredCrystalErrorTestCase{.name = "NoFile", .content = std::nullopt, .expectedPpm = 0.0},
        };
    }
}  // namespace

class ReadCrystalErrorTest : public CrystalErrorFileMixin<::testing::TestWithParam<StoredCrystalErrorTestCase>> {};

/**
 * @brief The number a file holds is returned as the crystal error of the board, and 0 ppm without the file.
 */
TEST_P(ReadCrystalErrorTest, ReturnsTheStoredCrystalError) {
    const auto& testCase{GetParam()};

    const double crystalError{rpitx::clock::readCrystalError(crystalErrorFile(testCase.content))};

    EXPECT_DOUBLE_EQ(crystalError, testCase.expectedPpm);
}

INSTANTIATE_TEST_SUITE_P(FileContents, ReadCrystalErrorTest, ::testing::ValuesIn(makeStoredCrystalErrorTestCases()),
                         [](const ::testing::TestParamInfo<StoredCrystalErrorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct DamagedCrystalErrorFileTestCase {
        std::string_view name;
        std::string_view content;
    };

    /**
     * @brief Render a DamagedCrystalErrorFileTestCase as its name for gtest listings and failure messages.
     */
    void PrintTo(const DamagedCrystalErrorFileTestCase& testCase, std::ostream* os) {
        *os << testCase.name;
    }

    /**
     * @brief Files that hold no crystal error: nothing at all, white space alone, a text, a number with a unit, a
     *        number beyond the 200 ppm the transmitters correct, and a number with another one on the next line.
     */
    std::vector<DamagedCrystalErrorFileTestCase> makeDamagedCrystalErrorFileTestCases() {
        return {
            DamagedCrystalErrorFileTestCase{.name = "EmptyFile", .content = ""},
            DamagedCrystalErrorFileTestCase{.name = "WhiteSpaceAlone", .content = " \n"},
            DamagedCrystalErrorFileTestCase{.name = "NotANumber", .content = "fast\n"},
            DamagedCrystalErrorFileTestCase{.name = "NumberWithAUnit", .content = "10.4 ppm\n"},
            DamagedCrystalErrorFileTestCase{.name = "BeyondTheCorrectedRange", .content = "250\n"},
            DamagedCrystalErrorFileTestCase{.name = "SecondNumber", .content = "10.4\n3\n"},
        };
    }
}  // namespace

class ReadCrystalErrorRejectionTest
    : public CrystalErrorFileMixin<::testing::TestWithParam<DamagedCrystalErrorFileTestCase>> {};

/**
 * @brief A file that holds anything but one crystal error is refused with an exception that names the file and the
 *        range, so that the diagnostic of a transmitter says what to fix.
 */
TEST_P(ReadCrystalErrorRejectionTest, ThrowsWithTheFileAndTheRange) {
    const auto& testCase{GetParam()};
    const std::string file{crystalErrorFile(testCase.content)};

    try {
        [[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(file)};
        FAIL() << "the file was read as a crystal error";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string{error.what()}.find("the crystal error file " + file +
                                                 " must hold one decimal number within [-200, 200] ppm"),
                  std::string::npos)
            << error.what();
    }
}

INSTANTIATE_TEST_SUITE_P(DamagedFiles, ReadCrystalErrorRejectionTest,
                         ::testing::ValuesIn(makeDamagedCrystalErrorFileTestCases()),
                         [](const ::testing::TestParamInfo<DamagedCrystalErrorFileTestCase>& info) {
                             return std::string{info.param.name};
                         });

class ReadCrystalErrorOpenFailureTest : public CrystalErrorFileMixin<::testing::Test> {};

/**
 * @brief A crystal error file that cannot be opened for another reason than its absence is refused with that
 *        reason, not taken for 0 ppm.
 *
 * A path that leads through a regular file cannot be opened, whatever the rights of the user.
 */
TEST_F(ReadCrystalErrorOpenFailureTest, ThrowsWithTheReasonOfTheSystem) {
    const std::string file{crystalErrorFile("10.4\n") + "/crystal-ppm"};

    try {
        [[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(file)};
        FAIL() << "a path through a regular file was read as a crystal error file";
    } catch (const std::system_error& error) {
        EXPECT_EQ(error.code(), std::errc::not_a_directory);
        EXPECT_NE(std::string{error.what()}.find("cannot open the crystal error file " + file), std::string::npos)
            << error.what();
    }
}

class ReadCrystalErrorReadFailureTest : public CrystalErrorFileMixin<::testing::Test> {};

/**
 * @brief A crystal error file that opens and cannot be read is refused with the reason of the system, not taken for
 *        a file without a number.
 *
 * A directory opens for reading, and every read of it fails.
 */
TEST_F(ReadCrystalErrorReadFailureTest, ThrowsWithTheReasonOfTheSystem) {
    const std::string file{crystalErrorFile(std::nullopt)};
    ASSERT_TRUE(std::filesystem::create_directory(file));

    try {
        [[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(file)};
        FAIL() << "a directory was read as a crystal error file";
    } catch (const std::system_error& error) {
        EXPECT_EQ(error.code(), std::errc::is_a_directory);
        EXPECT_NE(std::string{error.what()}.find("cannot read the crystal error file " + file), std::string::npos)
            << error.what();
    }
}

namespace {
    struct CrystalErrorSourceTestCase {
        std::string_view name;
        std::optional<double> crystalError;      ///< Crystal error of the transmission, std::nullopt without --ppm.
        std::optional<std::string_view> stored;  ///< Content of the file of the board, std::nullopt without the file.
        double expectedPpm{};
    };

    /**
     * @brief Render a CrystalErrorSourceTestCase as its name and the expected crystal error for gtest listings and
     *        failure messages.
     */
    void PrintTo(const CrystalErrorSourceTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {expectedPpm=" << testCase.expectedPpm << "}";
    }

    /**
     * @brief The sources of a crystal error: the transmission ahead of the file, the file without one of the
     *        transmission, neither of them, and the transmission beside a file that holds no crystal error and
     *        that a read would refuse.
     */
    std::vector<CrystalErrorSourceTestCase> makeCrystalErrorSourceTestCases() {
        return {
            CrystalErrorSourceTestCase{
                .name = "TransmissionAheadOfTheFile", .crystalError = 12.5, .stored = "-30\n", .expectedPpm = 12.5},
            CrystalErrorSourceTestCase{.name         = "FileWithoutOneOfTheTransmission",
                                       .crystalError = std::nullopt,
                                       .stored       = "-30\n",
                                       .expectedPpm  = -30.0},
            CrystalErrorSourceTestCase{
                .name = "NeitherOfThem", .crystalError = std::nullopt, .stored = std::nullopt, .expectedPpm = 0.0},
            CrystalErrorSourceTestCase{.name         = "TransmissionBesideADamagedFile",
                                       .crystalError = -3.5,
                                       .stored       = "fast\n",
                                       .expectedPpm  = -3.5},
        };
    }
}  // namespace

class ApplyCrystalErrorTest : public CrystalErrorFileMixin<::testing::TestWithParam<CrystalErrorSourceTestCase>> {};

/**
 * @brief The crystal error of the transmission is applied, else the one stored for the board, else none, and
 *        librpitx is given it with the other sign.
 *
 * librpitx divides by the crystal frequency times (1 - correction): a crystal that runs 12.5 ppm fast has to be
 * given as -12.5, or the carrier would move away from the requested frequency by twice the error. Every case follows
 * a transmission of the same process that was corrected for another crystal error, which must not stay in effect.
 */
TEST_P(ApplyCrystalErrorTest, CorrectsTheClocksForTheCrystalErrorOfItsSource) {
    const auto& testCase{GetParam()};
    const std::string file{crystalErrorFile(testCase.stored)};
    [[maybe_unused]] const double earlierCrystalError{rpitx::clock::applyCrystalError(77.0, file)};

    const double applied{rpitx::clock::applyCrystalError(testCase.crystalError, file)};

    EXPECT_DOUBLE_EQ(applied, testCase.expectedPpm);
    EXPECT_DOUBLE_EQ(ClockCorrectionProbe::correctionPpm(), -testCase.expectedPpm);
}

INSTANTIATE_TEST_SUITE_P(Sources, ApplyCrystalErrorTest, ::testing::ValuesIn(makeCrystalErrorSourceTestCases()),
                         [](const ::testing::TestParamInfo<CrystalErrorSourceTestCase>& info) {
                             return std::string{info.param.name};
                         });

class ApplyCrystalErrorRejectionTest : public CrystalErrorFileMixin<::testing::Test> {};

/**
 * @brief Without a crystal error of the transmission, a file that holds no crystal error is refused, not taken for
 *        0 ppm.
 */
TEST_F(ApplyCrystalErrorRejectionTest, ThrowsForADamagedFileWithoutACrystalErrorOfTheTransmission) {
    const std::string file{crystalErrorFile("fast\n")};

    EXPECT_THROW(
        { [[maybe_unused]] const double applied{rpitx::clock::applyCrystalError(std::nullopt, file)}; },
        std::runtime_error);
}
