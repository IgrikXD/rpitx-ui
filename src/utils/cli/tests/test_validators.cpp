/**
 * @file test_validators.cpp
 * @brief Unit tests for the reusable CLI11 validators.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 12.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cli_validators.h"

namespace {
    using rpitx::cli::validators::DecimalDigits;
    using rpitx::cli::validators::FrequencyHz;
    using rpitx::cli::validators::PositiveFiniteFloat;
    using rpitx::cli::validators::RegularFile;

    /**
     * @brief Invoke a CLI11 Validator on a candidate string.
     *
     * Validators expose their callback through operator(); the returned string is empty
     * on accept and a diagnostic on reject. This matches the
     * CLI::App.add_option(...).check(validator) callsite contract.
     */
    std::string runValidator(const CLI::Validator& validator, std::string text) {
        return validator(text);
    }
}  // namespace

namespace {
    struct ValidPositiveFiniteFloatTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render a ValidPositiveFiniteFloatTestCase as its name plus the accepted
     *        input for gtest listings and failure messages.
     */
    void PrintTo(const ValidPositiveFiniteFloatTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Inputs the validator must accept: integer notation, decimal-fraction
     *        notation spanning both below-one and above-one magnitudes, and scientific
     *        notation across lower-case 'e', upper-case 'E', and negative-exponent
     *        forms - each variety the validator's std::from_chars parse step must
     *        handle on the admit side.
     */
    std::vector<ValidPositiveFiniteFloatTestCase> makeValidPositiveFiniteFloatTestCases() {
        return {
            ValidPositiveFiniteFloatTestCase{"IntegerOne", "1"},
            ValidPositiveFiniteFloatTestCase{"IntegerHundred", "100"},
            ValidPositiveFiniteFloatTestCase{"DecimalLessThanOne", "0.5"},
            ValidPositiveFiniteFloatTestCase{"DecimalGreaterThanOne", "3.14"},
            ValidPositiveFiniteFloatTestCase{"ScientificLowerCaseE", "1e2"},
            ValidPositiveFiniteFloatTestCase{"ScientificUpperCaseE", "1E2"},
            ValidPositiveFiniteFloatTestCase{"ScientificNegativeExponent", "1.5e-3"},
        };
    }
}  // namespace

class PositiveFiniteFloatTest : public ::testing::TestWithParam<ValidPositiveFiniteFloatTestCase> {};

/**
 * @brief Valid positive-finite-float text resolves to an empty diagnostic.
 *
 * The negative-exponent case pins sub-1 admit-side coverage that integer-only sweeps cannot
 * reach - a regression that tightened the lower bound (e.g. value >= 1.0F) would slip past
 * "1" and "100" but fail on "0.5" and "1.5e-3". The upper-case 'E' case guards against a
 * case-sensitivity regression in the float overload of std::from_chars.
 *
 * Comparing against a literal empty string rather than negating !empty() keeps failure
 * messages readable - gtest's pretty-printer surfaces the unexpected diagnostic on mismatch.
 */
TEST_P(PositiveFiniteFloatTest, ReturnsEmptyDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(runValidator(PositiveFiniteFloat, std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, PositiveFiniteFloatTest,
                         ::testing::ValuesIn(makeValidPositiveFiniteFloatTestCases()),
                         [](const ::testing::TestParamInfo<ValidPositiveFiniteFloatTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidPositiveFiniteFloatTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidPositiveFiniteFloatTestCase as its name plus the rejected
     *        input for gtest listings and failure messages.
     */
    void PrintTo(const InvalidPositiveFiniteFloatTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Inputs the validator must reject - one named case per distinct failure
     *        class, grouped by which of the validator's two diagnostics they trigger:
     *        cases producing "must be a numeric value" (empty, whitespace, non-numeric,
     *        trailing garbage, incomplete scientific) come first, followed by cases
     *        producing "must be a positive finite float" (overflow, IEEE-754 inf/nan,
     *        and non-positive magnitudes in decimal and scientific notation).
     */
    std::vector<InvalidPositiveFiniteFloatTestCase> makeInvalidPositiveFiniteFloatTestCases() {
        return {
            InvalidPositiveFiniteFloatTestCase{"Empty", ""},
            InvalidPositiveFiniteFloatTestCase{"Whitespace", " "},
            InvalidPositiveFiniteFloatTestCase{"NonNumeric", "abc"},
            InvalidPositiveFiniteFloatTestCase{"TrailingAlpha", "1.0xyz"},
            InvalidPositiveFiniteFloatTestCase{"TrailingSpace", "1.0 "},
            InvalidPositiveFiniteFloatTestCase{"IncompleteScientific", "1.0e"},
            InvalidPositiveFiniteFloatTestCase{"ExponentOverflowsFloat", "1e40"},
            InvalidPositiveFiniteFloatTestCase{"InfinityLiteral", "inf"},
            InvalidPositiveFiniteFloatTestCase{"NanLiteral", "nan"},
            InvalidPositiveFiniteFloatTestCase{"Zero", "0"},
            InvalidPositiveFiniteFloatTestCase{"ZeroDecimal", "0.0"},
            InvalidPositiveFiniteFloatTestCase{"NegativeInteger", "-1"},
            InvalidPositiveFiniteFloatTestCase{"NegativeDecimal", "-1.0"},
            InvalidPositiveFiniteFloatTestCase{"NegativeScientific", "-1e3"},
        };
    }
}  // namespace

class PositiveFiniteFloatRejectionTest : public ::testing::TestWithParam<InvalidPositiveFiniteFloatTestCase> {};

/**
 * @brief Inputs that violate the validator's contract round-trip to a diagnostic.
 *
 * One named case per distinct failure class so a regression in any single gate is
 * attributable from the case name alone, with cases grouped by which of the validator's
 * two diagnostics they trigger.
 */
TEST_P(PositiveFiniteFloatRejectionTest, ReturnsDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_NE(runValidator(PositiveFiniteFloat, std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, PositiveFiniteFloatRejectionTest,
                         ::testing::ValuesIn(makeInvalidPositiveFiniteFloatTestCases()),
                         [](const ::testing::TestParamInfo<InvalidPositiveFiniteFloatTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidFrequencyHzValidatorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render a ValidFrequencyHzValidatorTestCase as its name plus the accepted
     *        input for gtest listings and failure messages.
     */
    void PrintTo(const ValidFrequencyHzValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief A representative subset of parseFrequencyHz's accept axis - one named
     *        case per distinct parser admit class: integer Hz, scientific Hz, decimal-
     *        mantissa scientific resolving to integer Hz, and magnitudes across the
     *        megahertz / gigahertz range.
     */
    std::vector<ValidFrequencyHzValidatorTestCase> makeValidFrequencyHzValidatorTestCases() {
        return {
            ValidFrequencyHzValidatorTestCase{"IntegerHertz", "1"},
            ValidFrequencyHzValidatorTestCase{"IntegerHundredMegahertz", "100000000"},
            ValidFrequencyHzValidatorTestCase{"ScientificMegahertz", "100e6"},
            ValidFrequencyHzValidatorTestCase{"DecimalMantissaIntegerHz", "100.5e6"},
            ValidFrequencyHzValidatorTestCase{"GigahertzScientific", "1.5e9"},
        };
    }
}  // namespace

class FrequencyHzValidatorTest : public ::testing::TestWithParam<ValidFrequencyHzValidatorTestCase> {};

/**
 * @brief Valid frequency text resolves to an empty diagnostic.
 *
 * The FrequencyHz validator delegates to parseFrequencyHz, so the input matrix here is
 * a representative subset of the parser's accept axis - exhaustive parser-level
 * coverage lives in test_parse_frequency.cpp. The cases span integer notation,
 * scientific notation, and decimal-mantissa scientific resolving to integer Hz,
 * across magnitudes from 1 Hz to 1.5 GHz, verifying that each parser-level admit
 * class survives the wrapper's std::nullopt-to-empty-string translation.
 */
TEST_P(FrequencyHzValidatorTest, ReturnsEmptyDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(runValidator(FrequencyHz, std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, FrequencyHzValidatorTest,
                         ::testing::ValuesIn(makeValidFrequencyHzValidatorTestCases()),
                         [](const ::testing::TestParamInfo<ValidFrequencyHzValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidFrequencyHzValidatorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidFrequencyHzValidatorTestCase as its name plus the rejected
     *        input for gtest listings and failure messages.
     */
    void PrintTo(const InvalidFrequencyHzValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief One named case per distinct parser rejection class the wrapper must
     *        surface as a diagnostic, ordered by which parser gate they trip:
     *        truly-empty text; whitespace-only and wholly non-numeric input;
     *        exponents beyond double's representable range; trailing unit suffix;
     *        IEEE-754 inf/nan; non-positive magnitudes; 2^64 overflow; and
     *        fractional Hz.
     */
    std::vector<InvalidFrequencyHzValidatorTestCase> makeInvalidFrequencyHzValidatorTestCases() {
        return {
            InvalidFrequencyHzValidatorTestCase{"Empty", ""},
            InvalidFrequencyHzValidatorTestCase{"Whitespace", " "},
            InvalidFrequencyHzValidatorTestCase{"NonNumeric", "abc"},
            InvalidFrequencyHzValidatorTestCase{"ExponentOverflowsDouble", "1e999"},
            InvalidFrequencyHzValidatorTestCase{"TrailingUnit", "100Hz"},
            InvalidFrequencyHzValidatorTestCase{"InfinityLiteral", "inf"},
            InvalidFrequencyHzValidatorTestCase{"NanLiteral", "nan"},
            InvalidFrequencyHzValidatorTestCase{"NegativeInteger", "-1"},
            InvalidFrequencyHzValidatorTestCase{"Zero", "0"},
            InvalidFrequencyHzValidatorTestCase{"AboveTwoToTheSixtyFour", "1e20"},
            InvalidFrequencyHzValidatorTestCase{"FractionalHzDecimal", "100.5"},
        };
    }
}  // namespace

class FrequencyHzValidatorRejectionTest : public ::testing::TestWithParam<InvalidFrequencyHzValidatorTestCase> {};

/**
 * @brief Inputs the parser rejects round-trip through the wrapper to a diagnostic.
 *
 * The FrequencyHz wrapper collapses every parseFrequencyHz nullopt return into a single
 * diagnostic, so the matrix carries one named case per distinct parser rejection class.
 * Exhaustive coverage with multiple cases per gate lives in test_parse_frequency.cpp;
 * here this fan-out suffices because the wrapper has a single nullopt-branch.
 */
TEST_P(FrequencyHzValidatorRejectionTest, ReturnsDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_NE(runValidator(FrequencyHz, std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, FrequencyHzValidatorRejectionTest,
                         ::testing::ValuesIn(makeInvalidFrequencyHzValidatorTestCases()),
                         [](const ::testing::TestParamInfo<InvalidFrequencyHzValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Kind of directory entry a path of a RegularFile case names.
     */
    enum class EntryKind {
        RegularFile,
        Missing,
        Fifo,
        Device,
        Directory,
    };

    struct RegularFileTestCase {
        std::string_view name;
        EntryKind entryKind;
        bool expectedAccepted;
    };

    /**
     * @brief Render a RegularFileTestCase as its name and the expected outcome for gtest listings and failure
     *        messages.
     */
    void PrintTo(const RegularFileTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {expectedAccepted=" << testCase.expectedAccepted << "}";
    }

    /**
     * @brief A regular file and a missing path, which the validator leaves to the code that opens them, and the
     *        entries a read can wait on or cannot read at all: a FIFO, a device and a directory.
     */
    std::vector<RegularFileTestCase> makeRegularFileTestCases() {
        return {
            RegularFileTestCase{"RegularFile", EntryKind::RegularFile, true},
            RegularFileTestCase{"MissingPath", EntryKind::Missing, true},
            RegularFileTestCase{"Fifo", EntryKind::Fifo, false},
            RegularFileTestCase{"Device", EntryKind::Device, false},
            RegularFileTestCase{"Directory", EntryKind::Directory, false},
        };
    }
}  // namespace

/**
 * @brief Creates a fresh directory for the entry of every case and removes it afterwards.
 */
class RegularFileValidatorTest : public ::testing::TestWithParam<RegularFileTestCase> {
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
     * @brief Path of an entry of the given kind, created in the directory of the test where it has to exist.
     */
    [[nodiscard]] std::string entryPath(EntryKind entryKind) const {
        switch (entryKind) {
            case EntryKind::RegularFile: {
                const auto path{directory_ / "input.wav"};
                std::ofstream{path} << "RIFF";
                return path.string();
            }
            case EntryKind::Missing:
                return (directory_ / "missing.wav").string();
            case EntryKind::Fifo: {
                const auto path{directory_ / "input.fifo"};
                return mkfifo(path.c_str(), 0600) == 0 ? path.string() : std::string{};
            }
            case EntryKind::Device:
                return "/dev/null";
            case EntryKind::Directory:
                return directory_.string();
        }
        return {};
    }

private:
    std::filesystem::path directory_;
};

/**
 * @brief Only a regular file or a path that does not exist passes the validator.
 *
 * A read from a FIFO or a device can wait for a producer that no stop signal ends, and a directory cannot be read
 * at all, so these three get a diagnostic; a missing path is left to the code that opens it, which names the error.
 */
TEST_P(RegularFileValidatorTest, AcceptsOnlyARegularFileOrAMissingPath) {
    const auto& testCase{GetParam()};
    const std::string path{entryPath(testCase.entryKind)};
    ASSERT_FALSE(path.empty());

    const std::string diagnostic{runValidator(RegularFile, path)};

    EXPECT_EQ(diagnostic.empty(), testCase.expectedAccepted) << diagnostic;
}

INSTANTIATE_TEST_SUITE_P(EntryKinds, RegularFileValidatorTest, ::testing::ValuesIn(makeRegularFileTestCases()),
                         [](const ::testing::TestParamInfo<RegularFileTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidDecimalDigitsValidatorTestCase {
        std::string_view name;
        std::string_view input;
        std::string_view expected;  ///< Text CLI11 converts after the transform.
    };

    /**
     * @brief Render a ValidDecimalDigitsValidatorTestCase as its name plus the admitted input and the text it
     *        becomes for gtest listings and failure messages.
     */
    void PrintTo(const ValidDecimalDigitsValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\", expected=\"" << testCase.expected << "\"}";
    }

    /**
     * @brief Inputs the transform must admit: decimal numbers without leading zeros stay as they are; with them,
     *        as CLI11 alone would read an octal number or refuse a digit octal lacks, the zeros go, and a run of
     *        zeros keeps its last one.
     */
    std::vector<ValidDecimalDigitsValidatorTestCase> makeValidDecimalDigitsValidatorTestCases() {
        return {
            ValidDecimalDigitsValidatorTestCase{"Zero", "0", "0"},
            ValidDecimalDigitsValidatorTestCase{"RunOfZeros", "000", "0"},
            ValidDecimalDigitsValidatorTestCase{"WithoutLeadingZero", "1500", "1500"},
            ValidDecimalDigitsValidatorTestCase{"OctalLookingValue", "0200", "200"},
            ValidDecimalDigitsValidatorTestCase{"SeveralLeadingZeros", "000777", "777"},
            ValidDecimalDigitsValidatorTestCase{"DigitOctalLacks", "048000", "48000"},
        };
    }
}  // namespace

class DecimalDigitsValidatorTest : public ::testing::TestWithParam<ValidDecimalDigitsValidatorTestCase> {};

/**
 * @brief Text in decimal digits resolves to an empty diagnostic, without its leading zeros.
 *
 * CLI11 converts integers with base 0, so the transformed text is what it reads: "0200" and "000777" would arrive
 * as the octal 128 and 511, and "048000" would be refused, while the transform keeps the value as written.
 */
TEST_P(DecimalDigitsValidatorTest, DropsLeadingZeros) {
    const auto& testCase{GetParam()};
    std::string text{testCase.input};

    const std::string diagnostic{DecimalDigits(text)};

    EXPECT_EQ(diagnostic, "");
    EXPECT_EQ(text, testCase.expected);
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, DecimalDigitsValidatorTest,
                         ::testing::ValuesIn(makeValidDecimalDigitsValidatorTestCases()),
                         [](const ::testing::TestParamInfo<ValidDecimalDigitsValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidDecimalDigitsValidatorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidDecimalDigitsValidatorTestCase as its name plus the refused input for gtest
     *        listings and failure messages.
     */
    void PrintTo(const InvalidDecimalDigitsValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Inputs the transform must refuse: no digits, the prefixes and digit separators CLI11 would read,
     *        signs, other notations and surrounding characters.
     */
    std::vector<InvalidDecimalDigitsValidatorTestCase> makeInvalidDecimalDigitsValidatorTestCases() {
        return {
            InvalidDecimalDigitsValidatorTestCase{"Empty", ""},
            InvalidDecimalDigitsValidatorTestCase{"HexadecimalPrefix", "0x10"},
            InvalidDecimalDigitsValidatorTestCase{"OctalPrefix", "0o17"},
            InvalidDecimalDigitsValidatorTestCase{"BinaryPrefix", "0b101"},
            InvalidDecimalDigitsValidatorTestCase{"DigitSeparator", "1_000"},
            InvalidDecimalDigitsValidatorTestCase{"PlusSign", "+5"},
            InvalidDecimalDigitsValidatorTestCase{"MinusSign", "-5"},
            InvalidDecimalDigitsValidatorTestCase{"Scientific", "1e3"},
            InvalidDecimalDigitsValidatorTestCase{"Fraction", "1.5"},
            InvalidDecimalDigitsValidatorTestCase{"LeadingSpace", " 12"},
            InvalidDecimalDigitsValidatorTestCase{"TrailingLetter", "12a"},
        };
    }
}  // namespace

class DecimalDigitsValidatorRejectionTest : public ::testing::TestWithParam<InvalidDecimalDigitsValidatorTestCase> {};

/**
 * @brief Text that is not an integer in decimal digits resolves to a diagnostic.
 *
 * One named case per notation CLI11 itself would accept (prefixes, digit separators, signs) or a downstream
 * conversion would misread, so a regression in the digit test is attributable from the case name alone.
 */
TEST_P(DecimalDigitsValidatorRejectionTest, ReturnsDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_NE(runValidator(DecimalDigits, std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, DecimalDigitsValidatorRejectionTest,
                         ::testing::ValuesIn(makeInvalidDecimalDigitsValidatorTestCases()),
                         [](const ::testing::TestParamInfo<InvalidDecimalDigitsValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief An option with the transform and CLI::Range checks the value as written in decimal digits.
 *
 * CLI::Range converts the text itself, with the base-0 rule of CLI11, so "0200" passes the range [200, 3000] and
 * arrives as 200 only when the transform has run first; without it the range sees the octal 128 and refuses it.
 */
TEST(DecimalDigitsOptionTest, RangeCheckReadsTheDecimalValue) {
    CLI::App app;
    uint32_t value{0};
    app.add_option("--value", value)->transform(DecimalDigits)->check(CLI::Range(200U, 3000U));

    app.parse("--value 0200", false);

    EXPECT_EQ(value, 200U);
}
