# pirtty
Radioteletype (_RTTY_) transmitter: sends a text message in the Baudot code as frequency shift keying.

## Purpose
RTTY as the amateur bands use it: a call, a beacon text or a test signal for an RTTY decoder.

## Transmitted signal
The message is sent in the ITA2 alphabet with the figures case of the US teleprinters: a start bit, five data bits and 1.5 stop bits per character at 45.45, 50 or 75 baud, with a shift of 170 Hz. The space tone lies 1000 Hz above the carrier frequency, the mark tone 1170 Hz above it. Two letters shift codes (_LTRS_) open the transmission, the message stands on a line of its own, and the figures shift is sent again in front of a figure that follows a space. The message is sent once.

## Reception
A receiver in USB mode tuned to the carrier frequency hears the space tone at 1000 Hz and the mark tone at 1170 Hz. An RTTY decoder set to the baud rate of the mode and a shift of 170 Hz prints the message (_e.g. fldigi in its RTTY-45, RTTY-50 or RTTY-75N mode_).

## User interface
The "_**RTTY**_" entry of the "_**Digital modes**_" group of the main menu asks for the message and for the RTTY mode ("_**RTTY-45**_", "_**RTTY-50**_" or "_**RTTY-75**_"). The `pirtty-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pirtty-ui](./pirtty-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the frequency a receiver is tuned to in USB mode, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--message` | Text | Message in the ITA2 alphabet: Latin letters (_sent in upper case_), digits, space, CR, LF, BELL and `! " # $ & ' ( ) , - . / : ; ?`. A message with another character is refused. Required. |
| `--mode` | `45`, `50`, `75` | Baud rate: 45.45, 50 or 75 baud. `45` by default. |

## Usage
The transmission ends with the message or on a stop (_Ctrl+C_). A call at 45.45 baud:
```sh
sudo pirtty --freq 434000000 --message "RYRYRY CQ CQ DE Q0CAL K"
```
The same call at 75 baud:
```sh
sudo pirtty --freq 434000000 --message "RYRYRY CQ CQ DE Q0CAL K" --mode 75
```

## Differences from the original [rpitx]
`pirtty` replaces the transmitter of the same name of the original [rpitx].

- **Modes.** `--mode` selects 45.45, 50 or 75 baud; the original transmitter sent 45.45 baud only, with two stop bits instead of 1.5.
- **End of the message.** The original transmitter stopped before the last character of the message had been sent.
- **Figures.** The original transmitter did not repeat the figures shift after a space, so decoders that unshift on space printed the figures after a space as letters (_"456" as "RTY"_).
- **Characters.** The original transmitter swapped CR and LF, sent "@" as the "$" of the figures case and read past the end of its code table for a character the ITA2 alphabet does not have; `pirtty` refuses such a message.
- **Long messages.** The original transmitter copied the message into a buffer of 44 bytes, so a longer message overwrote the memory after it.
- **Shift.** The tones of the original transmitter were rounded to the frequency step of the PLL, so the 170 Hz shift was off by up to one step; `pirtty` carries the rounding error of each frequency sample into the next sample, and the shift stays at 170 Hz on every band.

The command of the original [rpitx]:
```sh
sudo ./pirtty 434e6 1000 "RYRYRY CQ CQ DE Q0CAL K"
```
The command of **rpitx-ui** (_the space tone, the second argument of the original command, is always 1000 Hz_):
```sh
sudo pirtty --freq 434000000 --message "RYRYRY CQ CQ DE Q0CAL K"
```

[rpitx]: https://github.com/F5OEO/rpitx
