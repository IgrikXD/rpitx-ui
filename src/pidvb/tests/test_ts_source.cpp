/**
 * @file test_ts_source.cpp
 * @brief Unit tests for the reader of transport stream packets.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 11.12.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
 */

#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "captured_streams_mixin.h"
#include "dvb_encoder.h"
#include "ts_source.h"

namespace {
    using pidvb::makeTsSource;
    using pidvb::TsPacket;
    using pidvb::TsReadStatus;
    using pidvb::TsSource;

    /**
     * @brief Packet that starts with the sync byte and holds filler in all its other bytes.
     */
    TsPacket packetOf(uint8_t filler) {
        TsPacket packet{};
        packet.fill(filler);
        packet.front() = 0x47;
        return packet;
    }

    /**
     * @brief Pipe whose write end the test holds, as a producer of stdin does; both ends are closed with it
     *        unless a source has taken the read end over.
     */
    class Pipe {
    public:
        Pipe() {
            std::array<int, 2> ends{};
            if (pipe(ends.data()) != 0) {
                throw std::system_error{errno, std::system_category(), "pipe"};
            }
            readEnd_  = ends[0];
            writeEnd_ = ends[1];
        }

        Pipe(const Pipe&)            = delete;
        Pipe& operator=(const Pipe&) = delete;
        Pipe(Pipe&&)                 = delete;
        Pipe& operator=(Pipe&&)      = delete;

        ~Pipe() {
            closeWriteEnd();
            if (readEnd_ >= 0) {
                close(readEnd_);
            }
        }

        /**
         * @brief Read end, handed over to the caller, who closes it.
         */
        [[nodiscard]] int releaseReadEnd() {
            const int end{readEnd_};
            readEnd_ = -1;
            return end;
        }

        /**
         * @brief Write bytes into the pipe.
         */
        void write(std::span<const uint8_t> bytes) const {
            if (::write(writeEnd_, bytes.data(), bytes.size()) != static_cast<ssize_t>(bytes.size())) {
                throw std::system_error{errno, std::system_category(), "write"};
            }
        }

        /**
         * @brief Close the write end: the input of the reader ends behind the bytes written so far.
         */
        void closeWriteEnd() {
            if (writeEnd_ >= 0) {
                close(writeEnd_);
                writeEnd_ = -1;
            }
        }

    private:
        int readEnd_{-1};
        int writeEnd_{-1};
    };

    /**
     * @brief Unique temp path, so parallel ctest workers do not clash.
     */
    [[nodiscard]] std::string uniqueTransportStreamPath() {
        std::random_device randomDevice;
        return (std::filesystem::temp_directory_path() / ("rpitx_test_" + std::to_string(randomDevice()) + ".ts"))
            .string();
    }

    /**
     * @brief File of packets under a unique name; removed with the guard.
     */
    class TransportStreamFile {
    public:
        explicit TransportStreamFile(const std::vector<TsPacket>& packets) : path_{uniqueTransportStreamPath()} {
            std::ofstream file{path_, std::ios::binary};
            for (const TsPacket& packet: packets) {
                const std::string bytes{packet.begin(), packet.end()};
                file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            }
        }

        TransportStreamFile(const TransportStreamFile&)            = delete;
        TransportStreamFile& operator=(const TransportStreamFile&) = delete;
        TransportStreamFile(TransportStreamFile&&)                 = delete;
        TransportStreamFile& operator=(TransportStreamFile&&)      = delete;

        ~TransportStreamFile() {
            std::error_code removeError;
            std::filesystem::remove(path_, removeError);
        }

        [[nodiscard]] const std::string& path() const noexcept {
            return path_;
        }

    private:
        std::string path_;
    };
}  // namespace

/**
 * @brief The packets of a stream are read one after the other, and the end of the stream follows the last one.
 */
TEST(TsSourceTest, ReadsThePacketsOfAStreamUpToItsEnd) {
    Pipe producer;
    producer.write(packetOf(0x11));
    producer.write(packetOf(0x22));
    producer.closeWriteEnd();
    TsSource tsSource{producer.releaseReadEnd()};
    TsPacket firstPacket{};
    TsPacket secondPacket{};
    TsPacket noPacket{};

    const TsReadStatus firstStatus{tsSource.read(firstPacket)};
    const TsReadStatus secondStatus{tsSource.read(secondPacket)};
    const TsReadStatus endStatus{tsSource.read(noPacket)};

    EXPECT_EQ(firstStatus, TsReadStatus::Packet);
    EXPECT_EQ(firstPacket, packetOf(0x11));
    EXPECT_EQ(secondStatus, TsReadStatus::Packet);
    EXPECT_EQ(secondPacket, packetOf(0x22));
    EXPECT_EQ(endStatus, TsReadStatus::End);
}

