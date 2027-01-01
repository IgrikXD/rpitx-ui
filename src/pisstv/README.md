# pisstv
Slow-scan television (_SSTV_) transmitter: sends a color picture in one of nine SSTV modes.

## Purpose
Pictures for the SSTV stations of the amateur bands: a call picture, a test card for an SSTV program or a receiver, or a beacon picture that is sent again and again.

## Transmitted signal
The picture is sent after the calibration header and the VIS code, which tells a receiver the mode, with the tones of the mode tables of the "_Proposal for SSTV Mode Specifications_" of N7CXI (_except one porch of Robot 72, sent at 1900 Hz instead of 1500 Hz_): 1200 Hz for the sync pulses and 1500 - 2300 Hz for the lowest to the highest level of a picture component, which is red, green or blue in the Martin and Scottie modes and luma or a color difference in the Robot and PD modes. The tones lie that far above the carrier frequency. Every tone ends within half a sample of its place in the 48 kHz sample stream, and the rounding error of each frequency sample is carried into the next sample, so the timing, the levels and the colors stay accurate. Half a second of unmodulated carrier follows every picture.

| Mode | Picture | Time |
|:---|:---|:---|
| `martin-m1` | 320x256 | 114 s |
| `martin-m2` | 320x256 | 58 s |
| `scottie-s1` | 320x256 | 110 s |
| `scottie-s2` | 320x256 | 71 s |
| `robot-36` | 320x240 | 36 s |
| `robot-72` | 320x240 | 72 s |
| `pd-90` | 320x256 | 90 s |
| `pd-120` | 640x496 | 126 s |
| `pd-180` | 640x496 | 187 s |

## Reception
A receiver in USB mode tuned to the carrier frequency. An SSTV program takes the mode from the VIS code and draws the picture (_e.g. the `sstv` package from PyPI_).

## User interface
The `pisstv-ui` command starts the UI of the mode: its menu holds "_**Transmit**_" and the [shared settings](../utils/ui/README.md). "_**Transmit**_" asks for the picture (_`.jpg`, scaled to fit the picture size of the mode and centered on a black background_), the SSTV mode and the playback mode ("_**loop**_" or "_**once**_").  
![pisstv-ui](./pisstv-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the frequency a receiver is tuned to in USB mode, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--image` | Path | Picture as a binary PPM file (_P6_) of the picture size of the mode. Either `--image` or `--stdin` is required. |
| `--stdin` | N/A | Read the picture, or several pictures one after another, from stdin instead of a file. |
| `--mode` | `martin-m1`, `martin-m2`, `scottie-s1`, `scottie-s2`, `robot-36`, `robot-72`, `pd-90`, `pd-120`, `pd-180` | SSTV mode. `martin-m1` by default. |
| `--loop` | N/A | Send the picture again when it ends. Refused with `--stdin`. |
| `-h`, `--help` | N/A | Print the help message and exit. |

## Usage
The transmission ends with the picture or on a stop (_Ctrl+C_). A sample picture of **rpitx-ui**, converted with ImageMagick and sent once in the Martin M1 mode:
```sh
convert /usr/share/rpitx-ui/Sample-JPG-RGB-Image-320x256.jpg -depth 8 ppm:picture.ppm
sudo pisstv --freq 434000000 --image picture.ppm
```
The same picture scaled to fit 320x240 and sent in the Robot 36 mode from a pipe:
```sh
convert /usr/share/rpitx-ui/Sample-JPG-RGB-Image-320x256.jpg -resize 320x240 -background black -gravity center -extent 320x240 -depth 8 ppm:- | sudo pisstv --freq 434000000 --stdin --mode robot-36
```

## Differences from the original [rpitx]
`pisstv` replaces the transmitter of the same name of the original [rpitx].

- **Modes.** `--mode` selects one of nine modes; the original transmitter knew Martin M1 only.
- **Timing.** The original transmitter cut every tone down to a whole number of 10 us samples, so a scan line lasted 439.14 ms instead of 446.446 ms and the picture came out slanted.
- **Frame.** The original transmitter put a trailer of 0.94 s between the calibration header and the first line and sent the last line twice.
- **Picture.** The original transmitter read a file of RGB values without a header as lines of 320 pixels and sent as many lines as the file held; `pisstv` reads a PPM picture from a file or stdin and refuses one that does not have the picture size of the mode.

The commands of the original [rpitx]:
```sh
convert -depth 8 picture.jpg picture.rgb
sudo ./pisstv picture.rgb 434e6
```
The commands of **rpitx-ui**:
```sh
convert picture.jpg -resize 320x256 -background black -gravity center -extent 320x256 -depth 8 ppm:picture.ppm
sudo pisstv --freq 434000000 --image picture.ppm
```

[rpitx]: https://github.com/F5OEO/rpitx
