/**
 * @file test_transmitter_guard.cpp
 * @brief Unit tests for the guard process that releases the hardware of a transmitter that ended without releasing it.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 30.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.
 */

#include <gtest/gtest.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "transmitter_guard.h"
#include "transmitter_lock.h"

namespace {
    /**
     * @brief Stand-in for a hardware object of a transmitter: its destructor reports its mark and the process that
     *        releases the hardware, T for the transmitter that constructed the object and G for its guard process.
     */
    class Hardware {
    public:
        /**
         * @param report Descriptor for the report.
         * @param mark   Mark of the object in the report.
         */
        Hardware(int report, char mark) : report_{report}, mark_{mark}, transmitter_{getpid()} {
        }

        ~Hardware() {
            const std::array<char, 2> released{mark_, getpid() == transmitter_ ? 'T' : 'G'};
            static_cast<void>(write(report_, released.data(), released.size()));
        }

        Hardware(const Hardware&)            = delete;
        Hardware& operator=(const Hardware&) = delete;
        Hardware(Hardware&&)                 = delete;
        Hardware& operator=(Hardware&&)      = delete;

    private:
        int report_;
        char mark_;
        pid_t transmitter_;
    };

    /**
     * @brief What a transmitter and its guard process reported until both had ended.
     *
     * The transmitter is a child process that calls transmit with the descriptor for the reports and ends with
     * status 0 behind it. The reports end with the last process that holds the descriptor.
     */
    std::string reportsOf(const std::function<void(int)>& transmit) {
        std::array<int, 2> report{};
        if (pipe(report.data()) != 0) {
            return "no pipe";
        }
        const pid_t transmitter{fork()};
        if (transmitter == 0) {
            close(report[0]);
            transmit(report[1]);
            _exit(0);
        }
        close(report[1]);
        if (transmitter == -1) {
            close(report[0]);
            return "no transmitter";
        }
        waitpid(transmitter, nullptr, 0);
        std::string reports;
        char reported{};
        while (read(report[0], &reported, sizeof(reported)) == 1) {
            reports += reported;
        }
        close(report[0]);
        return reports;
    }

    using ProcessEnd = void (*)();

    struct EndTestCase {
        std::string_view name;
        ProcessEnd end{};  ///< Ends the calling process without its destructors.
    };

    /**
     * @brief Render an EndTestCase as its name for gtest listings and failure messages.
     */
    void PrintTo(const EndTestCase& testCase, std::ostream* os) {
        *os << testCase.name;
    }

    /**
     * @brief Ends of a process without its destructors: a signal that cannot be handled, a crash and an exit.
     */
    std::vector<EndTestCase> makeEndTestCases() {
        return {
            EndTestCase{.name = "Killed", .end = [] { std::raise(SIGKILL); }},
            EndTestCase{.name = "Aborted", .end = [] { std::abort(); }},
            EndTestCase{.name = "Exited", .end = [] { _exit(1); }},
        };
    }
}  // namespace

class TransmitterGuardEndTest : public ::testing::TestWithParam<EndTestCase> {};

/**
 * @brief Behind a transmitter that ends without its destructors the guard process releases the hardware.
 */
TEST_P(TransmitterGuardEndTest, ReleasesTheHardwareOfATransmitterThatEndsWithoutItsDestructors) {
    const auto& testCase{GetParam()};

    const std::string reports{reportsOf([&testCase](int report) {
        const Hardware hardware{report, 'a'};
        const rpitx::runtime::TransmitterGuard guard{hardware};
        testCase.end();
    })};

    EXPECT_EQ(reports, "aG");
}

INSTANTIATE_TEST_SUITE_P(Ends, TransmitterGuardEndTest, ::testing::ValuesIn(makeEndTestCases()),
                         [](const ::testing::TestParamInfo<EndTestCase>& info) {
                             return std::string{info.param.name};
                         });

/**
 * @brief A transmitter that ends by itself releases the hardware itself, and the guard process does not.
 */
TEST(TransmitterGuardTest, LeavesTheHardwareToATransmitterThatEndsByItself) {
    const std::string reports{reportsOf([](int report) {
        const Hardware hardware{report, 'a'};
        const rpitx::runtime::TransmitterGuard guard{hardware};
    })};

    EXPECT_EQ(reports, "aT");
}

namespace {
    /**
     * @brief The child process of the calling process, read from /proc; -1 when there is none.
     */
    pid_t childOfThisProcess() {
        for (const auto& entry: std::filesystem::directory_iterator{"/proc"}) {
            std::ifstream status{entry.path() / "stat"};
            std::string field;
            pid_t process{-1};
            pid_t parent{-1};
            // Process, name in parentheses, state, parent.
            if (status >> process >> field >> field >> parent && parent == getpid()) {
                return process;
            }
        }
        return -1;
    }
}  // namespace

/**
 * @brief A signal for the guard process itself does not make it release the hardware of a transmitter that still
 *        runs: a service manager stops a transmitter with a signal for each of its processes.
 *
 * The transmitter runs on for a moment behind the signal, time enough for a guard that would act on it.
 */
TEST(TransmitterGuardTest, LeavesTheHardwareOfARunningTransmitterAloneAtASignal) {
    const std::string reports{reportsOf([](int report) {
        const Hardware hardware{report, 'a'};
        const rpitx::runtime::TransmitterGuard guard{hardware};
        const pid_t guardProcess{childOfThisProcess()};
        if (guardProcess <= 0) {
            _exit(1);
        }
        kill(guardProcess, SIGTERM);
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    })};

    EXPECT_EQ(reports, "aT");
}

