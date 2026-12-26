# pipocsag
POCSAG pager transmitter: calls a pager with an alphanumeric, a numeric or a tone-only message.

## Purpose
Paging in the POCSAG code: a call for a pager of your own, or a test signal for a pager, a paging receiver or a POCSAG decoder.

## Transmitted signal
The call follows Recommendation ITU-R M.584-2 (_Radio-paging code No. 1_): a preamble and batches of codewords that carry the address of the pager, its function A - D and, unless the call is tone-only, the message. The bits are sent as frequency shift keying at 512, 1200 or 2400 bit/s with the two tones 4.5 kHz to either side of the carrier frequency: a 0 above it and a 1 below it, or the other way round with `--invert`. One transmission calls one pager once.

## Reception
A pager on the carrier frequency, or an FM receiver with a 25 kHz channel whose audio goes to a POCSAG decoder (_e.g. `multimon-ng`_) set to the bit rate of the call.

## User interface
The "_**Pocsag**_" entry of the "_**Digital modes**_" group of the main menu asks for the pager address, the message type ("_**Alphanumeric**_", "_**Numeric**_" or "_**Tone-only**_"), the message, the function ("_**A**_" - "_**D**_") and the POCSAG mode ("_**POCSAG-512**_", "_**POCSAG-1200**_" or "_**POCSAG-2400**_"). The `pipocsag-ui` command starts the UI of the mode on its own: its menu starts the transmission and sets the transmit frequency and the crystal error of the board.  
![pipocsag-ui](./pipocsag-ui.gif)

## CLI parameters
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, the center of the two tones, e.g. `434000000` or `434e6`. Required. A frequency for which the [carrier PLL](../utils/clock/README.md) has no setting that fits the transmission is refused. |
| `--ppm` | `[-200, 200]` ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--address` | 0 - 2097151 | Pager address (_RIC_) in decimal notation, except 2007664 - 2007671 and 2045056 - 2045063, the addresses of the idle and of the synchronization codeword. Required. |
| `--message` | Text | Message: 7-bit ASCII with `--type alphanumeric`; digits, space, `U`, `-` and the brackets `[ ]` or `( )` with `--type numeric`; none with `--type tone-only`. Required with the first two types, refused with the third. |
| `--mode` | `512`, `1200`, `2400` | Bit rate in bit/s. `512` by default. |
| `--type` | `alphanumeric`, `numeric`, `tone-only` | Message type. `alphanumeric` by default. |
| `--function` | `a`, `b`, `c`, `d` | Function A - D of the call, sent with the pager address. `d` by default with `--type alphanumeric`, `a` with the other types. |
| `--invert` | N/A | Swap the two tones for a pager that decodes the inverted polarity. |

## Usage
The transmission ends with the last batch or on a stop (_Ctrl+C_). An alphanumeric message at 1200 bit/s:
```sh
sudo pipocsag --freq 434000000 --address 1234567 --message "Hello world from rpitx-ui" --mode 1200
```
A numeric message and a tone-only call at 512 bit/s:
```sh
sudo pipocsag --freq 434000000 --address 1234567 --message "0123456789" --type numeric
sudo pipocsag --freq 434000000 --address 1234567 --type tone-only
```

## Differences from the original [rpitx]
`pipocsag` replaces the `pocsag` transmitter of the original [rpitx], which read its calls as lines of `address:message` from stdin and sent them in one transmission; `pipocsag` sends one call per run.

- **Repetition.** The original transmitter sent every message four times unless `-t` set another count; `pipocsag` sends a call once.
- **Message.** The original transmitter kept the line feed of its input line as the last character of the message and filled the last codeword of a numeric message with zeros instead of spaces (_"123" without a line feed arrived as "12300"_).
- **Batches.** For one message length in sixteen the original transmitter sent an idle codeword where the synchronization codeword of the next batch belongs.
- **Address.** The original transmitter sent a pager address above 2 097 151 as another address or as none at all; `pipocsag` refuses an address no pager can have.
- **Long input.** The original transmitter did not transmit at all once the copies exceeded 12 000 bits: with four copies a message of more than about 200 characters or six short ones.
- **Stop.** The original transmitter went on transmitting after its process had been ended.
- **Tone-only calls.** `--type tone-only` calls a pager without a message; the original transmitter had no option for such a call.

The command of the original [rpitx] (_`-r` is `--mode`, 1200 when left out of the original command; `-b 3` is function D, which the original transmitter took also for `-n` when `-b` was left out; `-n` is `--type numeric`, `-i` is `--invert`_):
```sh
printf "1234567:Hello world\n" | sudo ./pocsag -f 434e6 -r 1200 -b 3
```
The command of **rpitx-ui**:
```sh
sudo pipocsag --freq 434000000 --address 1234567 --message "Hello world" --mode 1200 --function d
```

[rpitx]: https://github.com/F5OEO/rpitx
