# pinfm
Narrowband frequency modulation (_NFM_) transmitter: sends an audio file or an audio stream as an FM signal with a peak deviation of +-5 kHz or +-2.5 kHz.

## Purpose
Voice-grade FM as handheld and mobile radios use it: a test signal for an NFM receiver or a scanner, or an announcement on a 25 kHz channel of the amateur VHF / UHF bands (_wide_) or on a 12.5 kHz channel (_narrow_).

## Transmitted signal
The audio is downmixed to mono and resampled to 48 kHz, passes a 30 Hz high-pass filter, a 3 kHz Butterworth low-pass filter of the fourth order and an AGC and is clamped to full scale, which shifts the carrier by the peak deviation of the mode. No pre-emphasis is applied.

## Reception
An FM receiver or a scanner in NFM mode on the carrier frequency: a 25 kHz channel for the wide mode, a 12.5 kHz channel for the narrow one. With an SDR receiver, any program that has an NFM demodulator.

## User interface
The "_**NFM**_" entry of the "_**Analog modes**_" group of the main menu asks for the audio file, the deviation mode ("_**Wide**_" or "_**Narrow**_") and the playback mode ("_**loop**_" or "_**once**_"). The `pinfm-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pinfm-ui](./pinfm-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--audio` | Path | Audio file in a format libsndfile supports, mono or stereo, with a sample rate of 8 - 192 kHz. Either `--audio` or `--stdin` is required. |
| `--stdin` | N/A | Read the audio from stdin instead of a file: a stream with a header, in the same formats with [a few exceptions](../utils/audio/README.md). |
| `--loop` | N/A | Replay the audio file from its start when it ends. Refused with `--stdin`. |
| `--mode` | `narrow`, `wide` | Peak deviation: +-2.5 kHz or +-5 kHz. `wide` by default. |

## Usage
The transmission runs until the audio ends or the transmitter is stopped (_Ctrl+C_). A sample file of **rpitx-ui** on a 12.5 kHz channel, repeated:
```sh
sudo pinfm --freq 434000000 --audio /usr/share/rpitx-ui/Sample-WAV-Mono-audio-48kHz-16bit.wav --mode narrow --loop
```
A 1 kHz test tone of 10 seconds from a pipe:
```sh
ffmpeg -loglevel error -f lavfi -i sine=frequency=1000:duration=10 -f wav - | sudo pinfm --freq 434000000 --stdin
```

## Differences from the original [rpitx]
`pinfm` replaces the NFM pipeline of the original [rpitx], which has no NFM transmitter: a shell pipeline sent the audio through `csdr` stages into `rpitx`, its general-purpose transmitter, as frequency samples.

- **Deviation.** `--mode` selects the deviation of a 25 kHz or of a 12.5 kHz channel; the pipeline had one fixed gain (_`csdr gain_ff 7000`: +-7 kHz for a sample at full scale_).
- **Audio processing.** A low-pass filter keeps the audio band at 3 kHz and an AGC levels it; the pipeline had neither.
- **Input.** `pinfm` decodes the audio file and converts its sample rate and channels; the pipeline took the bytes of the file for 16-bit samples (_`csdr convert_i16_f`_).

The command of the original [rpitx] (_frequency in kHz_):
```sh
(while true; do cat sampleaudio.wav; done) | csdr convert_i16_f | csdr gain_ff 7000 | csdr convert_f_samplerf 20833 | sudo ./rpitx -i- -m RF -f 434000
```
The command of **rpitx-ui**:
```sh
sudo pinfm --freq 434000000 --audio sampleaudio.wav --loop
```

[rpitx]: https://github.com/F5OEO/rpitx
