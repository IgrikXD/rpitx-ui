/**
 * @file cli_value_table.h
 * @brief Tables of named values: the name, the value it stands for and its data in one row.
 *
 * A table is an array of rows with the members name and value; valueList() needs the name only. NamedValue is the row
 * of a value without further data; a value with data has a row type of its own.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.01.2027
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace rpitx::cli {
    /**
     * @brief Row of a value without further data.
     */
    template <typename Value>
    struct NamedValue {
        std::string_view name;  ///< Name of the value.
        Value value{};          ///< Value the name stands for.
    };

    /**
     * @brief Value with this name in table, which must hold the name.
     */
    template <typename Table>
    [[nodiscard]] constexpr auto valueNamed(const Table& table, std::string_view name) {
        return std::ranges::find(table, name, &Table::value_type::name)->value;
    }

    /**
     * @brief Row of value in table, which must hold the value.
     */
    template <typename Table>
    [[nodiscard]] constexpr Table::value_type rowOf(const Table& table, decltype(Table::value_type::value) value) {
        return *std::ranges::find(table, value, &Table::value_type::value);
    }

    /**
     * @brief Values of table for the description of an option: the names, separated by " | ", and in parentheses
     *        behind a name the mark of the default and the note of the value.
     *
     * @param table Rows with the member name.
     * @param defaultName Name of the default, empty for none.
     * @param note Gives the note of a row, empty for none.
     */
    template <typename Table, typename Note>
    [[nodiscard]] std::string valueList(const Table& table, std::string_view defaultName, Note note) {
        std::string list;
        for (const auto& row: table) {
            std::string text{note(row)};
            if (row.name == defaultName) {
                text.insert(0, text.empty() ? "default" : "default, ");
            }
            list += (list.empty() ? "" : " | ") + std::string{row.name} + (text.empty() ? "" : " (" + text + ")");
        }
        return list;
    }

    /**
     * @brief Values of table without notes for the description of an option.
     */
    template <typename Table>
    [[nodiscard]] std::string valueList(const Table& table, std::string_view defaultName) {
        return valueList(table, defaultName, [](const auto&) { return ""; });
    }
}  // namespace rpitx::cli
