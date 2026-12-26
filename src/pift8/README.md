# pift8
FT8 transmitter: sends a message in FT8, the weak-signal mode of WSJT-X, in the 15 second periods of the system clock.

## Purpose
FT8 on the amateur bands: a CQ call, an answer in a contact, a telemetry or free text message, or a beacon that FT8 stations decode and report.

## Transmitted signal
The 77 bits of a message are sent as 79 symbols of 0.16 s on 8 tones 6.25 Hz apart, with the Gaussian-smoothed steps between the tones that WSJT-X sends. A transmission lasts 12.64 s and starts 0.5 s into a 15 second period of the system clock: the even periods from 0 and 30 s of every minute, the odd ones from 15 and 45 s, or every period. The lowest tone lies 200 - 3000 Hz above the carrier frequency, and the tones keep their spacing on every band. The carrier is off between the transmissions. A warning is printed when the system clock is not synchronized.

The message is packed as WSJT-X packs it, in one of four formats:

| Format | Messages | Examples |
|:---|:---|:---|
| Standard | Two callsigns, or `CQ`, `DE` or `QRZ` and a callsign, with a grid, a report, `RRR`, `RR73`, `73` or nothing behind them | `CQ Q0CAL JO01`, `CQ DX Q0CAL JO01`, `Q0CAL Q1A`, `Q1A Q0CAL -30`, `Q0CAL Q1A R+07`, `Q0CAL Q1A RR73`, `Q0CAL/P Q1A JO01`, `Q0CAL/R Q1A/R R JO01`, `<PJ4/Q0CAL> Q1A -11` |
| Nonstandard callsign | A callsign of up to 11 characters behind `CQ` or beside a callsign in angle brackets, with `RRR`, `RR73`, `73` or nothing behind them | `CQ PJ4/Q0CAL`, `<Q1A> PJ4/Q0CAL RR73` |
| Telemetry | Up to 18 hexadecimal digits (_71 bits_) | `123456789ABCDEF012` |
| Free text | Up to 13 letters, digits, spaces and `+ - . / ?` | `TNX 73 GL` |

A callsign in angle brackets is sent as its hash, which receivers print as the callsign once they have received it in full. `pift8` refuses a message that a receiver would not print as it is written.

## Reception
A receiver in USB mode tuned to the carrier frequency, the dial frequency of the band (_e.g. 14.074 MHz_), hears the signal at the audio frequency of `--offset`. WSJT-X decodes it.

## User interface
The "_**FT8**_" entry of the "_**Digital modes**_" group of the main menu asks for the message type ("_**CQ**_" with your callsign and grid locator, or "_**Text**_" of up to 13 characters) and for the time slot ("_**Even**_", "_**Odd**_" or "_**Any**_"). The message is sent once, in the next period of the slot, 1500 Hz above the frequency of the menu. The `pift8-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pift8-ui](./pift8-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the frequency a receiver is tuned to in USB mode (_the dial frequency_), e.g. `14074000` or `14.074e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--message` | Text | Message in one of the [formats](#transmitted-signal) above; letters are sent in upper case. Required. |
| `--offset` | 200 - 3000 Hz | Audio frequency of the lowest tone, at which a receiver in USB mode hears the signal. `1500` by default. |
| `--slot` | `even`, `odd`, `any` | Periods of 15 s to transmit in: from 0 and 30 s of every minute, from 15 and 45 s, or all of them. `even` by default. |
| `--loop` | N/A | Transmit the message in every period of `--slot` until the transmitter is stopped. |

## Usage
The transmission ends with the message; with `--loop` it runs until the transmitter is stopped (_Ctrl+C_). A CQ call, sent once in the next even period on the 20 m band:
```sh
sudo pift8 --freq 14074000 --message "CQ Q0CAL JN06"
```
A free text message in every odd period, 1000 Hz above the dial frequency, until the transmitter is stopped:
```sh
sudo pift8 --freq 14074000 --message "TNX 73 GL" --offset 1000 --slot odd --loop
```

## Differences from the original [rpitx]
`pift8` replaces the transmitter of the same name of the original [rpitx].

- **Timing.** The original transmitter could send every symbol too long, so that a transmission ran past the end of its 15 second period, and it started at the full second of its period instead of half a second after it.
- **Tones.** The original transmitter rounded the tones down to the frequency step of the PLL and switched between them without the Gaussian shaping of FT8.
- **Messages.** The message encoder of the original transmitter sent many messages as other ones without a warning: a `CQ` with a modifier, a callsign with `/P` or in angle brackets, a grid acknowledged with `R`, telemetry, lower-case letters. `pift8` packs these messages as WSJT-X does and refuses the ones it cannot send as written.
- **Stop.** The original transmitter did not end the transmission in progress on a stop signal.

The command of the original [rpitx] (_the frequency of the lowest tone is the sum of `-f` and `-o`, which is 1240 Hz when left out; `-s 0`, `1` and `2` are `--slot even`, `odd` and `any`, `-r` is `--loop`; `-p` is `--ppm` with the opposite sign, and with it the original transmitter left `-o` out of the frequency_):
```sh
sudo ./pift8 -f 14074000 -m "CQ Q0CAL JN06" -o 1500 -s 0
```
The command of **rpitx-ui**:
```sh
sudo pift8 --freq 14074000 --message "CQ Q0CAL JN06" --offset 1500 --slot even
```

[rpitx]: https://github.com/F5OEO/rpitx
