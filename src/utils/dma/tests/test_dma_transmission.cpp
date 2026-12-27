/**
 * @file test_dma_transmission.cpp
 * @brief Unit tests for the start (ring fill, lead) and the end (drain tail, carrier off before the engine stops) of
 *        a librpitx DMA transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "dma_transmission.h"

namespace {
    /**
     * @brief Frequency deviation that keeps an FM carrier unmodulated.
     */
    constexpr float IDLE_DEVIATION_HZ{0.0F};

    /**
     * @brief Ring of a DMA engine whose play position GetBufferAvailable() reports from a list of readings.
     *
     * A reading is the number of free slots as librpitx counts them; a reading past the end of the list throws.
     */
    struct FakePlayingEngine {
        uint32_t buffersize{};
        std::vector<int> freeSlotReadings;
        std::size_t readings{0};

        [[nodiscard]] int GetBufferAvailable() {
            return freeSlotReadings.at(readings++);
        }
    };

    struct DrainTailTestCase {
        std::string_view name;
        uint32_t fifoSize{};
        int firstIdleFree{};
    };

    /**
     * @brief Render a DrainTailTestCase as its name, ring size and free slots on the first idle sample for gtest
     *        listings and failure messages.
     */
    void PrintTo(const DrainTailTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {fifoSize=" << testCase.fifoSize << ", firstIdleFree=" << testCase.firstIdleFree
            << "}";
    }

    /**
     * @brief The ring sizes the transmitters are built with, also an odd one (a ring derived from the sample rate),
     *        and the free slots while the play position is on the first idle sample of the half-ring tail.
     */
    std::vector<DrainTailTestCase> makeDrainTailTestCases() {
        return {
            DrainTailTestCase{.name = "Ring1024", .fifoSize = 1024, .firstIdleFree = 513},
            DrainTailTestCase{.name = "Ring2048", .fifoSize = 2048, .firstIdleFree = 1025},
            DrainTailTestCase{.name = "Ring4096", .fifoSize = 4096, .firstIdleFree = 2049},
            DrainTailTestCase{.name = "Ring8192", .fifoSize = 8192, .firstIdleFree = 4097},
            DrainTailTestCase{.name = "Ring16384", .fifoSize = 16384, .firstIdleFree = 8193},
            DrainTailTestCase{.name = "Ring31251", .fifoSize = 31251, .firstIdleFree = 15627},
        };
    }
}  // namespace

class DrainTailTest : public ::testing::TestWithParam<DrainTailTestCase> {};

/**
 * @brief The tail arrives as one push of half a ring, every sample equal to the idle one, before the play position is
 *        read; the reading of the first idle sample goes on, the next one ends the wait.
 *
 * Half a ring exceeds the quarter that starts the engine and fits the three quarters that Set*Samples() waits
 * for, so one push both starts an engine and puts the whole tail in the ring. Read before the push, the position
 * would end the wait while the last input block is still queued.
 */
TEST_P(DrainTailTest, QueuesHalfARingOfIdleSamplesInOnePush) {
    const auto& testCase{GetParam()};
    const std::size_t halfRing{testCase.fifoSize / 2};
    const int firstIdleFree{testCase.firstIdleFree};
    constexpr std::size_t expectedReadings{2};
    FakePlayingEngine engine{.buffersize = testCase.fifoSize, .freeSlotReadings = {firstIdleFree, firstIdleFree + 1}};
    std::vector<std::size_t> pushedSizes;
    std::size_t idleSamples{0};

    rpitx::dma::drainQueuedSamples(
        engine, IDLE_DEVIATION_HZ, [&engine, &pushedSizes, &idleSamples](std::vector<float>& tail) {
            EXPECT_EQ(engine.readings, 0U);
            pushedSizes.push_back(tail.size());
            idleSamples += static_cast<std::size_t>(std::ranges::count(tail, IDLE_DEVIATION_HZ));
        });

    EXPECT_EQ(pushedSizes, (std::vector<std::size_t>{halfRing}));
    EXPECT_EQ(idleSamples, halfRing);
    EXPECT_EQ(engine.readings, expectedReadings);
}

