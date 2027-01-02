/**
 * @file cli_value_table.h
 * @brief Tables of named values: the name, the value it stands for and its data in one row.
 *
 * A table is an array of rows with the members name and value, and help if --help explains the values: a std::optional
 * where it explains only some of them. nameList() needs the name only. NamedValue is the row of a value without further
 * data; a value with data has a row type of its own.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 01.01.2027
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace rpitx::cli {
    /**
     * @brief Row of a value without further data.
     */
    template <typename Value>
    struct NamedValue {
        std::string_view name;                               ///< Name of the value.
        Value value{};                                       ///< Value the name stands for.
        std::optional<std::string_view> help{std::nullopt};  ///< Explanation of the value in --help.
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
     * @brief Names of the rows of table, separated by " | ", for the description of an option: behind a name, in
     *        parentheses, the mark of the default and the explanation of the row.
     */
    template <typename Table>
    [[nodiscard]] std::string nameList(const Table& table, std::string_view defaultName) {
        std::string list;
        for (const auto& row: table) {
            std::string details{row.name == defaultName ? "default" : ""};
            if constexpr (requires { row.help; }) {
                const std::optional<std::string_view> help{row.help};
                if (help.has_value()) {
                    details += (details.empty() ? "" : ", ") + std::string{help.value()};
                }
            }
            list += (list.empty() ? "" : " | ") + std::string{row.name} + (details.empty() ? "" : " (" + details + ")");
        }
        return list;
    }
}  // namespace rpitx::cli
