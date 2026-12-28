/**
 * @file test_transmission_report.cpp
 * @brief Unit tests for the report of the start of a transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 28.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>
#include <unistd.h>

#include "transmission_report.h"

/**
 * @brief The first call prints the line of the start on stdout, a further one prints nothing.
 *
 * A transmitter whose signal starts with its input calls the function for every block it reads. The function prints
 * once per process: its calls stand in the child process of an exit assertion, which compares the stderr of the child.
 * Stdout takes the place of that stderr; _exit() does not flush it, so a line left in its buffer is missing.
 */
TEST(ReportTransmissionStartTest, PrintsTheLineOnce) {
    EXPECT_EXIT(
        {
            dup2(STDERR_FILENO, STDOUT_FILENO);
            close(STDERR_FILENO);
            rpitx::runtime::reportTransmissionStart("transmitter");
            rpitx::runtime::reportTransmissionStart("transmitter");
            _exit(0);
        },
        ::testing::ExitedWithCode(0),
        ::testing::Eq("transmitter: transmission started.\n"));
}
