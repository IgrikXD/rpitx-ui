# pimorse
Morse code (_CW_) transmitter: keys the carrier on and off with the Morse code of a text message.

## Purpose
Telegraphy for the amateur bands: a CQ call, a beacon text or a test signal for a CW receiver or a Morse decoder.

## Transmitted signal
The unmodulated carrier is keyed on and off (_A1A_) at 1 - 200 words per minute with the timing of the reference word PARIS: a dit lasts 1.2 / WPM seconds, a dah three dits, the gap between two characters three dits and the gap between two words seven. The code table of the [morse](../utils/morse/README.md) library holds the letters, the digits and the common punctuation; a message with a character without a code is refused. The message is sent once.

## Reception
A receiver in CW mode on the carrier frequency, or in SSB mode beside it, where the carrier is heard as a tone. The code is read by ear or by a Morse decoder (_e.g. `multimon-ng`_).

## User interface
The `pimorse-ui` command starts the UI of the mode: its menu holds "_**Transmit**_" and the [shared settings](../utils/ui/README.md). "_**Transmit**_" asks for the message and for the speed in words per minute.  
![pimorse-ui](./pimorse-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--message` | Text | Message in the characters of the code table: Latin letters (_sent whatever their case_), digits, space and `! " ' ( ) + , - . / : ; = ? @`. A message with another character is refused. Required. |
| `--wpm` | 1 - 200 | Speed in words per minute. Required. |
| `-h`, `--help` | N/A | Print the help message and exit. |

## Usage
The transmission ends with the message; a stop (_Ctrl+C_) ends it after the character in progress. A CQ call at 20 words per minute:
```sh
sudo pimorse --freq 434000000 --message "CQ CQ DE Q0CAL K" --wpm 20
```

## Differences from the original [rpitx]
`pimorse` replaces the `morse` transmitter of the original [rpitx].

- **Timing.** A dit lasts 1.2 / WPM seconds. The original transmitter made it about 4 % longer and left out the last dit of the gap after every character and of every word space.
- **Characters.** The code table has 15 punctuation characters besides the letters, the digits and the space of the original one. At any other character the original transmitter dereferenced a null pointer; `pimorse` refuses a message with such a character.
- **Symbol buffer.** The original transmitter wrote one byte past the end of its symbol buffer with every character.

The command of the original [rpitx]:
```sh
sudo ./morse 434e6 20 "CQ CQ DE Q0CAL K"
```
The command of **rpitx-ui**:
```sh
sudo pimorse --freq 434000000 --message "CQ CQ DE Q0CAL K" --wpm 20
```

[rpitx]: https://github.com/F5OEO/rpitx
