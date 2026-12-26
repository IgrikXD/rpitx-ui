# pitune
Carrier transmitter: switches on a continuous unmodulated carrier.

## Purpose
A reference signal: tuning an antenna, a filter or an amplifier, checking a receiver, or measuring the [crystal error of the board](../../README.md#crystal-error-of-the-board) against a calibrated receiver.

## Transmitted signal
An unmodulated carrier at the requested frequency. It is programmed straight into the PLL that feeds the clock generator of GPIO 4, so no DMA engine runs. A carrier that has no PLL setting on the board is refused; every supported board accepts 150 kHz - 1000 MHz.

## Reception
Any receiver: in CW mode, or in SSB mode tuned beside it, the carrier is a steady tone; an SDR program shows a single line at the carrier frequency.

## User interface
The "_**Tune**_" entry of the "_**Test signals**_" group of the main menu switches the carrier on at the frequency of the menu. The `pitune-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pitune-ui](./pitune-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |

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
- **Carriers without a PLL setting.** The original transmitter programmed the PLL with a multiplier out of its range when `librpitx` found no setting for the requested frequency, and it ran the PLL below its 600 MHz minimum for the lowest carriers of its help (_from 50 kHz_); `pitune` refuses these carriers.
- **Arguments.** The original transmitter took an argument that is not a number for 0; `pitune` refuses it and names it.
- **GPIO pins.** The original transmitter reset GPIO 20 to an input on exit although the carrier never used it.
- **Crystal error.** The `-p` option of the original transmitter took the error with the opposite sign: `-p 10` is `--ppm -10`.
- **Exit.** The `-e` option of the original transmitter, which ended the program with the carrier left on, has no counterpart: `pitune` switches the carrier off when it stops.

The command of the original [rpitx]:
```sh
sudo ./tune -f 434e6
```
The command of **rpitx-ui**:
```sh
sudo pitune --freq 434000000
```

[rpitx]: https://github.com/F5OEO/rpitx
