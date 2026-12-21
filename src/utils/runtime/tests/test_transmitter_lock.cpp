/**
 * @file test_transmitter_lock.cpp
 * @brief Unit tests for the lock that lets only one transmitter at a time drive the hardware.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 15.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <gtest/gtest.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>

#include "stop_signals.h"
#include "transmitter_lock.h"

namespace {
    /**
     * @brief Diagnostic of a transmitter that is refused the lock, empty for one that gets it.
     */
    std::string refusalOf(const std::string& lockFile) {
        try {
            const rpitx::runtime::TransmitterLock transmitterLock{lockFile};
        } catch (const std::runtime_error& refusal) {
            return refusal.what();
        }
        return {};
    }

    /**
     * @brief Leaves the process a single free file descriptor for as long as it exists.
     */
    class SingleFreeDescriptor {
    public:
        SingleFreeDescriptor() {
            const int freeDescriptor{dup(STDERR_FILENO)};
            close(freeDescriptor);
            getrlimit(RLIMIT_NOFILE, &environmentLimit_);
            const rlimit limit{.rlim_cur = static_cast<rlim_t>(freeDescriptor) + 1,
                               .rlim_max = environmentLimit_.rlim_max};
            setrlimit(RLIMIT_NOFILE, &limit);
        }

        ~SingleFreeDescriptor() {
            setrlimit(RLIMIT_NOFILE, &environmentLimit_);
        }

        SingleFreeDescriptor(const SingleFreeDescriptor&)            = delete;
        SingleFreeDescriptor& operator=(const SingleFreeDescriptor&) = delete;
        SingleFreeDescriptor(SingleFreeDescriptor&&)                 = delete;
        SingleFreeDescriptor& operator=(SingleFreeDescriptor&&)      = delete;

    private:
        rlimit environmentLimit_{};
    };
}  // namespace

/**
 * @brief Gives every test a lock file of its own that does not exist yet and removes it afterwards.
 */
class TransmitterLockTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::random_device randomDevice;
        lockFile_ =
            (std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()) + ".lock"))
                .string();
    }

    void TearDown() override {
        std::error_code removeError;
        std::filesystem::remove(lockFile_, removeError);
    }

    [[nodiscard]] const std::string& lockFile() const {
        return lockFile_;
    }

private:
    std::string lockFile_;
};

/**
 * @brief While one transmitter is active, the transmitter of another process is refused.
 *
 * The active transmitter is a child process that takes the lock behind the fork, so the two processes share nothing
 * but the lock file. It stops itself once it holds the lock, and waitpid() returns.
 */
TEST_F(TransmitterLockTest, RefusesTheTransmitterOfAnotherProcess) {
    const pid_t activeTransmitter{fork()};
    ASSERT_NE(activeTransmitter, -1);
    if (activeTransmitter == 0) {
        const rpitx::runtime::TransmitterLock transmitterLock{lockFile()};
        std::raise(SIGSTOP);
        _exit(0);
    }
    waitpid(activeTransmitter, nullptr, WUNTRACED);

    EXPECT_NE(refusalOf(lockFile()).find("another transmitter is active"), std::string::npos);

    kill(activeTransmitter, SIGKILL);
    waitpid(activeTransmitter, nullptr, 0);
}

/**
 * @brief The refusal names its cause and the lock file, by which the active transmitter can be found.
 */
TEST_F(TransmitterLockTest, NamesTheActiveTransmitterAsTheCauseOfTheRefusal) {
    const rpitx::runtime::TransmitterLock activeTransmitter{lockFile()};

    const std::string refusal{refusalOf(lockFile())};

    EXPECT_NE(refusal.find("another transmitter is active"), std::string::npos);
    EXPECT_NE(refusal.find(lockFile()), std::string::npos);
}

/**
 * @brief A refused transmitter takes nothing away from the active one: the transmitter behind it is refused as well.
 */
TEST_F(TransmitterLockTest, StaysWithTheActiveTransmitterAfterARefusal) {
    const rpitx::runtime::TransmitterLock activeTransmitter{lockFile()};
    ASSERT_THROW(rpitx::runtime::TransmitterLock{lockFile()}, std::runtime_error);

    EXPECT_THROW(rpitx::runtime::TransmitterLock{lockFile()}, std::runtime_error);
}

