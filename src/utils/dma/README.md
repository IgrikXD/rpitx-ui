# dma
Start and end of a transmission through the DMA engines of `librpitx`, so that the input goes on the air from its first sample to its last.

## Purpose
For every transmitter that feeds a DMA engine of `librpitx`: the frequency samples of the FM engine or the IQ samples of the IQ engine. The transmitter hands its engine over before the first sample and behind the last one; what the engine does at both ends is dealt with here.

## Features
- **First sample.** A DMA engine plays the samples that fill its empty pacing FIFO back to back (_more than the 64 of the FIFO at the higher rates_). Idle samples absorb this start-up burst, so the first sample of the input is the first one held for a whole sample period.
- **Idle ring.** Every slot of the sample ring of the engine holds the idle sample before the start, so an engine that runs ahead of a late input at the start plays the idle sample instead of the samples an earlier transmission left in its memory. Later in the transmission, an engine that waits for its input repeats the samples it already holds: the producer of a stream has to deliver its data at least as fast as it is transmitted.
- **Last sample.** When the input ends by itself, the engine plays the samples still queued in its ring (_about 60 ms of audio at 48 kHz_) and stops right after the last one. On a stop request they are discarded, so the transmission ends at once.
- **Carrier.** The carrier goes on when the transmission starts, not while its DMA engine is set up, and goes off before the engine stops.
