# pissb
Single-sideband (_SSB_) transmitter: sends an audio file or an audio stream as an upper or lower sideband signal with a suppressed carrier.

## Purpose
Voice as the amateur HF and VHF bands carry it: a test signal for the SSB mode of a receiver or a transceiver, or a recorded call.

## Transmitted signal
The audio is downmixed to mono and resampled to 48 kHz, passes a 300 Hz high-pass filter and a 3 kHz low-pass filter, becomes an analytic signal in a 255-tap Hilbert transformer and is leveled by an AGC. The result is sent as IQ samples at 48 kHz: the audio band lies 300 - 3000 Hz above the frequency of the suppressed carrier in USB and as far below it in LSB. The magnitude of a sample is set through the drive strength of the GPIO pad, which has eight steps; a sample below 1/8 of full scale switches the output off.

## Reception
A receiver in SSB mode tuned to the carrier frequency, with the sideband that was sent. With an SDR receiver, any program that has a USB / LSB demodulator.

## User interface
The "_**SSB**_" entry of the "_**Analog modes**_" group of the main menu asks for the audio file, the sideband ("_**USB**_" or "_**LSB**_") and the playback mode ("_**loop**_" or "_**once**_"). The `pissb-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pissb-ui](./pissb-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Frequency of the suppressed carrier, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--audio` | Path | Audio file in a format libsndfile supports, mono or stereo, with a sample rate of 8 - 192 kHz. Either `--audio` or `--stdin` is required. |
| `--stdin` | N/A | Read the audio from stdin instead of a file: a stream with a header, in the same formats with [a few exceptions](../utils/audio/README.md). |
| `--loop` | N/A | Replay the audio file from its start when it ends. Refused with `--stdin`. |
| `--sideband` | `usb`, `lsb` | Sideband to transmit. `usb` by default. |

## Usage
The transmission runs until the audio ends or the transmitter is stopped (_Ctrl+C_). A sample file of **rpitx-ui** in the lower sideband, repeated:
```sh
sudo pissb --freq 434000000 --audio /usr/share/rpitx-ui/Sample-WAV-Mono-audio-48kHz-16bit.wav --sideband lsb --loop
```
A 1 kHz test tone of 10 seconds from a pipe, in the upper sideband:
```sh
ffmpeg -loglevel error -f lavfi -i sine=frequency=1000:duration=10 -f wav - | sudo pissb --freq 434000000 --stdin
```

## Differences from the original [rpitx]
`pissb` replaces the SSB pipeline of the original [rpitx]: a shell pipeline that sent the audio through `csdr` stages into `sendiq`, its transmitter of IQ samples.

- **Start-up delay.** The pipeline began to transmit with a significant delay after it was started, which made the mode impractical. `pissb` processes the audio itself and transmits without a perceptible delay.
- **Sideband.** `--sideband` selects the upper or the lower sideband; the pipeline sent the upper one only.
- **Input.** `pissb` decodes the audio file and converts its sample rate and channels; the pipeline took the bytes of the file for 16-bit samples (_`csdr convert_i16_f`_).

The command of the original [rpitx]:
```sh
(while true; do cat sampleaudio.wav; done) | csdr convert_i16_f | csdr fir_interpolate_cc 2 | csdr dsb_fc | csdr bandpass_fir_fft_cc 0.002 0.06 0.01 | csdr fastagc_ff | sudo ./sendiq -i /dev/stdin -s 96000 -f 434e6 -t float
```
The command of **rpitx-ui**:
```sh
sudo pissb --freq 434000000 --audio sampleaudio.wav --loop
```

[rpitx]: https://github.com/F5OEO/rpitx
