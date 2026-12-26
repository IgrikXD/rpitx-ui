# ui
User interface library: the windows, the shared settings and the run of a transmitter that the UI scripts of **rpitx-ui** have in common, as shell functions on top of whiptail.

## Purpose
For every UI script: the main menu and the UI script of each transmitter module. A UI script asks for the parameters of its mode and leaves the windows, the shared settings and the start and the stop of its transmitter to this library, so every mode looks and behaves in the same way.

## Features
- **Windows.** Menus, input boxes and messages have one look in every mode. An input is checked before a transmission starts, in the same way in every language of the system: only the characters that a check names pass it, e.g. the digits `0` - `9`.
- **Files.** A mode that transmits a file lists the files of `/usr/share/rpitx-ui` (_or of `RPITX_RESOURCES_LOCATION`_) that it can transmit and asks for the playback mode, "_**loop**_" or "_**once**_".
- **Shared settings.** The transmit frequency and the [crystal error of the board](../../../README.md#crystal-error-of-the-board) are shown and modified in the same way in the main menu and in a UI script started on its own. The main menu hands its transmit frequency to the UI script of a mode. The frequency reaches the transmitter as it was entered, in MHz with up to 6 decimals, so it is not rounded on its way; the crystal error is the stored one, which every transmitter reads at its start.
- **Transmission.** A transmitter runs as a process of its own while its window is shown. "_**Stop**_" ends it, and the menu comes back once the transmitter has ended and the hardware is free for the next transmission. A transmission that ends by itself closes its window. A transmitter that refuses to start or fails is shown with its own error message, and its warnings are shown after the transmission.
- **Start on its own.** Every UI script is a command of the system that takes no arguments but `-h` / `--help`. A UI script that ends, also on a closed terminal, stops the transmitter it started.
