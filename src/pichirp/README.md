# pichirp
Chirp transmitter: moves the carrier back and forth across a band in a sinusoidal sweep.

## Purpose
A signal that is easy to find on a waterfall: a check that the transmitter works, a quick look at the frequency response of a filter, an amplifier or a receiver across a band, or a test signal for the tuning and the passband of a receiver.

## Transmitted signal
The frequency of the carrier follows a sine wave around the center frequency: it reaches half the bandwidth to either side of it and completes one cycle in the sweep time. The amplitude is constant. The carrier is set 200 000 times a second, so the bandwidth has to stay below 200 kHz. The band has to fit between two integer steps of the PLL multiplier, which lie the closer together the lower the carrier frequency is; a band that does not fit is refused. The sweep goes on until the transmitter is stopped.

## Reception
An SDR program with a waterfall or a spectrum analyzer shows the carrier moving across the band; a receiver tuned into the band hears it pass.

## User interface
The "_**Chirp**_" entry of the main menu starts a sweep of 100 kHz around the frequency of the menu with a cycle of 5 seconds.  
![rpitx-ui-chirp-mode](../../doc/rpitx-ui-chirp-mode.gif)

## Parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Center frequency of the sweep, e.g. `434000000` or `434e6`. Required. A frequency that the [carrier PLL](../utils/clock/README.md) cannot be set up for is refused. |
| `--ppm` | -200 - 200 ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--bandwidth` | Hz | Width of the band the carrier sweeps, below 200000; the carrier reaches half of it to either side of the center frequency. Required. |
| `--sweep-time` | Seconds | Time of one cycle of the sweep, from 0.0005 to 5000. Required. |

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
- **Bandwidth.** It accepted a bandwidth above the Nyquist limit of its sample rate without a diagnosis; `pichirp` refuses a bandwidth of 200 kHz or more.
- **Signals.** It ended its transmission on any signal it could catch, a resized terminal included; `pichirp` installs its handler for the stop signals only.

The command of the original [rpitx] and the one of **rpitx-ui**:
```sh
sudo ./pichirp 434e6 100000 5
sudo pichirp --freq 434000000 --bandwidth 100000 --sweep-time 5
```

[rpitx]: https://github.com/F5OEO/rpitx
