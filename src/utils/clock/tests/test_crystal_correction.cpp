/**
 * @file test_crystal_correction.cpp
 * @brief Unit tests for rpitx::clock::readCrystalError and rpitx::clock::applyCrystalError.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 22.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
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
         * @brief Path of the crystal error file of the test, which does not exist until fileWith() writes it.
         */
        [[nodiscard]] std::filesystem::path missingFile() const {
            return directory_ / "crystal-ppm";
        }

        /**
         * @brief Path of the crystal error file of the test, written with the given content.
         */
        [[nodiscard]] std::filesystem::path fileWith(std::string_view content) const {
            const auto path{missingFile()};
            std::ofstream{path, std::ios::binary} << content;
            return path;
        }

    private:
        std::filesystem::path directory_;
    };
}  // namespace

namespace {
    struct StoredCrystalErrorTestCase {
        std::string_view name;
        std::string_view content;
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
     *        the line end of another system, with blanks around it and with empty lines in front of and behind it.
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
        };
    }
}  // namespace

class ReadCrystalErrorTest : public CrystalErrorFileMixin<::testing::TestWithParam<StoredCrystalErrorTestCase>> {};

/**
 * @brief The number a file holds is returned as the crystal error of the board.
 */
TEST_P(ReadCrystalErrorTest, ReturnsTheStoredCrystalError) {
    const auto& testCase{GetParam()};

    const double crystalError{rpitx::clock::readCrystalError(fileWith(testCase.content))};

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
 * @brief A file that holds anything but one crystal error is refused with an exception.
 */
TEST_P(ReadCrystalErrorRejectionTest, ThrowsForAFileWithoutOneCrystalError) {
    const auto& testCase{GetParam()};
    const auto file{fileWith(testCase.content)};

    EXPECT_THROW([[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(file)}, std::runtime_error);
}

INSTANTIATE_TEST_SUITE_P(DamagedFiles, ReadCrystalErrorRejectionTest,
                         ::testing::ValuesIn(makeDamagedCrystalErrorFileTestCases()),
                         [](const ::testing::TestParamInfo<DamagedCrystalErrorFileTestCase>& info) {
                             return std::string{info.param.name};
                         });

class CrystalCorrectionTest : public CrystalErrorFileMixin<::testing::Test> {};

/**
 * @brief Without the file the board has no crystal error stored: 0 ppm.
 */
TEST_F(CrystalCorrectionTest, ReadsNoCrystalErrorWithoutTheFile) {
    const double crystalError{rpitx::clock::readCrystalError(missingFile())};

    EXPECT_DOUBLE_EQ(crystalError, 0.0);
}

/**
 * @brief A crystal error file that exists but cannot be read is refused as one that cannot be read, not taken for
 *        0 ppm.
 *
 * A directory in place of the file opens and fails at its first read.
 */
TEST_F(CrystalCorrectionTest, RefusesAFileThatCannotBeRead) {
    const auto directory{missingFile()};
    ASSERT_TRUE(std::filesystem::create_directory(directory));

    try {
        [[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(directory)};
        FAIL() << "a directory was read as a crystal error file";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string_view{error.what()}.find("cannot be read"), std::string_view::npos);
    }
}

/**
 * @brief The exception of a damaged file names the file, so that the diagnostic of a transmitter says what to fix.
 */
TEST_F(CrystalCorrectionTest, NamesTheDamagedFile) {
    const auto file{fileWith("fast\n")};

    try {
        [[maybe_unused]] const double crystalError{rpitx::clock::readCrystalError(file)};
        FAIL() << "a file without a number was accepted";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string_view{error.what()}.find(file.string()), std::string_view::npos);
    }
}

/**
 * @brief The crystal error of a transmission is applied in place of the stored one, and librpitx is given it with
 *        the other sign.
 *
 * librpitx divides by the crystal frequency times (1 - correction): a crystal that runs 12.5 ppm fast has to be
 * given as -12.5, or the carrier would move away from the requested frequency by twice the error. The file holds
 * another value, which a transmission with a crystal error of its own must not take.
 */
TEST_F(CrystalCorrectionTest, AppliesTheCrystalErrorOfTheTransmission) {
    const auto file{fileWith("-30\n")};

    const double applied{rpitx::clock::applyCrystalError(12.5, file)};

    EXPECT_DOUBLE_EQ(applied, 12.5);
    EXPECT_DOUBLE_EQ(ClockCorrectionProbe::correctionPpm(), -12.5);
}

/**
 * @brief A transmission without a crystal error of its own gets the one stored for the board.
 */
TEST_F(CrystalCorrectionTest, AppliesTheStoredCrystalErrorWithoutOneOfTheTransmission) {
    const auto file{fileWith("-30\n")};

    const double applied{rpitx::clock::applyCrystalError(std::nullopt, file)};

    EXPECT_DOUBLE_EQ(applied, -30.0);
    EXPECT_DOUBLE_EQ(ClockCorrectionProbe::correctionPpm(), 30.0);
}

/**
 * @brief Without a crystal error of the transmission and without the file the clocks run uncorrected, also behind
 *        a transmission of the same process that was corrected.
 */
TEST_F(CrystalCorrectionTest, AppliesNoCorrectionWithoutAnyCrystalError) {
    [[maybe_unused]] const double earlier{rpitx::clock::applyCrystalError(12.5, missingFile())};

    const double applied{rpitx::clock::applyCrystalError(std::nullopt, missingFile())};

    EXPECT_DOUBLE_EQ(applied, 0.0);
    EXPECT_DOUBLE_EQ(ClockCorrectionProbe::correctionPpm(), 0.0);
}

/**
 * @brief A transmission with a crystal error of its own does not read the file: a damaged one does not stop it.
 */
TEST_F(CrystalCorrectionTest, LeavesADamagedFileUnreadWithACrystalErrorOfTheTransmission) {
    const auto file{fileWith("fast\n")};

    EXPECT_NO_THROW([[maybe_unused]] const double applied{rpitx::clock::applyCrystalError(-3.5, file)});
    EXPECT_DOUBLE_EQ(ClockCorrectionProbe::correctionPpm(), 3.5);
}
