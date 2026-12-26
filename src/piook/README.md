# piook
On-off keying (_OOK_) transmitter: keys the carrier on and off with the pulses and gaps of a keying sequence.

## Purpose
The frames of the devices that signal with a keyed carrier, such as remote controls and wireless sensors: on-off keying is a modulation, not a protocol, so the sequence can carry the frame of any protocol in any line code.

## Transmitted signal
The message is the keying sequence itself: a string of 1 and 0, the carrier on or off for a symbol time each, or the durations of its pulses and gaps in microseconds, the way receivers and signal analyzers list them. The sequence is sent the requested number of times with a pause between the repetitions as one transmission, timed on a grid of 10 us with every edge at the step nearest to its place. A transmission holds at most 16 384 pulses and gaps, one longer than 163.83 ms counting for several.

## Reception
The receiver of the protocol that the sequence carries, on the carrier frequency. With an SDR receiver, a decoder of such devices reads the frame (_e.g. `rtl_433`_).

## User interface
The "_**OOK**_" entry of the "_**Digital modes**_" group of the main menu asks for the message type ("_**Symbols**_" or "_**Timings**_"), the sequence, the symbol time of a message of symbols, the repeat count and the pause between the repetitions. The `piook-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![piook-ui](./piook-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `433920000` or `433.92e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--message` | Text | Keying sequence, written as `--type` says. Required. |
| `--type` | `symbols`, `timings` | Message type. `symbols`: a string of 1 and 0, white space is ignored. `timings`: durations of at least 10 microseconds, separated by white space or commas, a pulse for a positive and a gap for a negative one, or pulses and gaps in turn, starting with a pulse, when none is negative. `symbols` by default. |
| `--symbol-time` | Microseconds | Duration of a symbol, at least 10. Required with `--type symbols`, refused with `--type timings`. |
| `--repeat` | Count | Number of times the sequence is sent. `1` by default. |
| `--pause` | Microseconds | Pause between the repetitions: 0 or at least 10. `0` by default. |

## Usage
The transmission ends with the last repetition or on a stop (_Ctrl+C_). A sequence of symbols of 500 us, sent three times with a pause of 10 ms:
```sh
sudo piook --freq 433920000 --message "1010101001010101" --symbol-time 500 --repeat 3 --pause 10000
```
The same sequence as the durations of its pulses and gaps:
```sh
sudo piook --freq 433920000 --type timings --message "500 -500 500 -500 500 -500 500 -1000 500 -500 500 -500 500 -500 500" --repeat 3 --pause 10000
```

## Differences from the original [rpitx]
`piook` replaces the `sendook` transmitter of the original [rpitx].

- **Timing.** The original transmitter shortened the start of every message, the first pulse of one that begins with a 1, cut every duration down to a multiple of 10 us and paused longer between the repetitions than requested. `piook` puts every edge at the step of the 10 us grid nearest to its place.
- **Durations.** `--type timings` takes the pulses and gaps of a frame as they are measured; the original transmitter took one duration for every 0 and one for every 1.
- **Messages with a space.** The original transmitter wrote past the end of a buffer when its message had a space, the separator its help allows.
- **Long messages.** The original transmitter took GPU memory in proportion to the duration of the message without a limit.
- **Errors.** The original transmitter reported success when a mistyped repeat count had made it send nothing.
- **Stop.** The original transmitter did not end the message in progress on a stop signal; `piook` stops at once.

The command of the original [rpitx] (_without `-r` and `-p` it sent the message three times with a pause of 1 ms; different durations of `-0` and `-1` need `--type timings`; its dry run `-d` has no counterpart_):
```sh
sudo ./sendook -f 433.92M -0 500 -1 500 -r 3 -p 10000 1010101001010101
```
The command of **rpitx-ui**:
```sh
sudo piook --freq 433920000 --message "1010101001010101" --symbol-time 500 --repeat 3 --pause 10000
```

[rpitx]: https://github.com/F5OEO/rpitx
