/**
 * @file command_line.h
 * @brief Helpers that drive the command line of a transmitter module from an inline argument list.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 14.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <concepts>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

/**
 * @brief Project arguments onto the `char* argv[]` contract of main; arguments has to outlive the result.
 * @param arguments Arguments of the command line, the name of the program first.
 * @return Pointers to the characters of the arguments, in their order.
 */
inline std::vector<char*> toArgv(std::vector<std::string>& arguments) {
    std::vector<char*> argv;
    argv.reserve(arguments.size());
    for (auto& argument: arguments) {
        argv.push_back(argument.data());
    }
    return argv;
}

/**
 * @brief Drive the parseArgs of a module with an inline argument list.
 * @tparam Parameters Parameter structure of the module.
 * @tparam ParseArgs  Callable with the arguments of the parseArgs of a module: argc, argv and the parameters.
 * @param parseArgs   parseArgs of the module.
 * @param arguments   Arguments of the command line, the name of the program first.
 * @param params      Destination of the parsed parameters.
 * @return What parseArgs returns.
 */
template <typename Parameters, std::invocable<int, char**, Parameters&> ParseArgs>
auto parseCommandLine(ParseArgs parseArgs, std::vector<std::string> arguments, Parameters& params) {
    auto argv{toArgv(arguments)};
    return std::invoke(parseArgs, static_cast<int>(argv.size()), argv.data(), params);
}

/**
 * @brief Drive the run of a module with an inline argument list that ends it before the transmission is set up.
 * @tparam Run      Callable with the arguments of the run of a module: argc and argv.
 * @param run       run of the module.
 * @param arguments Arguments of the command line, the name of the program first.
 * @return Exit status of run.
 */
template <std::invocable<int, char**> Run>
int runCommandLine(Run run, std::vector<std::string> arguments) {
    auto argv{toArgv(arguments)};
    return std::invoke(run, static_cast<int>(argv.size()), argv.data());
}

/**
 * @brief Diagnostic of a refused command line: the first line of the captured stderr, which the help may follow.
 * @param capturedStderr Everything the command line wrote to stderr.
 * @return The first line, without its line break.
 */
inline std::string_view diagnosticOf(std::string_view capturedStderr) {
    return capturedStderr.substr(0, capturedStderr.find('\n'));
}
