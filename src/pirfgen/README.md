# pirfgen
Wideband RF generator: fills a band around the carrier frequency with noise, a fast sweep or hopping tones.

## Purpose
Test signals for the laboratory: interference tests in a shielded room, the sensitivity, selectivity and blocking of a receiver, the response of an RF front end or a filter, and the resilience of a radio protocol.

## Transmitted signal
The carrier keeps a constant amplitude while its frequency is set up to 500 000 times a second within the bandwidth around the center frequency:

- **Noise.** Uniform pseudo-random frequency offsets within the bandwidth, each held for about 8 / bandwidth seconds (_40 us at 200 kHz_), so that the spectrum stays close to the bandwidth instead of spreading over the whole sample rate.
- **Sweep.** A linear sawtooth ramp across the band, about 1000 times a second.
- **Multitone.** Random hopping between equidistant tones spread over the band, about 10 000 hops a second at the default sample rate.

The bandwidth has to stay below the sample rate. A band that the [carrier PLL](../utils/clock/README.md) cannot cover in one piece is refused. The lower the carrier frequency, the narrower the band has to be; around certain carrier frequencies even a narrow band is refused, and a carrier frequency a little beside them is accepted.

## Reception
A spectrum analyzer or an SDR program with a waterfall shows the occupied band.

## User interface
The "_**RFgen**_" entry of the "_**Test signals**_" group of the main menu asks for the generator mode ("_**Noise**_", "_**Sweep**_" or "_**Multitone**_"), the bandwidth and, for "_**Multitone**_", the number of tones. The `pirfgen-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pirfgen-ui](./pirfgen-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Center frequency of the band, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--bandwidth` | Hz | Width of the band: at least 1 Hz and below `--sample-rate`. Required. |
| `--sample-rate` | 10000 - 500000 Hz | Number of frequency samples per second. `500000` by default. |
| `--mode` | `noise`, `sweep`, `multitone` | Generator mode. `noise` by default. |
| `--tone-count` | 2 - 1024 | Number of equidistant tones. Required with `--mode multitone`, refused with the other modes. |

## Usage
The transmitter runs until it is stopped (_Ctrl+C_). Noise 200 kHz wide:
```sh
sudo pirfgen --freq 434000000 --bandwidth 200000
```
Eight tones hopping within 100 kHz:
```sh
sudo pirfgen --freq 434000000 --bandwidth 100000 --mode multitone --tone-count 8
```

## Differences from the original [rpitx]
`pirfgen` has no counterpart in the original [rpitx].

[rpitx]: https://github.com/F5OEO/rpitx
