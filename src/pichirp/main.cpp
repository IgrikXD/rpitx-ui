/**
 * @file main.cpp
 * @brief Entry point of the sinusoidal FM chirp transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <exception>
#include <iostream>

#include "pichirp.h"

int main(int argc, char* argv[]) {
    try {
        return pichirp::run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] pichirp: " << e.what() << std::endl;
        return 1;
    }
}
