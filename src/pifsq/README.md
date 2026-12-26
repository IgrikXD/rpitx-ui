# pifsq
Fast Simple QSO (_FSQ_) transmitter: sends a text message in the FSQ mode of ZL2AFP and ZL1BPU, a keyboard chat mode of the amateur HF bands.

## Purpose
Text messages for FSQ stations: a directed message of the FSQCall protocol for one station or for all stations, an undirected message for a chat, or a test signal for an FSQ decoder.

## Transmitted signal
The message is a sentence that starts with the callsign of the sender, sent in a varicode as steps between 33 tones spaced 8.79 Hz apart, one tone per symbol of 512, 341, 256 or 171 ms (_FSQ 2, 3, 4.5 or 6_). The tones lie 1350 - 1631 Hz above the carrier frequency, and the rounding error of each frequency sample is carried into the next sample, so they keep their spacing on every band. The message is sent once.

## Reception
A receiver in USB mode tuned to the carrier frequency hears the tones at 1350 - 1631 Hz, where FSQ decoders look for them by default. An FSQ decoder reads the message whatever FSQ mode it was sent in (_e.g. fldigi in its FSQ mode_).

## User interface
The "_**FSQ**_" entry of the "_**Digital modes**_" group of the main menu asks for your callsign, the message type ("_**Directed**_" or "_**Undirected**_"), the callsign of the destination of a directed message, the message and the FSQ mode ("_**FSQ-2**_", "_**FSQ-3**_", "_**FSQ-4.5**_" or "_**FSQ-6**_"). The `pifsq-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pifsq-ui](./pifsq-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the frequency a receiver is tuned to in USB mode, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--callsign` | Callsign | Callsign of the sender, sent as it is written (_FSQ stations write theirs in lower case_): 1 - 19 letters, digits or `/`. Required. |
| `--message` | Text | Message in printable ASCII characters; a lower-case letter, a space or a period takes one symbol, any other character two. Required. |
| `--mode` | `2`, `3`, `4.5`, `6` | FSQ mode, the nominal baud rate. `2` by default. |
| `--type` | `directed`, `undirected` | Message type: a sentence of the FSQCall protocol for the station of `--to`, or a plain FSQ sentence, which the stations with FSQCall switched off print. `directed` by default. |
| `--to` | Callsign | Destination of a directed message, as that station writes its callsign (_1 - 19 letters, digits or `/`_), or `allcall` for all stations. `allcall` by default. Refused with `--type undirected`. |

## Usage
The transmission ends with the message or on a stop (_Ctrl+C_). A message for all stations in the FSQ 2 mode:
```sh
sudo pifsq --freq 434000000 --callsign q0cal --message "hello world from rpitx-ui"
```
A message for the station of one callsign in the FSQ 6 mode:
```sh
sudo pifsq --freq 434000000 --callsign q0cal --to q1rpi --message "your signal is good here" --mode 6
```

## Differences from the original [rpitx]
`pifsq` replaces the transmitter of the same name of the original [rpitx].

- **Callsign.** The original transmitter sent every message under the fixed callsign `F5OEO`; `--callsign` sets yours.
- **Modes and message types.** The original transmitter sent FSQ 2 only, as a directed message; `--mode`, `--type` and `--to` select the other FSQ modes, undirected messages and the destination.
- **Tones.** The tones of the original transmitter started 1000 Hz above the carrier frequency instead of 1350 Hz, and they were rounded down to the frequency step of the PLL, so that a receiver could read other characters.
- **Long messages.** A text of more than 26 characters, the destination included, wrote past the end of the buffer of the original transmitter.
- **Stop.** A stopped process of the original transmitter left the carrier on the air.

The command of the original [rpitx] (_the first word of its text is the destination_):
```sh
sudo ./pifsq "allcall test" 434e6
```
The command of **rpitx-ui**:
```sh
sudo pifsq --freq 434000000 --callsign q0cal --message "test"
```

[rpitx]: https://github.com/F5OEO/rpitx
