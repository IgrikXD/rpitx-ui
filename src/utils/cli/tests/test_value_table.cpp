/**
 * @file test_value_table.cpp
 * @brief Unit tests for the lookups in a table of named values and for the list of its names.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.01.2027
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "cli_value_table.h"

namespace {
    /**
     * @brief Values the names of LEVELS stand for.
     */
    enum class Level : uint8_t {
        Low,
        Medium,
        High,
    };

    /**
     * @brief Table whose rows are in another order than the enumerators.
     */
    constexpr std::array<rpitx::cli::NamedValue<Level>, 3> LEVELS{{
        {.name = "high", .value = Level::High, .help = "20 W"},
        {.name = "low", .value = Level::Low},
        {.name = "medium", .value = Level::Medium, .help = "5 W"},
    }};
}  // namespace

/**
 * @brief A name gives the value of its row, wherever the row stands in the table.
 */
TEST(ValueNamedTest, GivesTheValueOfTheName) {
    EXPECT_EQ(rpitx::cli::valueNamed(LEVELS, "low"), Level::Low);
}

/**
 * @brief A value gives its row, wherever the row stands in the table.
 */
TEST(RowOfTest, GivesTheRowOfTheValue) {
    EXPECT_EQ(rpitx::cli::rowOf(LEVELS, Level::Low).name, "low");
}

/**
 * @brief The list keeps the order of the table, marks the default and gives the explanations that its rows have.
 */
TEST(NameListTest, MarksTheDefaultAndGivesTheExplanations) {
    EXPECT_EQ(rpitx::cli::nameList(LEVELS, "low"), "high (20 W) | low (default) | medium (5 W)");
    EXPECT_EQ(rpitx::cli::nameList(LEVELS, "medium"), "high (20 W) | low | medium (default, 5 W)");
}
