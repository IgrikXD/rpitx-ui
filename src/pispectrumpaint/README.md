# pispectrumpaint
Spectrum painting transmitter: draws a grayscale picture onto the waterfall of a receiver.

## Purpose
A picture, a logo or a callsign that anyone watching the band on a waterfall display can see, and a demonstration of what the transmitter does with frequency and amplitude at once.

## Transmitted signal
Every row of the picture is one sweep across the bandwidth around the center frequency, one pixel per sample (_10 000 samples a second by default: 32 ms for a row of 320 pixels_). The brightness of a pixel sets the amplitude of the carrier: the darkest grays switch it off, the others are mapped onto the eight drive strengths of the GPIO pad by the square of the gray value, because a waterfall shows the level in dB. The rows are sent in the order of the file, so a picture for a waterfall that scrolls downwards is flipped first. A band that the [carrier PLL](../utils/clock/README.md) cannot cover in one piece is refused. The lower the carrier frequency, the narrower the band has to be; around certain carrier frequencies even a narrow band is refused, and a carrier frequency a little beside them is accepted.

## Reception
An SDR program with a waterfall display at least as wide as the painted band, centered on the carrier frequency.

## User interface
The "_**Spectrum**_" entry of the "_**Analog modes**_" group of the main menu asks for the picture source ("_**File**_" or "_**Camera**_", a snapshot taken with the camera of the board), for the picture of the source "_**File**_" (_`.jpg`, a picture larger than 320x256 is scaled down_) and for the playback mode ("_**loop**_" or "_**once**_"); the picture is painted 100 kHz wide. The `pispectrumpaint-ui` command starts the UI of the mode on its own: its menu starts the transmission and holds the [shared settings](../utils/ui/README.md).  
![pispectrumpaint-ui](./pispectrumpaint-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Center frequency of the painted band, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--bandwidth` | Up to 2000000 Hz | Width of the painted band, over which the width of the picture is spread; it has to be below twice `--freq`. Required. |
| `--sample-rate` | 1000 - 250000 Hz | Number of pixels sent per second. `10000` by default. |
| `--image` | Path | Picture as a binary PGM file (_P5_) of any size up to 65 535 pixels a side. Either `--image` or `--stdin` is required. |
| `--stdin` | N/A | Read the picture, or several pictures one after another, from stdin instead of a file. |
| `--loop` | N/A | Repaint the picture when it ends. Refused with `--stdin`. |

## Usage
The transmission ends with the picture or on a stop (_Ctrl+C_). A sample picture of **rpitx-ui**, converted with ImageMagick and painted 100 kHz wide until the transmitter is stopped:
```sh
convert /usr/share/rpitx-ui/Sample-JPG-RGB-Image-320x256.jpg -flip -colorspace Gray -contrast-stretch 0.2% -depth 8 pgm:picture.pgm
sudo pispectrumpaint --freq 434000000 --bandwidth 100000 --image picture.pgm --loop
```
The same picture painted once from a pipe:
```sh
convert /usr/share/rpitx-ui/Sample-JPG-RGB-Image-320x256.jpg -flip -colorspace Gray -contrast-stretch 0.2% -depth 8 pgm:- | sudo pispectrumpaint --freq 434000000 --bandwidth 100000 --stdin
```

## Differences from the original [rpitx]
`pispectrumpaint` replaces the `spectrumpaint` transmitter of the original [rpitx].

- **Whole picture.** The original transmitter stopped before the last 0.9 s of every picture (_27 of 256 rows_) had been sent and lost the first 64 pixels at its start.
- **Picture size.** The picture width of the original transmitter was fixed at 320 pixels; `pispectrumpaint` reads a PGM picture of any width, from a file or stdin.
- **Gray scale.** The original transmitter used only the three lowest of the eight drive strengths of the GPIO pad, so its brightest pixel stayed far below the full drive; `pispectrumpaint` uses all eight.
- **Band.** The original transmitter chose the PLL divider for a band of +-10 kHz while it swept +-50 kHz by default, so a part of the sweep could go out a whole step of the [PLL multiplier](../utils/clock/README.md) away.

The commands of the original [rpitx] (_for a picture 320 pixels wide_):
```sh
convert picture.jpg -flip -quantize YUV -dither FloydSteinberg -colors 4 -interlace partition picture.yuv
sudo ./spectrumpaint picture.Y 434e6 100000
```
The commands of **rpitx-ui**:
```sh
convert picture.jpg -flip -colorspace Gray -contrast-stretch 0.2% -depth 8 pgm:picture.pgm
sudo pispectrumpaint --freq 434000000 --bandwidth 100000 --image picture.pgm
```

[rpitx]: https://github.com/F5OEO/rpitx
