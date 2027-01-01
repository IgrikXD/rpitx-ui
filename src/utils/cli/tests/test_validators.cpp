/**
 * @file test_validators.cpp
 * @brief Unit tests for the reusable CLI11 validators.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 12.05.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <ostream>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cli_validators.h"

namespace {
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
            ValidPositiveFiniteFloatTestCase{.name = "IntegerOne", .input = "1"},
            ValidPositiveFiniteFloatTestCase{.name = "IntegerHundred", .input = "100"},
            ValidPositiveFiniteFloatTestCase{.name = "DecimalLessThanOne", .input = "0.5"},
            ValidPositiveFiniteFloatTestCase{.name = "DecimalGreaterThanOne", .input = "3.14"},
            ValidPositiveFiniteFloatTestCase{.name = "ScientificLowerCaseE", .input = "1e2"},
            ValidPositiveFiniteFloatTestCase{.name = "ScientificUpperCaseE", .input = "1E2"},
            ValidPositiveFiniteFloatTestCase{.name = "ScientificNegativeExponent", .input = "1.5e-3"},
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
    EXPECT_EQ(runValidator(rpitx::cli::validators::positiveFiniteFloat(), std::string{testCase.input}), "");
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
            InvalidPositiveFiniteFloatTestCase{.name = "Empty", .input = ""},
            InvalidPositiveFiniteFloatTestCase{.name = "Whitespace", .input = " "},
            InvalidPositiveFiniteFloatTestCase{.name = "NonNumeric", .input = "abc"},
            InvalidPositiveFiniteFloatTestCase{.name = "TrailingAlpha", .input = "1.0xyz"},
            InvalidPositiveFiniteFloatTestCase{.name = "TrailingSpace", .input = "1.0 "},
            InvalidPositiveFiniteFloatTestCase{.name = "IncompleteScientific", .input = "1.0e"},
            InvalidPositiveFiniteFloatTestCase{.name = "ExponentOverflowsFloat", .input = "1e40"},
            InvalidPositiveFiniteFloatTestCase{.name = "InfinityLiteral", .input = "inf"},
            InvalidPositiveFiniteFloatTestCase{.name = "NanLiteral", .input = "nan"},
            InvalidPositiveFiniteFloatTestCase{.name = "Zero", .input = "0"},
            InvalidPositiveFiniteFloatTestCase{.name = "ZeroDecimal", .input = "0.0"},
            InvalidPositiveFiniteFloatTestCase{.name = "NegativeInteger", .input = "-1"},
            InvalidPositiveFiniteFloatTestCase{.name = "NegativeDecimal", .input = "-1.0"},
            InvalidPositiveFiniteFloatTestCase{.name = "NegativeScientific", .input = "-1e3"},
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
    EXPECT_NE(runValidator(rpitx::cli::validators::positiveFiniteFloat(), std::string{testCase.input}), "");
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
            ValidFrequencyHzValidatorTestCase{.name = "IntegerHertz", .input = "1"},
            ValidFrequencyHzValidatorTestCase{.name = "IntegerHundredMegahertz", .input = "100000000"},
            ValidFrequencyHzValidatorTestCase{.name = "ScientificMegahertz", .input = "100e6"},
            ValidFrequencyHzValidatorTestCase{.name = "DecimalMantissaIntegerHz", .input = "100.5e6"},
            ValidFrequencyHzValidatorTestCase{.name = "GigahertzScientific", .input = "1.5e9"},
        };
    }
}  // namespace

class FrequencyHzValidatorTest : public ::testing::TestWithParam<ValidFrequencyHzValidatorTestCase> {};

/**
 * @brief Valid frequency text resolves to an empty diagnostic.
 *
 * The frequencyHz() validator delegates to parseFrequencyHz, so the input matrix here is
 * a representative subset of the parser's accept axis, which the tests of the parser
 * cover exhaustively. The cases span integer notation, scientific notation, and
 * decimal-mantissa scientific resolving to integer Hz, across magnitudes from 1 Hz to
 * 1.5 GHz, verifying that each parser-level admit class survives the wrapper's
 * std::nullopt-to-empty-string translation.
 */