/**
 * @brief The next transmitter gets the lock once the active one has ended.
 */
TEST_F(TransmitterLockTest, GoesToTheNextTransmitterOnceTheActiveOneHasEnded) {
    {
        const rpitx::runtime::TransmitterLock endedTransmitter{lockFile()};
    }

    EXPECT_NO_THROW(rpitx::runtime::TransmitterLock{lockFile()});
}

/**
 * @brief A transmitter killed while it was active locks nobody out.
 *
 * The child process of the exit assertion raises SIGKILL only when it has got the lock, and the signal ends it
 * without the destructor that releases the lock.
 */
TEST_F(TransmitterLockTest, IsFreeAfterTheActiveTransmitterWasKilled) {
    ASSERT_EXIT(
        {
            const rpitx::runtime::TransmitterLock killedTransmitter{lockFile()};
            std::raise(SIGKILL);
        },
        ::testing::KilledBySignal(SIGKILL),
        "");

    EXPECT_NO_THROW(rpitx::runtime::TransmitterLock{lockFile()});
}

/**
 * @brief A transmitter started without stdin keeps the lock when its stop signal handler ends the stdin input.
 *
 * The handler puts /dev/null in the place of descriptor 0, the lowest free one when the lock file is opened. The child
 * process of the exit assertion ends with status 1 when a second transmitter is still refused behind that.
 */
TEST_F(TransmitterLockTest, OutlastsTheEndOfTheInputOfATransmitterStartedWithoutStdin) {
    EXPECT_EXIT(
        {
            close(STDIN_FILENO);
            const rpitx::runtime::TransmitterLock activeTransmitter{lockFile()};
            rpitx::runtime::endStdinInput();
            _exit(refusalOf(lockFile()).empty() ? 0 : 1);
        },
        ::testing::ExitedWithCode(1),
        "");
}

/**
 * @brief The lock file outlives the lock, so that every transmitter locks the same file.
 */
TEST_F(TransmitterLockTest, LeavesTheLockFileInPlace) {
    {
        const rpitx::runtime::TransmitterLock endedTransmitter{lockFile()};
    }

    EXPECT_TRUE(std::filesystem::exists(lockFile()));
}

/**
 * @brief Only the owner of the lock file may open it, so no other user can hold the lock and keep the transmitters
 *        from starting.
 *
 * The umask is cleared meanwhile: that of the environment could hide a mode that is too wide.
 */
TEST_F(TransmitterLockTest, CreatesTheLockFileForItsOwnerOnly) {
    const mode_t environmentMask{umask(0)};
    const rpitx::runtime::TransmitterLock activeTransmitter{lockFile()};
    umask(environmentMask);

    EXPECT_EQ(std::filesystem::status(lockFile()).permissions(),
              std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}

/**
 * @brief Without its lock file a transmitter is refused, with a diagnostic that names the file.
 *
 * The directory of the lock file does not exist, so the file can be neither opened nor created.
 */
TEST_F(TransmitterLockTest, RefusesATransmitterThatCannotOpenTheLockFile) {
    const std::string unreachableLockFile{lockFile() + "/rpitx-ui.lock"};

    EXPECT_NE(refusalOf(unreachableLockFile).find("cannot open the lock file " + unreachableLockFile),
              std::string::npos);
}

/**
 * @brief A transmitter refused for want of a free file descriptor names this cause, not another transmitter.
 *
 * With a single descriptor left the lock file opens, but finds no place above the standard streams. The limit ends
 * ahead of the handler: UBSan needs descriptors of its own to check the exception.
 */
TEST_F(TransmitterLockTest, NamesTheLackOfDescriptorsAsTheCauseOfTheRefusal) {
    const std::string path{lockFile()};
    std::string refusal;
    try {
        const SingleFreeDescriptor descriptorLimit;
        const rpitx::runtime::TransmitterLock transmitterLock{path};
    } catch (const std::runtime_error& error) {
        refusal = error.what();
    }

    EXPECT_NE(refusal.find(std::system_category().message(EMFILE)), std::string::npos);
}
