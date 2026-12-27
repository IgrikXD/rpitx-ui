/**
 * @file dma_transmission.h
 * @brief Start and stop of a librpitx DMA transmission without losing samples at either end.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#pragma once

#include <librpitx/librpitx.h>

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

namespace rpitx::dma {
    /**
     * @brief Depth of the PCM FIFO that paces the DMA engine, in samples.
     *
     * librpitx requests DMA transfers while the FIFO is not full, so the
     * samples that fill it after the start are played back to back.
     */
    inline constexpr std::size_t PCM_FIFO_DEPTH{64};

    /**
     * @brief Time by which the start-up burst of an engine may outlast PCM_FIFO_DEPTH samples, in milliseconds.
     *
     * The PCM drains the pacing FIFO while the engine fills it, so the burst covers more than PCM_FIFO_DEPTH
     * samples, the more the closer the sample rate comes to the speed of the engine: on an idle BCM2711 about
     * 2 ms of samples more at the highest rates of the transmitters.
     */
    inline constexpr std::size_t START_BURST_RESERVE_MS{4};

    /**
     * @brief Number of idle samples queued behind ring slot 0 ahead of the first sample of a transmission.
     *
     * PCM_FIFO_DEPTH samples and START_BURST_RESERVE_MS of samples on top, at most a quarter of the ring, so that
     * the lead alone never starts the engine.
     *
     * @param sampleRate Sample rate of the engine in Hz.
     * @param fifoSize   Number of samples in the DMA ring.
     */
    [[nodiscard]] constexpr std::size_t leadSamples(uint32_t sampleRate, uint32_t fifoSize) noexcept {
        const std::size_t lead{PCM_FIFO_DEPTH + (std::size_t{sampleRate} * START_BURST_RESERVE_MS / 1000)};
        return std::min(lead, std::size_t{fifoSize} / 4);
    }

    /**
     * @brief GPIO that carries the carrier (GPCLK0), the one librpitx enables.
     */
    inline constexpr int CARRIER_GPIO{4};

    /**
     * @brief Copy the sample of ring slot 0 of a DMA engine into every other slot.
     *
     * librpitx allocates the sample table of an engine without initialising it and
     * fills a slot only when a sample is set into it, so an engine that runs ahead of
     * its input in the first lap of the ring plays what the memory held - typically
     * the samples of an earlier transmission, for iqdmasync with the GPIO functions
     * in them. A slot is registerbysample words of sampletab, as the Set*Sample()
     * methods of librpitx write it.
     *
     * @tparam Engine iqdmasync or ngfmdmasync, or any type with their sampletab,
     *                registerbysample and buffersize.
     * @param dma     Engine before its start, slot 0 written.
     */
    template <typename Engine>
    void fillRingWithSlotZero(Engine& dma) {
        // The table is uncached device memory: one aligned word per access, and slot 0 is read once.
        volatile uint32_t* const table{dma.sampletab};
        const std::size_t slotWords{dma.registerbysample};
        const std::size_t tableWords{static_cast<std::size_t>(dma.buffersize) * slotWords};
        std::vector<uint32_t> slotZero(slotWords);
        for (std::size_t word{0}; word < slotWords; ++word) {
            slotZero[word] = table[word];
        }
        for (std::size_t word{slotWords}; word < tableWords; ++word) {
            table[word] = slotZero[word % slotWords];
        }
    }

    /**
     * @brief Prepare an IQ transmission so that its first sample is the first one on the air.
     *
     * The engine plays the samples that fill its empty pacing FIFO back to back,
     * starting with ring slot 0, which librpitx never writes before the start;
     * slot 0 and a lead of leadSamples() get the idle sample, so the first sample
     * of the transmission is the first one held for a whole sample period. Every
     * other slot of the ring gets it as well (fillRingWithSlotZero()). Before the
     * start librpitx counts the whole ring as free, so the input goes in blocks
     * shorter than the ring without the lead: a longer first block wraps onto lead
     * slots the engine has not played yet.
     *
     * @param dma        iqdmasync engine before its first sample.
     * @param sampleRate Sample rate the engine was constructed with, in Hz.
     * @param idleSample Sample of the lead ({0, 0} keeps the carrier off in both modes).
     * @param harmonic   Harmonic passed to SetIQSamples().
     */
    void startTransmission(iqdmasync& dma, uint32_t sampleRate, std::complex<float> idleSample, int harmonic);

    /**
     * @brief Prepare an FM transmission so that its first sample is the first one on the air.
     *
     * Slot 0, the ring and the start-up burst are handled as for iqdmasync. The engine writes
     * only the PLL fraction, so the carrier is switched on here, at the frequency of the lead,
     * once the lead is queued: a zero deviation keeps it unmodulated, which is silence in FM.
     *
     * @param dma        ngfmdmasync engine before its first sample.
     * @param sampleRate Sample rate the engine was constructed with, in Hz.
     * @param idleSample Frequency deviation of the lead in Hz.
     */
    void startTransmission(ngfmdmasync& dma, uint32_t sampleRate, float idleSample);

    /**
     * @brief Time between two readings of the play position while an engine plays its last queued samples.
     */
    inline constexpr std::chrono::microseconds DRAIN_POLL_PERIOD{100};

    /**
     * @brief Let a DMA engine play the samples queued in its ring up to the last one.
     *
     * The librpitx Set*Samples() methods return as soon as their samples are in
     * the ring, with a quarter of the ring and the last block still to play, and
     * the engine plays whatever the ring holds behind them. Half a ring of idle
     * samples goes behind the queued ones through push - more than the quarter
     * that starts an engine, less than the three quarters free when Set*Samples()
     * writes - and the play position is read until it has passed the first of
     * them: the last queued sample has then been played, also by an engine whose
     * position runs one sample ahead of the air, and the engine can be stopped.
     *
     * @tparam Engine    iqdmasync or ngfmdmasync, or any type with their buffersize and GetBufferAvailable().
     * @param dma        Engine, started or not.
     * @param idleSample Sample that transmits nothing of interest (carrier off or unmodulated).
     * @param push       Callable taking std::vector<Sample>& that blocks like Set*Samples() does.
     */
    template <typename Engine, typename Sample, typename Push>
    void drainQueuedSamples(Engine& dma, const Sample& idleSample, Push&& push) {
        std::vector<Sample> tail(dma.buffersize / 2, idleSample);
        push(tail);
        // Free slots while the play position is on the first idle sample.
        const int firstIdleFree{static_cast<int>(dma.buffersize - tail.size()) + 1};
        while (dma.GetBufferAvailable() <= firstIdleFree) {
            std::this_thread::sleep_for(DRAIN_POLL_PERIOD);
        }
    }

    /**
     * @brief Switch the carrier off and stop a DMA engine.
     *
     * librpitx stops an engine by resetting its DMA channel and then waits about 1.3 ms with
     * the registers as the last sample left them, so a carrier-on sample would stay on the air
     * that long. The clock generator of the carrier is stopped first: without it nothing reaches
     * the air, whatever the engine still writes.
     *
     * @tparam Clock  clkgpio, the base of the engine that runs the clock generator, or any type with its
     *                SetPllNumber().
     * @tparam Engine iqdmasync, ngfmdmasync or ookburst, or any type with their stop() that converts to Clock&.
     * @param dma     Engine, started or not.
     */
    template <typename Clock = clkgpio, typename Engine>
    void stopEngine(Engine& dma) {
        // The source and MASH the engines run the clock generator with, written without its enable bit.
        static_cast<Clock&>(dma).SetPllNumber(clk_pllc, 0);
        dma.stop();
    }

    /**
     * @brief Stop the DMA engine of an IQ transmission.
     *
     * When the input ended by itself, the samples still queued in the ring are
     * transmitted first; on a stop request they are discarded so the stop is immediate.
     * The carrier is switched off before the engine stops (stopEngine()).
     *
     * @param dma        iqdmasync engine, started or not.
     * @param idleSample Sample the drain tail is filled with ({0, 0} switches the carrier off).
     * @param harmonic   Harmonic passed to SetIQSamples().
     * @param inputEnded True when the input ended by itself, false on a stop request.
     */
    void stopTransmission(iqdmasync& dma, std::complex<float> idleSample, int harmonic, bool inputEnded);

    /**
     * @brief Stop the DMA engine of an FM transmission.
     *
     * When the input ended by itself, the samples still queued in the ring are
     * transmitted first; on a stop request they are discarded so the stop is immediate.
     * The carrier is switched off before the engine stops (stopEngine()).
     *
     * @param dma        ngfmdmasync engine, started or not.
     * @param idleSample Frequency deviation of the drain tail in Hz (0 keeps the unmodulated carrier).
     * @param inputEnded True when the input ended by itself, false on a stop request.
     */
    void stopTransmission(ngfmdmasync& dma, float idleSample, bool inputEnded);
}  // namespace rpitx::dma