TEST_P(FrequencyHzValidatorTest, ReturnsEmptyDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(runValidator(rpitx::cli::validators::frequencyHz(), std::string{testCase.input}), "");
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
            InvalidFrequencyHzValidatorTestCase{.name = "Empty", .input = ""},
            InvalidFrequencyHzValidatorTestCase{.name = "Whitespace", .input = " "},
            InvalidFrequencyHzValidatorTestCase{.name = "NonNumeric", .input = "abc"},
            InvalidFrequencyHzValidatorTestCase{.name = "ExponentOverflowsDouble", .input = "1e999"},
            InvalidFrequencyHzValidatorTestCase{.name = "TrailingUnit", .input = "100Hz"},
            InvalidFrequencyHzValidatorTestCase{.name = "InfinityLiteral", .input = "inf"},
            InvalidFrequencyHzValidatorTestCase{.name = "NanLiteral", .input = "nan"},
            InvalidFrequencyHzValidatorTestCase{.name = "NegativeInteger", .input = "-1"},
            InvalidFrequencyHzValidatorTestCase{.name = "Zero", .input = "0"},
            InvalidFrequencyHzValidatorTestCase{.name = "AboveTwoToTheSixtyFour", .input = "1e20"},
            InvalidFrequencyHzValidatorTestCase{.name = "FractionalHzDecimal", .input = "100.5"},
        };
    }
}  // namespace

class FrequencyHzValidatorRejectionTest : public ::testing::TestWithParam<InvalidFrequencyHzValidatorTestCase> {};

/**
 * @brief Inputs the parser rejects round-trip through the wrapper to a diagnostic.
 *
 * The frequencyHz() wrapper collapses every parseFrequencyHz nullopt return into a single
 * diagnostic, so the matrix carries one named case per distinct parser rejection class.
 * The tests of the parser cover every gate with multiple cases; here this fan-out
 * suffices because the wrapper has a single nullopt-branch.
 */
