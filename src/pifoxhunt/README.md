# pifoxhunt
Fox hunting transmitter: sends the Morse code of a transmitter of an amateur radio direction finding (_ARDF_) competition in the cycle that the competition rules define.

## Purpose
The hidden transmitters and the finish beacon of a fox hunt by the IARU rules for ARDF championships: a classic competition on the 3.5 MHz or the 144 MHz band, or a training course with a single transmitter.

## Transmitted signal
The finish beacon sends `MO` continuously. Transmitters 1 - 5 send `MOE`, `MOI`, `MOS`, `MOH` or `MO5` in their minute of every five minutes of the system clock, so transmitters with synchronized clocks take turns. The code is keyed at 8 - 15 words per minute as a keyed carrier (_A1A, the emission of the 3.5 MHz band_) or as a keyed carrier modulated by a 1000 Hz tone (_A2A, the emission of the 144 MHz band, at a modulation depth of about 77 %_). With a callsign, `DE` and the callsign follow the last code of every minute the transmitter operates in; the finish beacon then pauses until the next minute starts.

## Reception
A direction finding receiver of the band, or any receiver in CW mode for A1A and in AM mode for A2A. The code is read by ear or by a Morse decoder (_e.g. `multimon-ng`_).

## User interface
The "_**Foxhunt**_" entry of the "_**Digital modes**_" group of the main menu asks for the transmitter ("_**MO**_", the finish beacon, or "_**MOE**_" - "_**MO5**_"), the emission mode ("_**A1A**_" or "_**A2A**_"), the keying speed and an optional callsign. The `pifoxhunt-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pifoxhunt-ui](./pifoxhunt-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `3550000` or `144.5e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--code` | `MO`, `MOE`, `MOI`, `MOS`, `MOH`, `MO5` | Transmitter code: the finish beacon, which transmits continuously, or transmitter 1 - 5, which transmits in minute 1 - 5 of every five minutes. `MO` by default. |
| `--mode` | `A1A`, `A2A` | Emission mode: keyed carrier, or keyed carrier modulated by a 1000 Hz tone. `A1A` by default. |
| `--wpm` | 8 - 15 | Keying speed in words per minute. `8` by default. |
| `--callsign` | Callsign | Callsign sent as `DE <callsign>`: 1 - 15 letters, digits or `/`; letters are sent in upper case. No identification by default. |

## Usage
The transmitter runs until it is stopped (_Ctrl+C_). The finish beacon of a 3.5 MHz competition:
```sh
sudo pifoxhunt --freq 3550000
```
Transmitter 1 of a 144 MHz competition with a callsign, at 10 words per minute:
```sh
sudo pifoxhunt --freq 144500000 --code MOE --mode A2A --wpm 10 --callsign Q0CAL
```

## Differences from the original [rpitx]
`pifoxhunt` replaces the `foxhunt` transmitter of the original [rpitx].

- **Signal.** The original transmitter sent no Morse code: it switched an unmodulated carrier between two frequencies every second and so transmitted all the time. `pifoxhunt` sends the codes, the speeds, the emission modes and the five-minute cycle of the ARDF rules.
- **Second frequency.** The original transmitter could send its second frequency somewhere else, a whole step of the [PLL multiplier](../utils/clock/README.md) away.
- **Arguments.** The original transmitter crashed when its frequency shift was left out.

The command of the original [rpitx] (_its first frequency lay 1100 Hz above the first argument; the second argument is the distance of the second frequency, which has no counterpart_):
```sh
sudo ./foxhunt 434e6 90000
```
The command of **rpitx-ui**:
```sh
sudo pifoxhunt --freq 434000000
```

[rpitx]: https://github.com/F5OEO/rpitx