INSTANTIATE_TEST_SUITE_P(RingSizes, DrainTailTest, ::testing::ValuesIn(makeDrainTailTestCases()),
                         [](const ::testing::TestParamInfo<DrainTailTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief IQ sample that keeps the carrier on, unmodulated.
     */
    constexpr std::complex<float> CARRIER_ON_SAMPLE{0.0F, 4.0F};
}  // namespace

/**
 * @brief The tail carries the idle sample of any sample type, here a carrier-on IQ sample.
 *
 * Not {0, 0}: a tail of default-constructed samples holds that value too.
 */
TEST(DrainTailIqTest, FillsTheTailWithTheIdleIqSample) {
    constexpr uint32_t ringSize{4096};
    constexpr int secondIdleFree{2050};
    constexpr std::size_t expectedPushes{1};
    FakePlayingEngine engine{.buffersize = ringSize, .freeSlotReadings = {secondIdleFree}};
    std::size_t pushes{0};
    bool allCarrierOn{true};

    rpitx::dma::drainQueuedSamples(
        engine, CARRIER_ON_SAMPLE, [&pushes, &allCarrierOn](std::vector<std::complex<float>>& tail) {
            ++pushes;
            allCarrierOn = allCarrierOn && std::ranges::all_of(tail, [](std::complex<float> sample) {
                               return sample == CARRIER_ON_SAMPLE;
                           });
        });

    EXPECT_EQ(pushes, expectedPushes);
    EXPECT_TRUE(allCarrierOn);
}

namespace {
    struct DrainWaitTestCase {
        std::string_view name;
        std::vector<int> freeSlotReadings;
        std::size_t expectedReadings{};
    };

    /**
     * @brief Render a DrainWaitTestCase as its name, readings and expected number of readings for gtest listings
     *        and failure messages.
     */
    void PrintTo(const DrainWaitTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {freeSlotReadings=" << ::testing::PrintToString(testCase.freeSlotReadings)
            << ", expectedReadings=" << testCase.expectedReadings << "}";
    }

    /**
     * @brief Ring the readings of the cases below are taken in: 4096 slots, a tail of 2048.
     */
    constexpr uint32_t WAIT_RING_SIZE{4096};

    /**
     * @brief Play positions as free slots: they grow from 1024, with a quarter of the ring of input and the tail
     *        queued; 2048 while the last queued sample plays, 2049 while the first idle one plays.
     */
    std::vector<DrainWaitTestCase> makeDrainWaitTestCases() {
        return {
            DrainWaitTestCase{
                .name = "EntersTheTail", .freeSlotReadings = {1024, 1500, 2048, 2049, 2050}, .expectedReadings = 5},
            DrainWaitTestCase{.name = "InsideTheTailAtOnce", .freeSlotReadings = {3000}, .expectedReadings = 1},
        };
    }
}  // namespace

class DrainWaitTest : public ::testing::TestWithParam<DrainWaitTestCase> {};

/**
 * @brief The play position is read until it has passed the first idle sample, and not once more.
 *
 * An engine whose position runs one sample ahead of the air reports 2049 while the last queued sample still plays,
 * so the wait ends at 2050 only: the first idle sample plays there, or the second one.
 */
TEST_P(DrainWaitTest, StopsWaitingOnceTheLastQueuedSampleIsPlayed) {
    const auto& testCase{GetParam()};
    FakePlayingEngine engine{.buffersize = WAIT_RING_SIZE, .freeSlotReadings = testCase.freeSlotReadings};

    rpitx::dma::drainQueuedSamples(engine, IDLE_DEVIATION_HZ, [](const std::vector<float>&) {});

    EXPECT_EQ(engine.readings, testCase.expectedReadings);
}

INSTANTIATE_TEST_SUITE_P(PlayPositions, DrainWaitTest, ::testing::ValuesIn(makeDrainWaitTestCases()),
                         [](const ::testing::TestParamInfo<DrainWaitTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief Sample table of a DMA engine with the members fillRingWithSlotZero() uses, named as librpitx names them.
     */
    struct FakeRingEngine {
        uint32_t buffersize{};
        uint32_t registerbysample{};
        uint32_t* sampletab{};
    };

    struct RingFillTestCase {
        std::string_view name;
        uint32_t buffersize{};
        uint32_t registerbysample{};
    };

    /**
     * @brief Render a RingFillTestCase as its name and slot layout for gtest listings and failure messages.
     */
    void PrintTo(const RingFillTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {buffersize=" << testCase.buffersize
            << ", registerbysample=" << testCase.registerbysample << "}";
    }

    /**
     * @brief The slot layouts of the two engines - ngfmdmasync writes one word per sample and iqdmasync three -
     *        with ring sizes the transmitters are built with.
     */
    std::vector<RingFillTestCase> makeRingFillTestCases() {
        return {
            RingFillTestCase{.name = "FmEngine", .buffersize = 8192, .registerbysample = 1},
            RingFillTestCase{.name = "IqEngine", .buffersize = 1024, .registerbysample = 3},
        };
    }

    /**
     * @brief What a slot holds before anything is written into it, and the memory behind the table.
     */
    constexpr uint32_t UNWRITTEN_WORD{0xDEADBEEF};
}  // namespace

class RingFillTest : public ::testing::TestWithParam<RingFillTestCase> {};

/**
 * @brief Every slot holds the words of slot 0 afterwards, and the memory behind the ring is left alone.
 *
 * The words of slot 0 differ from each other, so a fill that copied one word into a whole slot, shifted the
 * slots or stopped short of the last one fails the comparison.
 */
TEST_P(RingFillTest, CopiesSlotZeroIntoEverySlot) {
    const auto& testCase{GetParam()};
    const std::size_t slotWords{testCase.registerbysample};
    const std::size_t tableWords{static_cast<std::size_t>(testCase.buffersize) * slotWords};
    std::vector<uint32_t> memory(tableWords + slotWords, UNWRITTEN_WORD);
    for (std::size_t word{0}; word < slotWords; ++word) {
        memory[word] = 0x5A000000U + static_cast<uint32_t>(word) + 1U;
    }
    const std::vector<uint32_t> slotZero(memory.begin(), memory.begin() + static_cast<std::ptrdiff_t>(slotWords));
    FakeRingEngine engine{
        .buffersize = testCase.buffersize, .registerbysample = testCase.registerbysample, .sampletab = memory.data()};

    rpitx::dma::fillRingWithSlotZero(engine);

    for (std::size_t word{0}; word < tableWords; ++word) {
        ASSERT_EQ(memory[word], slotZero[word % slotWords]) << "word " << word;
    }
    for (std::size_t word{tableWords}; word < memory.size(); ++word) {
        EXPECT_EQ(memory[word], UNWRITTEN_WORD) << "word " << word << " behind the ring";
    }
}

INSTANTIATE_TEST_SUITE_P(EngineLayouts, RingFillTest, ::testing::ValuesIn(makeRingFillTestCases()),
                         [](const ::testing::TestParamInfo<RingFillTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    struct LeadTestCase {
        std::string_view name;
        uint32_t sampleRate{};
        uint32_t fifoSize{};
        std::size_t expectedLead{};
    };

    /**
     * @brief Render a LeadTestCase as its name, rate, ring size and expected lead for gtest listings and failure
     *        messages.
     */
    void PrintTo(const LeadTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {sampleRate=" << testCase.sampleRate << ", fifoSize=" << testCase.fifoSize
            << ", expectedLead=" << testCase.expectedLead << "}";
    }

    /**
     * @brief Rates and ring sizes of the transmitters: the slowest one, an audio one, the highest one whose lead stays
     *        below the quarter of its ring, and two whose lead that quarter limits.
     */
    std::vector<LeadTestCase> makeLeadTestCases() {
        return {
            LeadTestCase{.name = "Opera", .sampleRate = 1'000, .fifoSize = 1024, .expectedLead = 68},
            LeadTestCase{.name = "Audio", .sampleRate = 48'000, .fifoSize = 8192, .expectedLead = 256},
            LeadTestCase{.name = "Chirp", .sampleRate = 200'000, .fifoSize = 4096, .expectedLead = 864},
            LeadTestCase{.name = "SpectrumPaintMaximum", .sampleRate = 250'000, .fifoSize = 4096, .expectedLead = 1024},
            LeadTestCase{.name = "RfGenerator", .sampleRate = 500'000, .fifoSize = 4096, .expectedLead = 1024},
        };
    }
}  // namespace

class LeadSamplesTest : public ::testing::TestWithParam<LeadTestCase> {};

/**
 * @brief The lead is the depth of the pacing FIFO and 4 ms of samples, at most a quarter of the ring.
 *
 * 1 kHz keeps 64 + 4 samples, 48 kHz 64 + 192 and 200 kHz 64 + 800, just below the quarter of a ring of 4096; at
 * 250 kHz and 500 kHz the 1064 and 2064 samples exceed that quarter, whose 1024 samples are the most that keeps the
 * lead alone from starting the engine.
 */
TEST_P(LeadSamplesTest, CoversTheStartBurstWithinAQuarterOfTheRing) {
    const auto& testCase{GetParam()};
    EXPECT_EQ(rpitx::dma::leadSamples(testCase.sampleRate, testCase.fifoSize), testCase.expectedLead);
}

INSTANTIATE_TEST_SUITE_P(TransmitterRates, LeadSamplesTest, ::testing::ValuesIn(makeLeadTestCases()),
                         [](const ::testing::TestParamInfo<LeadTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief DMA engine that records the order in which its clock generator is set and its DMA channel stops.
     */
    struct FakeStoppingEngine {
        std::vector<std::string_view> calls;
        int source{-1};
        int mash{-1};

        void SetPllNumber(int pllNumber, int mashType) {
            source = pllNumber;
            mash   = mashType;
            calls.emplace_back("SetPllNumber");
        }

        void stop() {
            calls.emplace_back("stop");
        }
    };
}  // namespace

/**
 * @brief The clock generator stops before the DMA channel, so no carrier-on sample stays on the air while the channel
 *        stops.
 */
TEST(StopEngineTest, StopsTheClockGeneratorBeforeTheDmaChannel) {
    FakeStoppingEngine engine;

    rpitx::dma::stopEngine<FakeStoppingEngine>(engine);

    EXPECT_EQ(engine.calls, (std::vector<std::string_view>{"SetPllNumber", "stop"}));
    EXPECT_EQ(engine.source, clk_pllc);
    EXPECT_EQ(engine.mash, 0);
}
