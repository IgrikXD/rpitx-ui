/**
 * @file dma_transmission.cpp
 * @brief Start and stop of a librpitx DMA transmission for the two sample-setter APIs.
 *
 * @author Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
 * @date 10.11.2026
 * @copyright GPL-3.0
 * @see https://github.com/IgrikXD/rpitx-ui
 * @note Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
 *       with a unified CLI, a TUI and reusable libraries for DSP and hardware control.
 */

#include "dma_transmission.h"

namespace rpitx::dma {
    void startTransmission(iqdmasync& dma, uint32_t sampleRate, std::complex<float> idleSample, int harmonic) {
        if (dma.ModeIQ == MODE_IQ) {
            dma.SetIQSample(0, idleSample, harmonic);
        } else {
            dma.SetFreqAmplitudeSample(0, idleSample, harmonic);
        }
        fillRingWithSlotZero(dma);
        std::vector<std::complex<float>> lead(leadSamples(sampleRate, dma.buffersize), idleSample);
        dma.SetIQSamples(lead.data(), lead.size(), harmonic);
    }

    void startTransmission(ngfmdmasync& dma, uint32_t sampleRate, float idleSample) {
        dma.SetFrequencySample(0, idleSample);
        fillRingWithSlotZero(dma);
        std::vector<float> lead(leadSamples(sampleRate, dma.buffersize), idleSample);
        dma.SetFrequencySamples(lead.data(), lead.size());
        // The PLL holds the frequency of the constructor until the engine starts: the lead first, then the carrier.
        dma.clkgpio::SetFrequency(idleSample);
        dma.enableclk(CARRIER_GPIO);
    }

    void stopTransmission(iqdmasync& dma, std::complex<float> idleSample, int harmonic, bool inputEnded) {
        if (inputEnded) {
            drainQueuedSamples(dma, idleSample, [&dma, harmonic](std::vector<std::complex<float>>& tail) {
                dma.SetIQSamples(tail.data(), tail.size(), harmonic);
            });
        }
        stopEngine(dma);
    }

    void stopTransmission(ngfmdmasync& dma, float idleSample, bool inputEnded) {
        if (inputEnded) {
            drainQueuedSamples(dma, idleSample, [&dma](std::vector<float>& tail) {
                dma.SetFrequencySamples(tail.data(), tail.size());
            });
        }
        stopEngine(dma);
    }
}  // namespace rpitx::dma
