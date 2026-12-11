/**
 * @file main.cpp
 * @brief Entry point of the narrow-band FM transmitter.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <exception>
#include <iostream>

#include "pinfm.h"

int main(int argc, char* argv[]) {
    try {
        return pinfm::run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "[ERROR] pinfm: " << e.what() << std::endl;
        return 1;
    }
}