/**
 * @brief What the release of the hardware prints does not reach the output of the transmitter that has ended.
 *
 * The output of the transmitter is the pipe of the reports.
 */
TEST(TransmitterGuardTest, KeepsWhatTheReleasePrintsOutOfTheOutputOfTheTransmitter) {
    const std::string reports{reportsOf([](int report) {
        dup2(report, STDOUT_FILENO);
        dup2(report, STDERR_FILENO);
        const Hardware hardware{report, 'a'};
        const Hardware errorPrinter{STDERR_FILENO, 'e'};
        const Hardware outputPrinter{STDOUT_FILENO, 'o'};
        const rpitx::runtime::TransmitterGuard guard{outputPrinter, errorPrinter, hardware};
        std::raise(SIGKILL);
    })};

    EXPECT_EQ(reports, "aG");
}

/**
 * @brief The guard process destroys the hardware objects in the order in which they were given to it.
 */
TEST(TransmitterGuardTest, ReleasesTheHardwareObjectsInTheGivenOrder) {
    const std::string reports{reportsOf([](int report) {
        const Hardware outer{report, 'a'};
        const Hardware inner{report, 'b'};
        const rpitx::runtime::TransmitterGuard guard{inner, outer};
        std::raise(SIGKILL);
    })};

    EXPECT_EQ(reports, "bGaG");
}

/**
 * @brief A signal for the process group of the transmitter leaves the guard process running.
 *
 * The transmitter moves into a process group of its own first, so the signal reaches nothing else.
 */
TEST(TransmitterGuardTest, OutlivesASignalForTheProcessGroupOfTheTransmitter) {
    const std::string reports{reportsOf([](int report) {
        if (setpgid(0, 0) != 0) {
            _exit(1);
        }
        const Hardware hardware{report, 'a'};
        const rpitx::runtime::TransmitterGuard guard{hardware};
        kill(0, SIGKILL);
    })};

    EXPECT_EQ(reports, "aG");
}

namespace {
    /**
     * @brief Stand-in for a hardware object that reports the process in which it is destroyed: its name, a space and
     *        B when that process blocks the signals that stop a transmitter, U when not.
     */
    class ProcessProbe {
    public:
        explicit ProcessProbe(int report) : report_{report} {
        }

        ~ProcessProbe() {
            std::array<char, 17> name{};
            prctl(PR_GET_NAME, name.data());
            sigset_t blocked;
            sigprocmask(SIG_BLOCK, nullptr, &blocked);
            const bool stopSignalsBlocked{
                std::ranges::all_of(std::array{SIGTERM, SIGINT, SIGQUIT, SIGTSTP, SIGPIPE, SIGHUP},
                                    [&blocked](int stopSignal) { return sigismember(&blocked, stopSignal) == 1; })};
            const std::string process{std::string{name.data()} + (stopSignalsBlocked ? " B" : " U")};
            static_cast<void>(write(report_, process.data(), process.size()));
        }

        ProcessProbe(const ProcessProbe&)            = delete;
        ProcessProbe& operator=(const ProcessProbe&) = delete;
        ProcessProbe(ProcessProbe&&)                 = delete;
        ProcessProbe& operator=(ProcessProbe&&)      = delete;

    private:
        int report_;
    };
}  // namespace

/**
 * @brief The guard process has a name of its own, which a signal for the name of the transmitter does not reach,
 *        and blocks the signals that stop a transmitter.
 */
TEST(TransmitterGuardTest, RunsUnderANameOfItsOwnWithTheStopSignalsBlocked) {
    const std::string reports{reportsOf([](int report) {
        const ProcessProbe probe{report};
        const rpitx::runtime::TransmitterGuard guard{probe};
        std::raise(SIGKILL);
    })};

    EXPECT_EQ(reports, std::string{rpitx::runtime::TransmitterGuard::GUARD_PROCESS_NAME} + " B");
}

namespace {
    /**
     * @brief Stand-in for a hardware object that reports whether the transmitter lock is held while it is destroyed:
     *        H when another transmitter is refused, F when the lock is free.
     */
    class LockProbe {
    public:
        LockProbe(int report, std::string lockFile) : report_{report}, lockFile_{std::move(lockFile)} {
        }

        ~LockProbe() {
            char state{'F'};
            try {
                const rpitx::runtime::TransmitterLock otherTransmitter{lockFile_};
            } catch (const std::runtime_error&) {
                state = 'H';
            }
            static_cast<void>(write(report_, &state, sizeof(state)));
        }

        LockProbe(const LockProbe&)            = delete;
        LockProbe& operator=(const LockProbe&) = delete;
        LockProbe(LockProbe&&)                 = delete;
        LockProbe& operator=(LockProbe&&)      = delete;

    private:
        int report_;
        std::string lockFile_;
    };
}  // namespace

/**
 * @brief The guard process holds the transmitter lock while it releases the hardware: no other transmitter starts
 *        into the release.
 */
TEST(TransmitterGuardTest, HoldsTheTransmitterLockUntilTheHardwareIsReleased) {
    std::random_device randomDevice;
    const std::string lockFile{
        (std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()) + ".lock")).string()};

    const std::string reports{reportsOf([&lockFile](int report) {
        const rpitx::runtime::TransmitterLock transmitterLock{lockFile};
        const LockProbe probe{report, lockFile};
        const rpitx::runtime::TransmitterGuard guard{probe};
        std::raise(SIGKILL);
    })};

    EXPECT_EQ(reports, "H");
    std::error_code removeError;
    std::filesystem::remove(lockFile, removeError);
}
