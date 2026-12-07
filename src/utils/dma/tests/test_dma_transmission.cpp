/**
 * @file test_dma_transmission.cpp
 * @brief Unit tests for the start (ring fill, lead) and the end (drain tail) of a librpitx DMA transmission.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.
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
    using rpitx::dma::fillRingWithSlotZero;
    using rpitx::dma::leadSamples;
    using rpitx::dma::queueDrainTail;

    /**
     * @brief Frequency deviation that keeps an FM carrier unmodulated.
     */
    constexpr float IDLE_DEVIATION_HZ{0.0F};

    struct DrainTailTestCase {
        std::string_view name;
        uint32_t fifoSize{};
    };

    /**
     * @brief Render a DrainTailTestCase as its name and ring size for gtest listings and
     *        failure messages.
     */
    void PrintTo(const DrainTailTestCase& testCase, std::ostream* os) {
        *os << testCase.name << " {fifoSize=" << testCase.fifoSize << "}";
    }

    /**
     * @brief The ring sizes the transmitters are built with.
     */
    std::vector<DrainTailTestCase> makeDrainTailTestCases() {
        return {
            DrainTailTestCase{.name = "Ring1024", .fifoSize = 1024},
            DrainTailTestCase{.name = "Ring2048", .fifoSize = 2048},
            DrainTailTestCase{.name = "Ring4096", .fifoSize = 4096},
            DrainTailTestCase{.name = "Ring8192", .fifoSize = 8192},
            DrainTailTestCase{.name = "Ring16384", .fifoSize = 16384},
        };
    }
}  // namespace

class DrainTailTest : public ::testing::TestWithParam<DrainTailTestCase> {};

/**
 * @brief The tail arrives as two pushes of half a ring each, every sample equal to the idle one.
 *
 * Two pushes of fifoSize / 2 samples are the contract the drain relies on: the first half
 * exceeds the quarter ring that starts the engine without wrapping onto a short input, and
 * the two halves together cover one full ring, so every earlier sample has been played
 * when the second push returns.
 */
TEST_P(DrainTailTest, QueuesOneRingOfIdleSamplesInTwoHalves) {
    const auto& testCase{GetParam()};
    std::vector<std::size_t> pushedSizes;
    std::size_t idleSamples{0};

    queueDrainTail(testCase.fifoSize, IDLE_DEVIATION_HZ, [&pushedSizes, &idleSamples](std::vector<float>& tail) {
        pushedSizes.push_back(tail.size());
        idleSamples += static_cast<std::size_t>(std::count(tail.begin(), tail.end(), IDLE_DEVIATION_HZ));
    });

    const std::size_t halfRing{testCase.fifoSize / 2};
    EXPECT_EQ(pushedSizes, (std::vector<std::size_t>{halfRing, halfRing}));
    EXPECT_EQ(idleSamples, 2 * halfRing);
}

INSTANTIATE_TEST_SUITE_P(RingSizes, DrainTailTest, ::testing::ValuesIn(makeDrainTailTestCases()),
                         [](const ::testing::TestParamInfo<DrainTailTestCase>& info) {
                             return std::string{info.param.name};
                         });

namespace {
    /**
     * @brief IQ sample whose zero magnitude switches the carrier off.
     */
    constexpr std::complex<float> CARRIER_OFF_SAMPLE{0.0F, 0.0F};
}  // namespace

/**
 * @brief The tail carries the idle sample of any sample type, here the carrier-off IQ sample.
 *
 * iqdmasync switches the carrier off for a magnitude below 1/8 and on for anything above, so
 * the IQ drain must fill its tail with exactly {0, 0}; a tail sample of magnitude 1/8 or more
 * would key the carrier for the duration of the tail.
 */
TEST(DrainTailIqTest, FillsTheTailWithTheIdleIqSample) {
    constexpr uint32_t ringSize{4096};
    constexpr std::size_t expectedPushes{2};
    std::size_t pushes{0};
    bool allCarrierOff{true};

    queueDrainTail(ringSize, CARRIER_OFF_SAMPLE, [&pushes, &allCarrierOff](std::vector<std::complex<float>>& tail) {
        ++pushes;
        allCarrierOff = allCarrierOff && std::all_of(tail.begin(), tail.end(), [](std::complex<float> sample) {
                            return sample == CARRIER_OFF_SAMPLE;
                        });
    });

    EXPECT_EQ(pushes, expectedPushes);
    EXPECT_TRUE(allCarrierOff);
}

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
     * @brief The slot layouts of the three engines - ngfmdmasync writes one word per sample, amdmasync two and
     *        iqdmasync three - with ring sizes the transmitters are built with.
     */
    std::vector<RingFillTestCase> makeRingFillTestCases() {
        return {
            RingFillTestCase{.name = "FmEngine", .buffersize = 8192, .registerbysample = 1},
            RingFillTestCase{.name = "AmEngine", .buffersize = 8192, .registerbysample = 2},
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

    fillRingWithSlotZero(engine);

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
    EXPECT_EQ(leadSamples(testCase.sampleRate, testCase.fifoSize), testCase.expectedLead);
}

INSTANTIATE_TEST_SUITE_P(TransmitterRates, LeadSamplesTest, ::testing::ValuesIn(makeLeadTestCases()),
                         [](const ::testing::TestParamInfo<LeadTestCase>& info) {
                             return std::string{info.param.name};
                         });
