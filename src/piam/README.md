# piam
Amplitude modulation (_AM_) transmitter: sends an audio file or an audio stream as a double-sideband AM signal with a full carrier.

## Purpose
Audio for AM receivers: a test signal for the AM mode of a communication receiver, a scanner or an SDR receiver, or a transmission that the simplest receiver can hear.

## Transmitted signal
The audio is downmixed to mono and resampled to 48 kHz, passes a 30 Hz high-pass filter, a 4.5 kHz low-pass filter and an AGC and becomes the envelope of the carrier (_0.5 x (1 + 0.9 x audio)_), so the signal is 9 kHz wide. The Raspberry Pi has no DAC for the amplitude: the envelope is set through the drive strength of the GPIO pad, which has eight steps, while the carrier frequency stays fixed.

## Reception
An AM receiver tuned to the carrier frequency, with a filter at least 9 kHz wide. With an SDR receiver, any program that has an AM demodulator.

## User interface
The "_**AM**_" entry of the "_**Analog modes**_" group of the main menu asks for the audio file and for the playback mode ("_**loop**_" or "_**once**_"). The `piam-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![piam-ui](./piam-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--audio` | Path | Audio file in a format libsndfile supports, mono or stereo, with a sample rate of 8 - 192 kHz. Either `--audio` or `--stdin` is required. |
| `--stdin` | N/A | Read the audio from stdin instead of a file: a stream with a header, in the same formats with [a few exceptions](../utils/audio/README.md). |
| `--loop` | N/A | Replay the audio file from its start when it ends. Refused with `--stdin`. |

## Usage
The transmission runs until the audio ends or the transmitter is stopped (_Ctrl+C_). A sample file of **rpitx-ui**, repeated:
```sh
sudo piam --freq 434000000 --audio /usr/share/rpitx-ui/Sample-WAV-Mono-audio-48kHz-16bit.wav --loop
```
A 1 kHz test tone of 10 seconds from a pipe:
```sh
ffmpeg -loglevel error -f lavfi -i sine=frequency=1000:duration=10 -f wav - | sudo piam --freq 434000000 --stdin
```

## Differences from the original [rpitx]
`piam` replaces the AM pipeline of the original [rpitx]: a shell pipeline that sent the audio through `csdr` stages into `rpitx`, its general-purpose transmitter, as IQ samples. The menu of the original [rpitx] describes the mode as "_Amplitude Modulation (Poor quality)_".

- **Carrier.** The pipeline formed its signal with `csdr dsb_fc`, which adds no carrier, and fed it to `rpitx` in the `IQFLOAT` mode, so the AM envelope was not reproduced and the signal on the air had no constant carrier. `piam` sends the carrier with its envelope.
- **Audio processing.** A high-pass filter, a low-pass filter and an AGC take the place of the fixed gain of the pipeline (_`csdr gain_ff 4.0`_).
- **Input.** `piam` decodes the audio file and converts its sample rate and channels; the pipeline took the bytes of the file for 16-bit samples (_`csdr convert_i16_f`_).

The command of the original [rpitx] (_frequency in kHz_):
```sh
(while true; do cat sampleaudio.wav; done) | csdr convert_i16_f | csdr gain_ff 4.0 | csdr dsb_fc | sudo ./rpitx -i - -m IQFLOAT -f 434000 -s 48000
```
The command of **rpitx-ui**:
```sh
sudo piam --freq 434000000 --audio sampleaudio.wav --loop
```

[rpitx]: https://github.com/F5OEO/rpitx
