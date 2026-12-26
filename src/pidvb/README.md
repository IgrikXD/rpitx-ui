# pidvb
Digital television transmitter: sends an MPEG transport stream, a video with or without sound, in the QPSK modulation of DVB-S or DVB-S2.

## Purpose
Digital amateur television at low symbol rates: a video for a DVB-S / DVB-S2 receiver that accepts 10 000 - 250 000 symbols per second, or a test signal for such a receiver.

## Transmitted signal
The stream is coded as DVB-S (_EN 300 421_) or DVB-S2 (_EN 302 307-1, QPSK, short frames_) at the code rate of `--fec`. The carrier has a constant amplitude: every symbol is one frequency sample that turns the carrier by the phase step between two symbols, and a fixed pre-emphasis of the phase steps keeps the interference between the symbols low. Null packets lead into the stream (_for 250 000 symbols in DVB-S and for 5 s in DVB-S2_), so that a receiver locks ahead of it, and follow it; where stdin is late, they take the place of its packets. A symbol rate whose band the [carrier PLL](../utils/clock/README.md) cannot cover in one piece is refused. The lower the carrier frequency, the lower the symbol rate has to be; around certain carrier frequencies even a low symbol rate is refused, and a carrier frequency a little beside them is accepted.

The stream needs the bit rate that the symbol rate and the code rate leave for it, which `pidvb` states when it starts (_115 196 bit/s for DVB-S at 125 000 symbols per second and code rate 1/2_). The DMA engine reads every symbol from memory; on a busy system such an access can be late, which costs no phase as long as the delay is shorter than a symbol, so a low symbol rate tolerates a busy system best.

## Reception
A DVB-S / DVB-S2 receiver for low symbol rates, tuned to the carrier frequency and set to the symbol rate and the code rate. With an SDR receiver, a software demodulator gives the transport stream back (_e.g. `leandvb`, whose tables of the LDPC code have to be those of the standard for the DVB-S2 code rates 2/5 and 3/4_).

## User interface
The "_**DVB**_" entry of the "_**Digital modes**_" group of the main menu asks for the video file, the standard ("_**DVB-S**_" or "_**DVB-S2**_"), the symbol rate ("_**125000**_", "_**66000**_" or "_**33000**_" symbols per second), the code rate and the playback mode ("_**loop**_" or "_**once**_"). The video is converted to the bit rate of the selection, which also sets the size of the picture; at the lowest bit rates there is no room for sound. The `pidvb-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pidvb-ui](./pidvb-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the center of the signal, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--ts` | Path | MPEG transport stream file of 188-byte packets. Either `--ts` or `--stdin` is required. |
| `--stdin` | N/A | Read the transport stream from stdin instead of a file. |
| `--loop` | N/A | Send the file again when it ends. Refused with `--stdin`. |
| `--mode` | `dvb-s`, `dvb-s2` | Standard. `dvb-s` by default. |
| `--fec` | Code rate | Code rate of the error correction. `dvb-s`: `1/2`, `2/3`, `3/4`, `5/6`, `7/8`. `dvb-s2`: `1/4`, `1/3`, `2/5`, `1/2`, `3/5`, `2/3`, `3/4`, `4/5`, `5/6`, `8/9`. `1/2` by default. |
| `--symbol-rate` | 10000 - 250000 | Symbol rate in symbols per second. `125000` by default. |

## Usage
The transmission ends with the stream or on a stop (_Ctrl+C_). A sample video of **rpitx-ui**, converted with `ffmpeg` into a transport stream of 115 196 bit/s and sent in DVB-S at 125 000 symbols per second and code rate 1/2 until the transmitter is stopped:
```sh
ffmpeg -loglevel error -i /usr/share/rpitx-ui/Sample-MP4-H264-Video-320x240.mp4 -vf fps=12 -c:v libx264 -b:v 57k -maxrate 57k -bufsize 57k -g 24 -c:a aac -b:a 16k -ar 16000 -ac 1 -f mpegts -muxrate 115196 video.ts
sudo pidvb --freq 434000000 --ts video.ts --loop
```
The same video sent once from a pipe, while it is converted:
```sh
ffmpeg -loglevel error -i /usr/share/rpitx-ui/Sample-MP4-H264-Video-320x240.mp4 -vf fps=12 -c:v libx264 -b:v 57k -maxrate 57k -bufsize 57k -g 24 -c:a aac -b:a 16k -ar 16000 -ac 1 -f mpegts -muxrate 115196 - | sudo pidvb --freq 434000000 --stdin
```

## Differences from the original [rpitx]
`pidvb` replaces the `dvbrf` transmitter of the original [rpitx].

- **Systems.** The original transmitter relied on encoders written in 32-bit ARM assembly, so it existed on 32-bit systems only; `pidvb` runs on 32-bit and 64-bit systems.
- **Carrier.** The original transmitter sent its signal on GPIO 12 through the PWM engine of `librpitx`, which generates carriers up to 90 MHz, a higher one only as a harmonic; `pidvb` sends on GPIO 4 at the carrier frequency.
- **DVB-S2.** The original transmitter sent DVB-S2 at the code rate 3/4 whatever was requested; `pidvb` has every code rate of DVB-S2 with QPSK and short frames.
- **End of the stream.** In DVB-S the original transmitter sent packets a second time after a file whose length is not a multiple of ten packets, and in both standards it stopped with symbols still queued.

The command of the original [rpitx] (_the carrier as harmonic `-n` of the generated frequency; `-m dvbs2` is `--mode dvb-s2`, `-l` is `--loop`, `-i -` is `--stdin`; without `-s` it sent 48 000 symbols per second, and it took more than the 250 000 that `pidvb` accepts; `-c carrier`, an unmodulated carrier, has no counterpart_):
```sh
sudo ./dvbrf -i video.ts -s 125000 -c 1/2 -f 434e6 -n 5
```
The command of **rpitx-ui**:
```sh
sudo pidvb --freq 434000000 --ts video.ts --symbol-rate 125000 --fec 1/2
```

[rpitx]: https://github.com/F5OEO/rpitx
