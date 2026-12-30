/**
 * @file test_stop_signals.cpp
 * @brief Unit tests for the installation of the stop signal handlers and the stop request.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <array>
#include <csignal>
#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "stop_signals.h"

namespace {
    /**
     * @brief Handler of a signal as sigaction reports it.
     */
    using SignalHandler = void (*)(int);

    /**
     * @brief Signals installStopSignalHandlers handles.
     */
    constexpr std::array<int, 6> STOP_SIGNALS{SIGTERM, SIGINT, SIGQUIT, SIGTSTP, SIGPIPE, SIGHUP};

    /**
     * @brief Current handler of sig, read without changing it.
     */
    SignalHandler currentHandler(int sig) {
        struct sigaction current{};
        sigaction(sig, nullptr, &current);
        return current.sa_handler;
    }

    /**
     * @brief Whether a read of stdin would return at once, asked without waiting.
     */
    bool stdinReadable() {
        pollfd stdinPoll{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
        return poll(&stdinPoll, 1, 0) == 1 && (stdinPoll.revents & POLLIN) != 0;
    }

    struct StopSignalTestCase {
        std::string_view name;
        int signal{};
        bool ignoredAtStart{};
        bool caught{};
    };

    /**
     * @brief Render a StopSignalTestCase as its name, signal and dispositions for gtest listings and
     *        failure messages.
     */
    void PrintTo(const StopSignalTestCase& testCase, std::ostream* os) {
        *os << std::boolalpha << testCase.name << " {signal=" << testCase.signal
            << ", ignoredAtStart=" << testCase.ignoredAtStart << ", caught=" << testCase.caught << "}";
    }

    /**
     * @brief Every stop signal at its default action and ignored from the start.
     */
    std::vector<StopSignalTestCase> makeStopSignalTestCases() {
        return {
            StopSignalTestCase{.name = "Terminate", .signal = SIGTERM, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "Interrupt", .signal = SIGINT, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "Quit", .signal = SIGQUIT, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "Suspend", .signal = SIGTSTP, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "BrokenPipe", .signal = SIGPIPE, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "Hangup", .signal = SIGHUP, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "IgnoredTerminate", .signal = SIGTERM, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredInterrupt", .signal = SIGINT, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredQuit", .signal = SIGQUIT, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredSuspend", .signal = SIGTSTP, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredBrokenPipe", .signal = SIGPIPE, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredHangup", .signal = SIGHUP, .ignoredAtStart = true, .caught = false},
        };
    }
}  // namespace

/**
 * @brief Starts every test with the stop signals and SIGWINCH at their default action and restores them afterwards.
 */
class InstallStopSignalHandlersTest : public ::testing::TestWithParam<StopSignalTestCase> {
protected:
    void SetUp() override {
        for (std::size_t index{0}; index < STOP_SIGNALS.size(); ++index) {
            ASSERT_EQ(sigaction(STOP_SIGNALS[index], nullptr, &savedDispositions_[index]), 0);
            std::signal(STOP_SIGNALS[index], SIG_DFL);
        }
        ASSERT_EQ(sigaction(SIGWINCH, nullptr, &savedResizeDisposition_), 0);
        std::signal(SIGWINCH, SIG_DFL);
    }

    void TearDown() override {
        for (std::size_t index{0}; index < STOP_SIGNALS.size(); ++index) {
            EXPECT_EQ(sigaction(STOP_SIGNALS[index], &savedDispositions_[index], nullptr), 0);
        }
        EXPECT_EQ(sigaction(SIGWINCH, &savedResizeDisposition_, nullptr), 0);
    }

private:
    std::array<struct sigaction, STOP_SIGNALS.size()> savedDispositions_{};
    struct sigaction savedResizeDisposition_{};
};

/**
 * @brief installStopSignalHandlers catches every stop signal, also one ignored from the start, except a SIGHUP
 *        ignored from the start, which stays ignored as nohup left it; a caught signal requests the stop.
 *
 * Every disposition is checked, SIGWINCH at its default action included. The stop request lasts as long as the process,
 * so the signal is raised in the child process of an exit assertion, which ends with status 0 only when a caught signal
 * requests the stop, an ignored one does not, and the disposition stays as it was.
 */
TEST_P(InstallStopSignalHandlersTest, CatchesTheSignalUnlessNohupIgnoresTheHangup) {
    const auto& testCase{GetParam()};
    std::signal(testCase.signal, testCase.ignoredAtStart ? SIG_IGN : SIG_DFL);

    rpitx::runtime::installStopSignalHandlers();

    const SignalHandler handler{currentHandler(SIGTERM)};
    ASSERT_NE(handler, SIG_DFL);
    ASSERT_NE(handler, SIG_IGN);
    for (const int stopSignal: STOP_SIGNALS) {
        const bool keptIgnored{stopSignal == testCase.signal && testCase.caught == false};
        ASSERT_EQ(currentHandler(stopSignal), keptIgnored ? SIG_IGN : handler) << "signal " << stopSignal;
    }
    EXPECT_EQ(currentHandler(SIGWINCH), SIG_DFL) << "signal " << SIGWINCH;
    EXPECT_FALSE(rpitx::runtime::stopRequested());
    EXPECT_EXIT(
        {
            std::raise(testCase.signal);
            const bool handled{rpitx::runtime::stopRequested() == testCase.caught &&
                               currentHandler(testCase.signal) == (testCase.caught ? handler : SIG_IGN)};
            _exit(handled ? 0 : 1);
        },
        ::testing::ExitedWithCode(0),
        "");
}

INSTANTIATE_TEST_SUITE_P(DispositionsAtStart, InstallStopSignalHandlersTest,
                         ::testing::ValuesIn(makeStopSignalTestCases()),
                         [](const ::testing::TestParamInfo<StopSignalTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Behind a stop signal a read of a stdin whose producer stays silent ends at once with end of file.
 *
 * Stdin is a pipe whose write end stays open with nothing written, so it is not readable before the signal; after it
 * stdin must be readable at once and the read must return 0. Asking poll() without waiting keeps a broken
 * implementation from blocking the test. Stdin is replaced and the signal is raised in the child process of an exit
 * assertion, which ends with status 0 only when all of this holds.
 */
TEST(StopSignalHandlerTest, EndsAReadOfAStdinWhoseProducerStaysSilent) {
    std::array<int, 2> pipeEnds{};
    ASSERT_EQ(pipe(pipeEnds.data()), 0);

    EXPECT_EXIT(
        {
            dup2(pipeEnds[0], STDIN_FILENO);
            rpitx::runtime::installStopSignalHandlers();
            const bool waited{stdinReadable() == false};
            std::raise(SIGTERM);
            char byte{};
            _exit(waited && stdinReadable() && read(STDIN_FILENO, &byte, 1) == 0 ? 0 : 1);
        },
        ::testing::ExitedWithCode(0),
        "");

    close(pipeEnds[0]);
    close(pipeEnds[1]);
}

/**
 * @brief A process started without stdin has /dev/null as stdin from the installation on, also behind a stop signal.
 *
 * With descriptor 0 left closed, the next file that the process opens would become descriptor 0, which the handler
 * replaces. The child process of the exit assertion ends with status 0 only when a read of descriptor 0 returns end of
 * file before the signal and behind it.
 */
TEST(StopSignalHandlerTest, LeavesDevNullAsTheStdinOfAProcessStartedWithoutOne) {
    EXPECT_EXIT(
        {
            close(STDIN_FILENO);
            rpitx::runtime::installStopSignalHandlers();
            char byte{};
            const bool ended{read(STDIN_FILENO, &byte, 1) == 0};
            std::raise(SIGTERM);
            _exit(ended && read(STDIN_FILENO, &byte, 1) == 0 ? 0 : 1);
        },
        ::testing::ExitedWithCode(0),
        "");
}