/**
 * @brief While the producer has not delivered a whole packet, a read that does not wait reports that one is
 *        pending, and the next read goes on with the part it has.
 */
TEST(TsSourceTest, KeepsThePartOfAPacketUntilTheProducerDeliversTheRest) {
    const TsPacket expectedPacket{packetOf(0x33)};
    Pipe producer;
    producer.write(std::span{expectedPacket}.first(100));
    TsSource tsSource{producer.releaseReadEnd()};
    TsPacket packet{};

    const TsReadStatus pendingStatus{tsSource.read(packet)};
    producer.write(std::span{expectedPacket}.subspan(100));
    const TsReadStatus packetStatus{tsSource.read(packet)};

    EXPECT_EQ(pendingStatus, TsReadStatus::Pending);
    EXPECT_EQ(packetStatus, TsReadStatus::Packet);
    EXPECT_EQ(packet, expectedPacket);
}

/**
 * @brief A last packet that the stream ends in the middle of is dropped: the stream ends behind the whole ones.
 */
TEST(TsSourceTest, DropsALastPacketThatIsNotWhole) {
    const TsPacket lastPacket{packetOf(0x55)};
    Pipe producer;
    producer.write(packetOf(0x44));
    producer.write(std::span{lastPacket}.first(50));
    producer.closeWriteEnd();
    TsSource tsSource{producer.releaseReadEnd()};
    TsPacket packet{};
    TsPacket partialPacket{};

    const TsReadStatus packetStatus{tsSource.read(packet)};
    const TsReadStatus endStatus{tsSource.read(partialPacket)};

    EXPECT_EQ(packetStatus, TsReadStatus::Packet);
    EXPECT_EQ(endStatus, TsReadStatus::End);
}

/**
 * @brief Bytes that do not start with the sync byte 47 hex are no transport stream: the read fails and names
 *        the reason.
 */
TEST(TsSourceTest, RefusesAPacketThatDoesNotStartWithTheSyncByte) {
    TsPacket otherBytes{packetOf(0x66)};
    otherBytes.front() = 0x48;
    Pipe producer;
    producer.write(otherBytes);
    producer.closeWriteEnd();
    TsSource tsSource{producer.releaseReadEnd()};
    TsPacket packet{};

    const TsReadStatus status{tsSource.read(packet)};

    EXPECT_EQ(status, TsReadStatus::Error);
    EXPECT_NE(tsSource.lastError().find("0x47"), std::string_view::npos);
}

/**
 * @brief A file starts again with its first packet after a rewind.
 */
TEST(TsSourceTest, StartsAFileAgainAfterARewind) {
    const TransportStreamFile file{{packetOf(0x77), packetOf(0x88)}};
    TsSource tsSource{open(file.path().c_str(), O_RDONLY | O_CLOEXEC)};
    TsPacket packet{};
    ASSERT_EQ(tsSource.read(packet), TsReadStatus::Packet);

    const bool rewound{tsSource.rewind()};
    const TsReadStatus status{tsSource.read(packet)};

    EXPECT_TRUE(rewound);
    EXPECT_EQ(status, TsReadStatus::Packet);
    EXPECT_EQ(packet, packetOf(0x77));
}

/**
 * @brief A pipe cannot be rewound.
 */
TEST(TsSourceTest, CannotRewindAPipe) {
    Pipe producer;
    TsSource tsSource{producer.releaseReadEnd()};

    EXPECT_FALSE(tsSource.rewind());
}

class MakeTsSourceTest : public CapturedStreamsMixin<::testing::Test> {};

/**
 * @brief A file that can be opened gives a source of its packets.
 */
TEST_F(MakeTsSourceTest, OpensAFileOfPackets) {
    const TransportStreamFile file{{packetOf(0x99)}};
    TsPacket packet{};

    const std::unique_ptr<TsSource> tsSource{makeTsSource(false, file.path())};

    ASSERT_NE(tsSource, nullptr);
    EXPECT_EQ(tsSource->read(packet), TsReadStatus::Packet);
    EXPECT_EQ(packet, packetOf(0x99));
}

/**
 * @brief A file that does not exist gives no source and a diagnostic that names it.
 */
TEST_F(MakeTsSourceTest, ReportsAFileThatCannotBeOpened) {
    const std::string missingPath{(std::filesystem::temp_directory_path() / "rpitx_test_missing_stream.ts").string()};

    const std::unique_ptr<TsSource> tsSource{makeTsSource(false, missingPath)};

    EXPECT_EQ(tsSource, nullptr);
    EXPECT_NE(capturedStderr().find(missingPath), std::string::npos);
}
