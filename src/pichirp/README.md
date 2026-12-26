# pichirp
Chirp transmitter: moves the carrier back and forth across a band in a sinusoidal sweep.

## Purpose
A signal that is easy to find on a waterfall: a check that the transmitter works, a quick look at the frequency response of a filter, an amplifier or a receiver across a band, or a test signal for the tuning and the passband of a receiver.

## Transmitted signal
The frequency of the carrier follows a sine wave around the center frequency: it reaches half the bandwidth to either side of it and completes one cycle in the sweep time. The amplitude is constant. The carrier is set 200 000 times a second, so the bandwidth has to stay below 200 kHz. A band that the [carrier PLL](../utils/clock/README.md) cannot cover in one piece is refused. The lower the carrier frequency, the narrower the band has to be; around certain carrier frequencies even a narrow band is refused, and a carrier frequency a little beside them is accepted.

## Reception
An SDR program with a waterfall or a spectrum analyzer shows the carrier moving across the band; a receiver tuned into the band hears it pass.

## User interface
The "_**Chirp**_" entry of the "_**Test signals**_" group of the main menu starts a sweep of 100 kHz around the frequency of the menu with a cycle of 5 seconds. The `pichirp-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pichirp-ui](./pichirp-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Center frequency of the sweep, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--bandwidth` | Hz | Width of the band the carrier sweeps, below 200000; the carrier reaches half of it to either side of the center frequency. Required. |
| `--sweep-time` | 0.0005 - 5000 s | Time of one cycle of the sweep. Required. |

## Usage
The transmitter runs until it is stopped (_Ctrl+C_). A sweep of 100 kHz with a cycle of 5 seconds:
```sh
sudo pichirp --freq 434000000 --bandwidth 100000 --sweep-time 5
```
A fast sweep of 10 kHz, twenty cycles a second:
```sh
sudo pichirp --freq 434000000 --bandwidth 10000 --sweep-time 0.05
```

## Differences from the original [rpitx]
`pichirp` replaces the transmitter of the same name of the original [rpitx].

- **Arguments.** The original transmitter took an argument that is not a number for 0; `pichirp` refuses it and names it.
- **Bandwidth.** The original transmitter accepted a bandwidth above the Nyquist limit of its sample rate without a diagnosis; `pichirp` refuses a bandwidth of 200 kHz or more.

The command of the original [rpitx]:
```sh
sudo ./pichirp 434e6 100000 5
```
The command of **rpitx-ui**:
```sh
sudo pichirp --freq 434000000 --bandwidth 100000 --sweep-time 5
```

[rpitx]: https://github.com/F5OEO/rpitx