TEST_P(FrequencyHzValidatorRejectionTest, ReturnsDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_NE(runValidator(rpitx::cli::validators::frequencyHz(), std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, FrequencyHzValidatorRejectionTest,
                         ::testing::ValuesIn(makeInvalidFrequencyHzValidatorTestCases()),
                         [](const ::testing::TestParamInfo<InvalidFrequencyHzValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct ValidCrystalErrorPpmValidatorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render a ValidCrystalErrorPpmValidatorTestCase as its name plus the accepted input for gtest listings
     *        and failure messages.
     */
    void PrintTo(const ValidCrystalErrorPpmValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief A representative subset of the accept axis of parseCrystalError and of parseDecimalNumber behind it: a
     *        crystal that runs fast and one that runs slow, a plus sign, scientific notation and both ends of the
     *        200 ppm the transmitters correct.
     */
    std::vector<ValidCrystalErrorPpmValidatorTestCase> makeValidCrystalErrorPpmValidatorTestCases() {
        return {
            ValidCrystalErrorPpmValidatorTestCase{.name = "FastCrystal", .input = "10.4"},
            ValidCrystalErrorPpmValidatorTestCase{.name = "SlowCrystal", .input = "-32.5"},
            ValidCrystalErrorPpmValidatorTestCase{.name = "PlusSign", .input = "+10.4"},
            ValidCrystalErrorPpmValidatorTestCase{.name = "Scientific", .input = "1.04e1"},
            ValidCrystalErrorPpmValidatorTestCase{.name = "LargestErrorOfAFastCrystal", .input = "200"},
            ValidCrystalErrorPpmValidatorTestCase{.name = "LargestErrorOfASlowCrystal", .input = "-200"},
        };
    }
}  // namespace

class CrystalErrorPpmValidatorTest : public ::testing::TestWithParam<ValidCrystalErrorPpmValidatorTestCase> {};

/**
 * @brief A crystal error the transmitters correct resolves to an empty diagnostic.
 *
 * The crystalErrorPpm() validator delegates to parseCrystalError, so the input matrix here is a representative
 * subset of the accept axis of that parser and of parseDecimalNumber behind it, which their tests cover.
 */
TEST_P(CrystalErrorPpmValidatorTest, ReturnsEmptyDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(runValidator(rpitx::cli::validators::crystalErrorPpm(), std::string{testCase.input}), "");
}

INSTANTIATE_TEST_SUITE_P(ValidInputMatrix, CrystalErrorPpmValidatorTest,
                         ::testing::ValuesIn(makeValidCrystalErrorPpmValidatorTestCases()),
                         [](const ::testing::TestParamInfo<ValidCrystalErrorPpmValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct InvalidCrystalErrorPpmValidatorTestCase {
        std::string_view name;
        std::string_view input;
    };

    /**
     * @brief Render an InvalidCrystalErrorPpmValidatorTestCase as its name plus the rejected input for gtest
     *        listings and failure messages.
     */
    void PrintTo(const InvalidCrystalErrorPpmValidatorTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {input=\"" << testCase.input << "\"}";
    }

    /**
     * @brief Inputs the validator must refuse: no number, a number with a unit, the notations CLI11 would convert
     *        by itself (hexadecimal, a digit separator, a leading space) and values just beyond either end of the
     *        200 ppm the transmitters correct.
     */
    std::vector<InvalidCrystalErrorPpmValidatorTestCase> makeInvalidCrystalErrorPpmValidatorTestCases() {
        return {
            InvalidCrystalErrorPpmValidatorTestCase{.name = "Empty", .input = ""},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "NonNumeric", .input = "fast"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "TrailingUnit", .input = "10.4ppm"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "Hexadecimal", .input = "0x10"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "DigitSeparator", .input = "1_0"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "LeadingSpace", .input = " 6"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "BeyondTheLargestErrorOfAFastCrystal", .input = "200.1"},
            InvalidCrystalErrorPpmValidatorTestCase{.name = "BeyondTheLargestErrorOfASlowCrystal", .input = "-200.1"},
        };
    }
}  // namespace

class CrystalErrorPpmValidatorRejectionTest : public ::testing::TestWithParam<InvalidCrystalErrorPpmValidatorTestCase> {
};

/**
 * @brief Text that is no crystal error the transmitters correct resolves to the diagnostic that names the range.
 *
 * CLI11 converts a number by itself once the validator has admitted its text, and it would read "0x10" as 16,
 * "1_0" as 10 and " 6" as 6: one named case per such notation, so that --ppm takes a number only in the notations
 * parseCrystalError reads.
 */
TEST_P(CrystalErrorPpmValidatorRejectionTest, ReturnsDiagnostic) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(runValidator(rpitx::cli::validators::crystalErrorPpm(), std::string{testCase.input}),
              "must be a decimal number within [-200, 200] ppm");
}

INSTANTIATE_TEST_SUITE_P(MalformedInputMatrix, CrystalErrorPpmValidatorRejectionTest,
                         ::testing::ValuesIn(makeInvalidCrystalErrorPpmValidatorTestCases()),
                         [](const ::testing::TestParamInfo<InvalidCrystalErrorPpmValidatorTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief An option with the validator stores the crystal error its text states.
 *
 * CLI11 converts the text itself once the validator has admitted it: "+1.25e1" carries the plus sign and the
 * exponent the validator admits and has to arrive as 12.5.
 */
TEST(CrystalErrorPpmOptionTest, StoresTheCrystalErrorTheTextStates) {
    CLI::App app;
    std::optional<double> crystalError;
    app.add_option("--value", crystalError)->check(rpitx::cli::validators::crystalErrorPpm());

    app.parse("--value +1.25e1", false);

    ASSERT_TRUE(crystalError.has_value());
    EXPECT_DOUBLE_EQ(crystalError.value(), 12.5);
}

namespace {
    /**
     * @brief Kind of directory entry a path of a regularFile() case names.
     */
    enum class EntryKind : uint8_t {
        RegularFile,
        Missing,
        Fifo,
        Device,
        Directory,
    };

    struct RegularFileTestCase {
        std::string_view name;
        EntryKind entryKind{};
        bool expectedAccepted{};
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
            RegularFileTestCase{.name = "RegularFile", .entryKind = EntryKind::RegularFile, .expectedAccepted = true},
            RegularFileTestCase{.name = "MissingPath", .entryKind = EntryKind::Missing, .expectedAccepted = true},
            RegularFileTestCase{.name = "Fifo", .entryKind = EntryKind::Fifo, .expectedAccepted = false},
            RegularFileTestCase{.name = "Device", .entryKind = EntryKind::Device, .expectedAccepted = false},
            RegularFileTestCase{.name = "Directory", .entryKind = EntryKind::Directory, .expectedAccepted = false},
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

    const std::string diagnostic{runValidator(rpitx::cli::validators::regularFile(), path)};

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
            ValidDecimalDigitsValidatorTestCase{.name = "Zero", .input = "0", .expected = "0"},
            ValidDecimalDigitsValidatorTestCase{.name = "RunOfZeros", .input = "000", .expected = "0"},
            ValidDecimalDigitsValidatorTestCase{.name = "WithoutLeadingZero", .input = "1500", .expected = "1500"},
            ValidDecimalDigitsValidatorTestCase{.name = "OctalLookingValue", .input = "0200", .expected = "200"},
            ValidDecimalDigitsValidatorTestCase{.name = "SeveralLeadingZeros", .input = "000777", .expected = "777"},
            ValidDecimalDigitsValidatorTestCase{.name = "DigitOctalLacks", .input = "048000", .expected = "48000"},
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

    const CLI::Validator validator{rpitx::cli::validators::decimalDigits()};
    const std::string diagnostic{validator(text)};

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
            InvalidDecimalDigitsValidatorTestCase{.name = "Empty", .input = ""},
            InvalidDecimalDigitsValidatorTestCase{.name = "HexadecimalPrefix", .input = "0x10"},
            InvalidDecimalDigitsValidatorTestCase{.name = "OctalPrefix", .input = "0o17"},
            InvalidDecimalDigitsValidatorTestCase{.name = "BinaryPrefix", .input = "0b101"},
            InvalidDecimalDigitsValidatorTestCase{.name = "DigitSeparator", .input = "1_000"},
            InvalidDecimalDigitsValidatorTestCase{.name = "PlusSign", .input = "+5"},
            InvalidDecimalDigitsValidatorTestCase{.name = "MinusSign", .input = "-5"},
            InvalidDecimalDigitsValidatorTestCase{.name = "Scientific", .input = "1e3"},
            InvalidDecimalDigitsValidatorTestCase{.name = "Fraction", .input = "1.5"},
            InvalidDecimalDigitsValidatorTestCase{.name = "LeadingSpace", .input = " 12"},
            InvalidDecimalDigitsValidatorTestCase{.name = "TrailingLetter", .input = "12a"},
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
    EXPECT_NE(runValidator(rpitx::cli::validators::decimalDigits(), std::string{testCase.input}), "");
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
    app.add_option("--value", value)
        ->transform(rpitx::cli::validators::decimalDigits())
        ->check(CLI::Range(200U, 3000U));

    app.parse("--value 0200", false);

    EXPECT_EQ(value, 200U);
}

namespace {
    /**
     * @brief Row of a table of option values, reduced to its name.
     */
    struct NamedRow {
        std::string_view name;
    };

    /**
     * @brief Table of option values with a name in lower case and one in mixed case.
     */
    constexpr std::array<NamedRow, 2> NAMED_ROWS{{{.name = "one"}, {.name = "Two"}}};
}  // namespace

/**
 * @brief An option with the transform stores a name in the spelling of the table, whatever the case of its letters.
 *
 * The row of the name is looked up by an exact comparison, which has to find it.
 */
TEST(NameInOptionTest, StoresTheNameInTheSpellingOfTheTable) {
    CLI::App app;
    std::string name;
    app.add_option("--value", name)->transform(rpitx::cli::validators::nameIn(NAMED_ROWS));

    app.parse("--value TWO", false);

    EXPECT_EQ(name, "Two");
}

/**
 * @brief Text that names no row resolves to a diagnostic with the names of the table.
 */
TEST(NameInValidatorTest, ListsTheNamesInTheDiagnosticOfAnUnknownOne) {
    EXPECT_EQ(runValidator(rpitx::cli::validators::nameIn(NAMED_ROWS), "three"), "three not in {one,Two}");
}

/**
 * @brief The transform adds nothing to the type column of --help: the description of the option lists the names.
 */
TEST(NameInValidatorTest, HasNoDescription) {
    EXPECT_EQ(rpitx::cli::validators::nameIn(NAMED_ROWS).get_description(), "");
}
