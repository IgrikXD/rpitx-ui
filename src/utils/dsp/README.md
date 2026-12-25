# dsp
Signal processing blocks for sampled audio: filters, an automatic gain control and a Hilbert transformer.

## Purpose
For the transmitters that modulate audio. Their processing chains limit the audio band, level the audio and, for single-sideband modulation, turn it into an analytic signal with these blocks.

## Features
- **Filters.** Second-order IIR sections: Butterworth high-pass and low-pass designs with a configurable pole-pair Q, so that sections cascade into a filter of a higher order, and a first-order shelf that raises the high frequencies by a pre-emphasis time constant.
- **Automatic gain control.** IQ and real samples are leveled with a fast attack and a slow decay. The control brings the signal to a target level, never raises the gain above its limit and holds its envelope below a gate level, so a pause does not raise the gain.
- **Analytic signal.** A Blackman-windowed FIR Hilbert transformer turns real audio into the analytic signal that single-sideband modulation needs.
