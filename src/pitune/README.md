# pitune
Carrier transmitter: switches on a continuous unmodulated carrier.

## Purpose
A reference signal: tuning an antenna, a filter or an amplifier, checking a receiver, or measuring the [crystal error of the board](../../README.md#crystal-error-of-the-board) against a calibrated receiver.

## Transmitted signal
An unmodulated carrier at the requested frequency. It is programmed straight into the PLL that feeds the clock generator of GPIO 4, so no DMA engine runs. A carrier that has no PLL setting on the board is refused with the reason; every supported board accepts 150 kHz - 1000 MHz. The carrier stays on until the transmitter is stopped.

## Reception
Any receiver: in CW or SSB mode the carrier is a steady tone, an SDR program shows a single line at the carrier frequency.

## User interface
The "_**Tune**_" entry of the main menu switches the carrier on at the frequency of the menu.  
![rpitx-ui-tune-mode](../../doc/rpitx-ui-tune-mode.gif)

## Parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. |
| `--ppm` | ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |

## Usage
The carrier stays on until the transmitter is stopped (_Ctrl+C_):
```sh
sudo pitune --freq 434000000
```
A carrier for a crystal error measurement, without any correction:
```sh
sudo pitune --freq 434000000 --ppm 0
```

## Differences from the original [rpitx]
`pitune` replaces the `tune` transmitter of the original [rpitx].

- **Frequency.** The original transmitter stored the carrier frequency as `float`: a carrier above 16.8 MHz was rounded to the nearest value this type holds, by up to 16 Hz at 434 MHz.
- **Carriers without a PLL setting.** It programmed the PLL with a multiplier out of its range when `librpitx` found no setting for the requested frequency; `pitune` refuses such a carrier.
- **Arguments.** It took an argument that is not a number for 0; `pitune` refuses it and names it.
- **GPIO pins.** It reset GPIO 20 to an input on exit although the carrier never used it.

The command of the original [rpitx] and the one of **rpitx-ui**:
```sh
sudo tune -f 434e6
sudo pitune --freq 434000000
```

[rpitx]: https://github.com/F5OEO/rpitx
