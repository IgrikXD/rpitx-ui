/**
 * @file test_stop_signals.cpp
 * @brief Unit tests for the installation of the stop signal handlers.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 26.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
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
    constexpr std::array<int, 5> STOP_SIGNALS{SIGTERM, SIGINT, SIGQUIT, SIGPIPE, SIGHUP};

    /**
     * @brief Last signal the test handler received, 0 for none.
     */
    volatile std::sig_atomic_t receivedSignal{0};

    /**
     * @brief Test handler: records the signal it received.
     */
    void recordSignal(int sig) {
        receivedSignal = sig;
    }

    /**
     * @brief Current handler of sig, read without changing it.
     */
    SignalHandler currentHandler(int sig) {
        struct sigaction current{};
        sigaction(sig, nullptr, &current);
        return current.sa_handler;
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
            StopSignalTestCase{.name = "BrokenPipe", .signal = SIGPIPE, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "Hangup", .signal = SIGHUP, .ignoredAtStart = false, .caught = true},
            StopSignalTestCase{.name = "IgnoredTerminate", .signal = SIGTERM, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredInterrupt", .signal = SIGINT, .ignoredAtStart = true, .caught = true},
            StopSignalTestCase{.name = "IgnoredQuit", .signal = SIGQUIT, .ignoredAtStart = true, .caught = true},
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
        receivedSignal = 0;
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
 *        ignored from the start, which stays ignored as nohup left it.
 *
 * Every disposition, SIGWINCH at its default action included, is checked before the raise, so a missed signal fails the
 * test instead of ending the test process; a caught signal must reach the test handler and keep it installed.
 */
TEST_P(InstallStopSignalHandlersTest, CatchesTheSignalUnlessNohupIgnoresTheHangup) {
    const auto& testCase{GetParam()};
    std::signal(testCase.signal, testCase.ignoredAtStart ? SIG_IGN : SIG_DFL);

    rpitx::runtime::installStopSignalHandlers(recordSignal);

    for (const int stopSignal: STOP_SIGNALS) {
        const bool keptIgnored{stopSignal == testCase.signal && testCase.caught == false};
        ASSERT_EQ(currentHandler(stopSignal), keptIgnored ? SIG_IGN : recordSignal) << "signal " << stopSignal;
    }
    EXPECT_EQ(currentHandler(SIGWINCH), SIG_DFL) << "signal " << SIGWINCH;
    ASSERT_EQ(std::raise(testCase.signal), 0);
    const int received{receivedSignal};

    EXPECT_EQ(received, testCase.caught ? testCase.signal : 0);
    EXPECT_EQ(currentHandler(testCase.signal), testCase.caught ? recordSignal : SIG_IGN);
}

INSTANTIATE_TEST_SUITE_P(DispositionsAtStart, InstallStopSignalHandlersTest,
                         ::testing::ValuesIn(makeStopSignalTestCases()),
                         [](const ::testing::TestParamInfo<StopSignalTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief Starts every test with stdin as the test process got it and restores it afterwards.
 */
class EndStdinInputTest : public ::testing::Test {
protected:
    void SetUp() override {
        savedStdin_ = dup(STDIN_FILENO);
    }

    void TearDown() override {
        if (silentProducer_ >= 0) {
            close(silentProducer_);
        }
        if (savedStdin_ < 0) {
            close(STDIN_FILENO);
            return;
        }
        EXPECT_GE(dup2(savedStdin_, STDIN_FILENO), 0);
        close(savedStdin_);
    }

    /**
     * @brief Put a pipe in the place of stdin whose producer stays silent, so that a read of stdin would wait.
     */
    void replaceStdinBySilentPipe() {
        std::array<int, 2> pipeEnds{};
        ASSERT_EQ(pipe(pipeEnds.data()), 0);
        silentProducer_ = pipeEnds[1];
        // Without stdin the read end is descriptor 0 already.
        if (pipeEnds[0] != STDIN_FILENO) {
            ASSERT_GE(dup2(pipeEnds[0], STDIN_FILENO), 0);
            close(pipeEnds[0]);
        }
    }

    /**
     * @brief Whether a read of stdin would return at once, asked without waiting.
     */
    [[nodiscard]] static bool stdinReadable() {
        pollfd stdinPoll{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
        return poll(&stdinPoll, 1, 0) == 1 && (stdinPoll.revents & POLLIN) != 0;
    }

private:
    int savedStdin_{-1};
    int silentProducer_{-1};
};

/**
 * @brief A read of stdin whose producer stays silent ends at once with end of file.
 *
 * Stdin is a pipe whose write end stays open with nothing written, so it is not readable before the call; after it
 * stdin must be readable at once and the read must return 0. Asking poll() without waiting keeps a broken
 * implementation from blocking the test.
 */
TEST_F(EndStdinInputTest, EndsAReadOfAStdinWhoseProducerStaysSilent) {
    ASSERT_NO_FATAL_FAILURE(replaceStdinBySilentPipe());
    ASSERT_FALSE(stdinReadable());

    rpitx::runtime::endStdinInput();

    ASSERT_TRUE(stdinReadable());
    char byte{};
    EXPECT_EQ(read(STDIN_FILENO, &byte, 1), 0);
}

/**
 * @brief A process started without stdin gets /dev/null as stdin, and it stays open.
 *
 * With descriptor 0 closed, /dev/null opens as descriptor 0 itself: closing the opened descriptor, as after copying
 * it, would close stdin again, and the read would fail instead of returning end of file.
 */
TEST_F(EndStdinInputTest, LeavesDevNullAsTheStdinOfAProcessStartedWithoutOne) {
    close(STDIN_FILENO);

    rpitx::runtime::endStdinInput();

    char byte{};
    EXPECT_EQ(read(STDIN_FILENO, &byte, 1), 0);
}
