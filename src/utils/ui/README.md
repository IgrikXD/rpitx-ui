# ui
User interface library: the windows, the shared settings and the run of a transmitter that the UI scripts of **rpitx-ui** have in common, as shell functions on top of whiptail.

## Purpose
For every UI script: the main menu and the UI script of each transmitter module. A UI script asks for the parameters of its mode and leaves the windows, the shared settings and the start and the stop of its transmitter to this library, so every mode looks and behaves in the same way.

## Features
- **Windows.** Menus, input boxes and messages have one look in every mode. An input is checked before a transmission starts, in the same way in every language of the system, and an error message names what is wrong with it.
- **Files.** A mode that transmits a file lists the files that it can transmit, those of `/usr/share/rpitx-ui` (_or of `RPITX_RESOURCES_LOCATION`_) or its own recordings in the home directory, and asks for the playback mode, "_**loop**_" or "_**once**_".
- **Shared settings.** The output frequency and the [crystal error of the board](../../../README.md#crystal-error-of-the-board) are shown and modified in the same way in the main menu and in a UI script started on its own. The main menu hands its output frequency to the UI script of a mode. The frequency is entered in MHz with up to 6 decimals and reaches the transmitter without rounding; the crystal error is the stored one, which every transmitter reads at its start.
- **Transmission.** A window is shown while a transmitter runs: "_**Transmitting**_" from the moment the transmitter reports the start of its signal (_the line `<module>: transmission started.`_), and "_**Waiting for the start of the transmission**_" before that when the start takes long, e.g. until the next time slot of FT8. A mode with silent periods names its schedule in the window, e.g. "_**Transmitting in its minute of every 5 minutes**_" for a hidden transmitter of a fox hunt. "_**Stop**_" ends the transmitter, and the menu comes back once it has ended and released the [transmitter lock](../runtime/README.md). A transmission does not start while another transmitter holds the lock. A transmission that ends by itself closes its window. A preparation that takes long, such as the conversion of a large picture, has such a window too. A transmitter that refuses to start or fails is shown with its own error message, and so is a program that prepares or feeds the transmission; the warnings of the transmitter and of the program that feeds it are shown after the transmission.
- **Start on its own.** Every UI script is a command of the system that takes no arguments but `-h` / `--help`. A UI script that ends, also on a signal or a closed terminal, stops the transmitter and the other programs it started; the main menu also stops the UI script of the mode it runs.

## Tests
To run the unit tests of the library, install [Bats](https://github.com/bats-core/bats-core) with its assertion libraries and start it from the root of the repository:
```sh
sudo apt install bats bats-assert bats-support
bats src/utils/ui/tests
```
