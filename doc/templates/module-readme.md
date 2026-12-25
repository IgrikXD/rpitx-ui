<!--
Template of the README of a transmitter module: src/<module>/README.md.
Copy it into the directory of the module, replace every text in angle brackets and remove the comments.
Every section is required and keeps its place, except the ones a comment marks as optional.
The title is the name of the directory.
Add a row with a link to the new README to the table "Transmitter modules" of the main README.
-->
# \<module\>
\<What the module transmits, in one or two sentences.\>

## Purpose
\<What the module is used for.\>

## Transmitted signal
\<What goes on the air: the standard the signal follows, its modulation, rates, tones and shifts.\>

## Reception
\<How the signal is received: the mode and the frequency of the receiver, and public decoders that decode it.\>

## User interface
<!-- Optional: only for a module with an entry in the main menu of rpitx-ui. -->
\<The main menu entry that starts the module, and what it asks for.\>  
![rpitx-ui-\<mode\>-mode](../../doc/rpitx-ui-<mode>-mode.gif)

## Parameters
<!-- One row for every option of the module except --help; a row starts with the option in backticks. -->
| Parameter | Value | Description |
|:---|:---|:---|
| `--freq` | Hz | Carrier frequency, e.g. `434000000` or `434e6`. Required. A frequency that the [carrier PLL](../utils/clock/README.md) cannot be set up for, alone or with the modulated band around it, is refused. |
| `--ppm` | [-200, 200] ppm | Crystal error of the board, above 0 when it transmits too high. The [stored one](../../README.md#crystal-error-of-the-board) by default. |
| `--<parameter>` | \<Values or unit\> | \<What it sets, its limits and its default.\> |

## Usage
\<How the transmission ends, and what the command transmits.\>
```sh
sudo <module> --freq 434000000 <parameters>
```

## Differences from the original [rpitx]
<!-- Optional: only for a module that replaces a transmitter of the original rpitx. -->
\<What the module replaces.\>

\<What has changed, one entry per fixed defect and per added or removed function that a user of the original transmitter can observe.\>

The command of the original [rpitx] and the one of **rpitx-ui**:
```sh
<command of the original rpitx>
sudo <module> --freq 434000000 <parameters>
```

[rpitx]: https://github.com/F5OEO/rpitx
