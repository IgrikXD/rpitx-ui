# piopera
Opera beacon transmitter: sends a callsign in the Opera mode of EA5HVK, a slow on-off keying of the carrier for weak-signal propagation tests.

## Purpose
A beacon for the amateur bands that Opera stations receive and report, from the fast Op05 mode of the VHF and UHF bands to the slow Op16 and Op32 modes of the LF band.

## Transmitted signal
One transmission is 239 symbols of on-off keying of the carrier, which carry the callsign with its error correction as the Opera program codes it. A symbol lasts 128 ms in the Op05 mode and twice as long in every following mode:

| Mode | Symbol | Transmission |
|:---|:---|:---|
| `op05` | 128 ms | 31 s |
| `op1` | 256 ms | 61 s |
| `op2` | 512 ms | 2 min |
| `op4` | 1.024 s | 4 min |
| `op8` | 2.048 s | 8 min |
| `op16` | 4.096 s | 16 min |
| `op32` | 8.192 s | 33 min |

## Reception
The Opera program receives the carrier as a 1500 Hz tone: the receiver is in USB mode and tuned 1500 Hz below the carrier frequency, and the program is set to the mode that was sent.

## User interface
The "_**Opera**_" entry of the "_**Digital modes**_" group of the main menu asks for the callsign and for the Opera mode ("_**Op05**_" - "_**Op32**_"). The `piopera-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![piopera-ui](./piopera-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, 1500 Hz above the dial frequency of a USB receiver, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--callsign` | Callsign | One or two letters or digits, a digit and one to three letters (_e.g. `Q1A`, `Q0CAL`, `QA1ABC`_); letters are sent in upper case. A callsign the code cannot carry is refused. Required. |
| `--mode` | `op05`, `op1`, `op2`, `op4`, `op8`, `op16`, `op32` | Opera mode, named after the transmission time in minutes. `op05` by default. |

## Usage
The transmission ends with the last symbol or on a stop (_Ctrl+C_). A callsign in the Op05 mode:
```sh
sudo piopera --freq 434000000 --callsign Q0CAL
```
The same callsign in the Op2 mode:
```sh
sudo piopera --freq 434000000 --callsign Q0CAL --mode op2
```

## Differences from the original [rpitx]
`piopera` replaces the transmitter of the same name of the original [rpitx].

- **Last symbol.** The original transmitter never sent the last of the 239 symbols, a carrier-on symbol for about half of the callsigns.
- **Callsign.** The original transmitter copied the callsign into a buffer of 7 bytes: a callsign of seven characters wrote past its end and was cut (_"QA1ABCD" was sent as "QA1ABC"_), and a callsign the code cannot carry went out as the frame of another one (_"QA10RS" as "QA2 RS"_).
- **GPIO pins.** The DMA engine of the original transmitter switched GPIO 0 to another function and GPIO 1 - 3 and 5 - 9 to inputs, the I2C pins GPIO 2 / 3 among them, and left them so. `piopera` keeps the functions of the other GPIO pins.
- **Mode.** The original transmitter read the mode as a number without a check: "0" divided by zero, and any other number was taken as a mode.

The command of the original [rpitx] (_the mode as the transmission time in minutes_):
```sh
sudo ./piopera Q0CAL 0.5 434e6
```
The command of **rpitx-ui**:
```sh
sudo piopera --freq 434000000 --callsign Q0CAL --mode op05
```

[rpitx]: https://github.com/F5OEO/rpitx
