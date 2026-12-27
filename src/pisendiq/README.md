# pisendiq
IQ transmitter: sends a stream of IQ samples, a recording of an SDR receiver or the output of a signal processing program, around a carrier frequency.

## Purpose
Signals that no other transmitter of **rpitx-ui** generates: replaying a recording of an SDR receiver, sending what a program such as GNU Radio computes, or relaying a band that a receiver delivers on another frequency.

## Transmitted signal
The 0 Hz of the samples is the carrier frequency. Every sample is sent as the frequency deviation that carries its phase, with the error of its rounding to the frequency step of the PLL carried into the next sample, at the nearest of the eight drive strengths of the GPIO pad for its magnitude. A sample at full scale or above it drives the output at full strength, one below 1/16 of full scale switches the carrier off. An input with a sample rate above 160 kHz is resampled to that rate, so the signal is at most 160 kHz wide. A sample rate whose band the [carrier PLL](../utils/clock/README.md) cannot cover in one piece is refused. The lower the carrier frequency, the lower the sample rate has to be; around certain carrier frequencies even a low sample rate is refused, and a carrier frequency a little beside them is accepted.

## Reception
The receiver and the decoder of the signal that the samples hold, tuned as for the original signal with the carrier frequency in the place of the center frequency of the recording.

## User interface
The `pisendiq-ui` command starts the UI of the mode for the IQ samples of an RTL-SDR receiver: "_**Record**_" records the 250 kHz around the receiver frequency into a file of the home directory (_`rpitx-ui-iq-record-<date>-<time>.iq`_) until it is stopped, "_**Play**_" asks for one of these recordings and for the playback mode ("_**loop**_" or "_**once**_") and transmits it, and "_**Transponder**_" retransmits on the output frequency what is received. For "_**Transponder**_" the two frequencies must lie at least 0.25 MHz apart (_both are 434.0 MHz at first_): a receiver that hears the transmission of its own board retransmits it again and again. "_**Set receiver frequency**_" and "_**Set receiver gain**_" set the frequency and the gain of the receiver, the gain as one of the gains that the connected receiver names or as the automatic gain control of its tuner (_AGC_). Before "_**Record**_" and "_**Transponder**_" start, the receiver is tested with these settings: when it does not take one of them (_e.g. a frequency that its tuner cannot set_), its report is shown and nothing is started. The menu also holds the [shared settings](../utils/ui/README.md).  
![pisendiq-ui](./pisendiq-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the 0 Hz of the IQ samples, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--iq` | Path | File with the IQ samples. Either `--iq` or `--stdin` is required. |
| `--stdin` | N/A | Read the IQ samples from stdin instead of a file; with `--format wav` a stream with a header, in the formats of a sound file, with [a few exceptions](../utils/audio/README.md). |
| `--loop` | N/A | Replay the file from its start when it ends. Refused with `--stdin`. |
| `--format` | `wav`, `u8`, `s16`, `f32`, `f64` | Format of the input. `wav` is a stereo sound file in a format libsndfile supports, I in the left and Q in the right channel; the others are raw interleaved I / Q samples, little-endian: unsigned 8-bit, signed 16-bit, 32-bit float or 64-bit float. `wav` by default. |
| `--sample-rate` | 8000 - 3200000 Hz | Sample rate of raw IQ samples: required with them, refused with `wav`. A sound file states its own, which has to lie within the same range. |
| `--gain` | `[-100, 100]` dB | Gain applied to the samples, to raise the level of a weak recording. `0` by default. |

## Usage
The transmission runs until the input ends or the transmitter is stopped (_Ctrl+C_). The signal of a recording usually lies far below full scale, and `pisendiq` warns at the end of an input in which no sample has reached the level that switches the carrier on. An IQ recording of an SDR program, a stereo sound file, raised by 24 dB:
```sh
sudo pisendiq --freq 434000000 --iq recording.wav --gain 24
```
A raw recording of `rtl_sdr` at 250 000 samples per second, repeated:
```sh
sudo pisendiq --freq 434000000 --iq capture.iq --format u8 --sample-rate 250000 --loop
```
A tone 1 kHz above the carrier frequency for 10 seconds, computed by `ffmpeg` and read from a pipe:
```sh
ffmpeg -loglevel error -f lavfi -i "aevalsrc=cos(2*PI*1000*t)|sin(2*PI*1000*t):s=48000:d=10" -f wav - | sudo pisendiq --freq 434000000 --stdin
```

## Differences from the original [rpitx]
`pisendiq` replaces `sendiq` and `rpitx`, the two transmitters of IQ samples of the original [rpitx].

- **Carrier without input.** Both had the carrier on at full strength from their start until the first samples of their input arrived.
- **End of the input.** Neither sent the last samples of its input (_83 - 167 ms at 48 kHz_), nor an input shorter than a quarter of its sample buffer.
- **Frequency resolution.** Both rounded every frequency sample down to the frequency step of the PLL.
- **Sample rate.** `sendiq` took a sample rate above 200 kHz by dropping samples without a filter; `pisendiq` resamples.
- **Amplitude.** Both rounded the magnitude of a sample down to a drive strength and switched the carrier off below 1/8 of full scale; `pisendiq` takes the nearest drive strength and switches the carrier off below 1/16.
- **Defaults.** Without `-t` and `-s`, `sendiq` took raw 16-bit samples at 48 kHz; `pisendiq` takes a sound file by default and needs `--format s16 --sample-rate 48000` for such samples.
- **Modes.** `pisendiq` takes IQ samples only. The other modes of `rpitx` (_`RF`, `RFA`, `VFO`_), which did not do what its help stated, the DDS mode of `sendiq` (_a constant carrier, `-d` and `-p`_), its control through shared memory (_`-m`_) and its harmonic number (_`-h`_) have no counterpart.

The command of the original [rpitx] (_`-t i16`, `float` and `double` are `--format s16`, `f32` and `f64`, `-l` is `--loop`, `-i -` is `--stdin`; `rpitx` took its frequency in kHz, its `-m IQ` and `-m IQFLOAT` read raw samples as `--format s16` and `f32` do, and its `-p` is `--ppm` with the opposite sign_):
```sh
sudo ./sendiq -s 250000 -f 434e6 -t u8 -i capture.iq
```
The command of **rpitx-ui**:
```sh
sudo pisendiq --freq 434000000 --iq capture.iq --format u8 --sample-rate 250000
```

[rpitx]: https://github.com/F5OEO/rpitx
