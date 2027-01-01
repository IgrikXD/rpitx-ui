# pifmrds
Wideband frequency modulation (_WFM_) transmitter with RDS: sends an audio file or an audio stream as an FM broadcast signal, mono or stereo, with the Radio Data System data of a station.

## Purpose
Audio for FM broadcast receivers: a test signal for a receiver, its stereo decoder and its RDS functions (_station name, RadioText, clock_).

## Transmitted signal
Mono or stereo audio is resampled to 228 kHz. Every channel passes a 30 Hz high-pass filter, the pre-emphasis of 50 or 75 us and a 15 kHz Butterworth low-pass filter of the fourth order; one AGC levels both channels. The multiplex of a mono input is the audio and the RDS subcarrier; that of a stereo input is the sum of the two channels, their difference on the suppressed 38 kHz subcarrier, the 19 kHz pilot and the RDS subcarrier. The multiplex is limited to a peak deviation of +-75 kHz.

The RDS subcarrier at 57 kHz follows EN 50067:1998 at 4.5 % of the peak deviation (_3.4 kHz_). It carries the Programme Identification (_PI_), the Programme Service name (_PS_), the RadioText (_RT_) and the clock time of the system clock (_CT_), sent at the edge of every minute. The PS name is repeated about twice a second, a RadioText of 64 characters every 4.2 seconds and a short one more often.

## Reception
An FM broadcast receiver tuned to the carrier frequency; one with RDS shows the PS name and the RadioText. The de-emphasis of the receiver decides on the pre-emphasis: 50 us in most of the world, Brazil included; 75 us in most of the Americas, the Gambia, the Philippines, South Korea and Taiwan.

## User interface
The `pifmrds-ui` command starts the UI of the mode: its menu holds "_**Transmit**_" and the [shared settings](../utils/ui/README.md). "_**Transmit**_" asks for the audio file, the PI code, the PS name, the RadioText, the pre-emphasis ("_**50**_" or "_**75**_" us) and the playback mode ("_**loop**_" or "_**once**_").  
![pifmrds-ui](./pifmrds-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `107900000` or `107.9e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--audio` | Path | Audio file in a format libsndfile supports, mono or stereo, with a sample rate of 8 - 192 kHz. Either `--audio` or `--stdin` is required. |
| `--stdin` | N/A | Read the audio from stdin instead of a file: a stream with a header, in the same formats with [a few exceptions](../utils/audio/README.md). |
| `--rds-pi` | 1 - 4 hexadecimal digits | Programme Identification, with or without `0x` in front. `0x1234` by default. |
| `--rds-ps` | 1 - 8 characters | Programme Service name in printable ASCII without `[ ] ^ { } ~` and the backtick. `rpitx-ui` by default. |
| `--rds-rt` | 1 - 64 characters | RadioText in the characters of `--rds-ps`. `rpitx-ui Broadcast WFM with RDS` by default. |
| `--pre-emphasis` | `50`, `75` | Pre-emphasis in microseconds. `50` by default. |
| `--loop` | N/A | Replay the audio file from its start when it ends. Refused with `--stdin`. |
| `-h`, `--help` | N/A | Print the help message and exit. |

## Usage
The transmission runs until the audio ends or the transmitter is stopped (_Ctrl+C_). A stereo sample file of **rpitx-ui** with a station name and a RadioText, repeated:
```sh
sudo pifmrds --freq 107900000 --audio /usr/share/rpitx-ui/Sample-WAV-Stereo-audio-44.1kHz-16bit.wav --rds-pi 0x1234 --rds-ps "RPITX-UI" --rds-rt "Hello from rpitx-ui" --loop
```
A 1 kHz test tone of 10 seconds from a pipe, with the default RDS data:
```sh
ffmpeg -loglevel error -f lavfi -i sine=frequency=1000:duration=10 -f wav - | sudo pifmrds --freq 107900000 --stdin
```

## Differences from the original [rpitx]
`pifmrds` replaces the transmitter of the same name of the original [rpitx], a port of PiFmRds.

- **RDS level.** The level of the RDS subcarrier follows from the peak deviation, 4.5 % of it on air, within the +-1.0 - +-7.5 kHz of EN 50067:1998; the original transmitter scaled it by a fixed factor that was not derived from the deviation.
- **RDS data.** The flags of the groups describe the transmission as EN 50067:1998 defines them (_the original transmitter announced a traffic programme in every group_), and the clock-time group ends at the edge of the minute. The RadioText takes the segments its length needs and is repeated within the 5 seconds EN 50067:1998 names (_the original transmitter sent 16 segments for every text, in 7 seconds_).
- **Pre-emphasis.** `--pre-emphasis` selects 50 or 75 us. The original transmitter sent the audio without pre-emphasis: an integer division left its 75 us filter without effect.
- **Audio.** The original transmitter always repeated its audio file, and without one it sent the RDS subcarrier alone; `pifmrds` needs an audio input, sends it once and repeats a file with `--loop`.
- **One binary.** The original transmitter came with a control pipe that changed PS, RT and the traffic announcement flag during the transmission (_`-ctl`_) and with the helper program `rds_wav`; `pifmrds` takes its RDS data from the command line only.

The command of the original [rpitx] (_frequency in MHz; the file is repeated; the audio went out without pre-emphasis, which has no counterpart_):
```sh
sudo ./pifmrds -freq 107.9 -audio sound.wav -pi 1234 -ps RPITX-UI -rt "Hello from rpitx-ui"
```
The command of **rpitx-ui**:
```sh
sudo pifmrds --freq 107900000 --audio sound.wav --rds-pi 0x1234 --rds-ps "RPITX-UI" --rds-rt "Hello from rpitx-ui" --loop
```

[rpitx]: https://github.com/F5OEO/rpitx
