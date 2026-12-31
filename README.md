![rpitx-ui-logo](./doc/rpitx-ui-logo.png)
## About rpitx-ui
**rpitx-ui** is a modular SDR transmitter toolkit for Raspberry Pi that works on frequencies from **150 kHz** up to **1000 MHz**.

It is a modernized fork of [rpitx] that rewrites every transmitter in modern C++20 as a [standalone module](#transmitter-modules) around shared DSP / audio / CLI libraries (_see [changes to core functionality](#changes-to-core-functionality) for the full list_), ships a [convenient console user interface](#user-interface-changes), and replaces the legacy Makefiles with a modern CMake-based build system.

The [`install.sh`](./install.sh) script installs all system dependencies and builds `librpitx` under the local tree. The installation is system-wide: binaries go to `/usr/bin`, the UI library to `/usr/lib/rpitx-ui`, resource files to `/usr/share/rpitx-ui`, and the `rpitx-ui` command is available to the whole system.

> [!NOTE]
> Synchronization with [upstream][rpitx] is no longer maintained - the project evolves independently as its own ecosystem focused on building a modular, reusable architecture. The target system is **Raspberry Pi OS (_Debian Trixie, 32/64-bit_)** and newer releases.

## Project support
[![Buy Me a Coffee: Make a donation][BuyMeACoffee-badge]](https://buymeacoffee.com/igrikxd)&nbsp;[![PayPal: Make a donation][PayPal-badge]](https://www.paypal.com/donate/?hosted_button_id=Q8PRFPXKKSDAQ)&nbsp;[![Revolut: Make a donation][Revolut-badge]](https://revolut.me/iharygxob)

Your support helps me continue developing open-source projects like [WSPR-beacon](https://github.com/IgrikXD/WSPR-beacon) and [Easy-SDR](https://github.com/IgrikXD/Easy-SDR), while also enabling the creation of new tools that benefit the community.

## Current development progress
[![GitHub Actions: rpitx-ui 64-bit build status][rpitx-ui-64-bit-build-badge]](https://github.com/IgrikXD/rpitx-ui/actions/workflows/rpitx-ui-64-bit-build.yml)&nbsp;[![GitHub Actions: rpitx-ui 32-bit build status][rpitx-ui-32-bit-build-badge]](https://github.com/IgrikXD/rpitx-ui/actions/workflows/rpitx-ui-32-bit-build.yml)&nbsp;![Package version](https://img.shields.io/badge/latest%20package%20version-1.103-blue.svg?longCache=true&style=for-the-badge)

## Supported hardware
**rpitx-ui** works only on Raspberry Pi boards built on the SoCs supported by the `librpitx` backend:

| SoC | Raspberry Pi boards | Status |
|:---|:---|:---:|
| BCM2835 | Raspberry Pi 1 Model A / A+ / B / B+, Zero, Zero W, Compute Module 1 | Supported |
| BCM2836 | Raspberry Pi 2 Model B (_v1.0 / v1.1_) | Supported |
| BCM2837 | Raspberry Pi 2 Model B (_v1.2_), Raspberry Pi 3 Model B, Compute Module 3 | Supported |
| BCM2837B0 | Raspberry Pi 3 Model A+ / B+, Compute Module 3+ (_and later Raspberry Pi 2 Model B / 3 Model B revisions_) | Supported |
| BCM2710A1 (_RP3A0_) | Raspberry Pi Zero 2 W, Compute Module 0 | Supported |
| BCM2711 | Raspberry Pi 4 Model B, Raspberry Pi 400, Compute Module 4 / 4S | Supported |
| BCM2712 | Raspberry Pi 5, Raspberry Pi 500 / 500+, Compute Module 5 | **Not supported** |
| Non-Broadcom SoCs | Orange Pi, Radxa / Rock Pi, Banana Pi, ODROID, Libre Computer and other single-board computers | **Not supported** |

[`install.sh`](./install.sh) detects the SoC from the device tree and aborts the installation on unsupported hardware before any change is made to the system.

## Installation process
Clone the **rpitx-ui** repository:
```sh
git clone https://github.com/IgrikXD/rpitx-ui
cd rpitx-ui
```
Optionally, you can add any resource files you need to the [`src/resources`](./src/resources/) directory before installation. They will be copied to the system resource directory `/usr/share/rpitx-ui` during the installation process.

Install the **rpitx-ui** package:
```sh
./install.sh
```

To run the tests for the [shared utility libraries](#changes-to-core-functionality) and the transmitter modules during installation, use the `--enable-testing` flag. A failing test aborts the installation before any binaries are installed system-wide or the Raspberry Pi boot configuration is modified:
```sh
./install.sh --enable-testing
```

Before making any change to the system, the installer checks that it is running on [supported hardware](#supported-hardware) and aborts the installation otherwise. To skip this check (_e.g. in an emulated build environment or on unsupported hardware_), use the `--skip-hardware-check` flag:
```sh
./install.sh --skip-hardware-check
```

To add new audio, picture or video files for transmission after installation, place them directly into `/usr/share/rpitx-ui` - a later reinstallation or update of **rpitx-ui** keeps them. You can override the default resource directory path by setting the `RPITX_RESOURCES_LOCATION` environment variable.

## Uninstallation process
To remove **rpitx-ui** from the system, run the uninstallation script from the project directory:
```sh
./uninstall.sh
```
This will remove all **rpitx-ui** binaries, shell scripts, the UI library `/usr/lib/rpitx-ui`, the resource directory `/usr/share/rpitx-ui` (_with the files you added to it_), the stored crystal error of the board and the settings of **rpitx-ui** in the Raspberry Pi boot configuration.

## Usage
Connect a wire (_acts as an antenna_) to [GPIO 4](https://www.raspberrypi.com/documentation/computers/images/GPIO-Pinout-Diagram-2.png) or use [a separate PCB with SMA output](https://github.com/IgrikXD/rpitx-coax-pcb). Using an expansion board is the preferred option, as it allows you to use a coaxial SMA connector to connect radio equipment and an output filter to suppress interference.

> [!CAUTION]
> Transmitting over the air may violate radio spectrum regulations and result in serious legal consequences. The author assumes no responsibility for any misuse of this project.

Run the **rpitx-ui** application:
```sh
rpitx-ui
```

As an alternative, you can run the transmitters directly through the CLI: the README of every [transmitter module](#transmitter-modules) lists its CLI parameters with examples of the command line.

### Crystal error of the board
**rpitx-ui** corrects the carrier and the sample rate of every mode for the crystal error of the board: a value within `[-200, 200]` ppm, above 0 when the board transmits too high. Select "_**Set crystal error**_" in the main menu, or store the value yourself:
```sh
echo 10.4 | sudo tee /etc/rpitx-ui-crystal-ppm
```
The `--ppm` option of a binary replaces the stored value for one transmission. While the file holds anything else, the binaries refuse to start without `--ppm`. Without the file no correction is made.

To find the crystal error of your board, set it to 0, transmit an unmodulated carrier in the "_**Tune**_" mode and measure its frequency with a calibrated receiver: the crystal error is `(measured - requested) / requested * 1000000` ppm, e.g. 10.4 ppm for a 434 MHz carrier measured at 434.0045 MHz. Without such a receiver, a board whose clock systemd-timesyncd has kept synchronized for several hours gives an estimate: `timedatectl timesync-status` prints it as `Frequency`, with the opposite sign. The error changes with the temperature of the board, so measure it in the conditions the board transmits in.

## Differences from the original [rpitx] package
The original [rpitx] is taken as of commit [`cce1fe6`](https://github.com/F5OEO/rpitx/commit/cce1fe6acf90d4d34ce304aed48fe80ec4ff51e7), from which **rpitx-ui** was forked: later changes of the original are not part of the comparison, here and in the READMEs of the modules.

### User interface changes
You no longer need to run the `./easytest.sh` command of the original [rpitx] from the project directory every time. You can simply run the `rpitx-ui` command from anywhere on the system - during installation, the CMake install step copies [`rpitx-ui.sh`](./rpitx-ui.sh) to `/usr/bin/rpitx-ui`.  
![rpitx-ui-running](./doc/rpitx-ui-running.gif)

The main menu now shows the modes in groups, each with a menu of its own: "_**Analog modes**_", "_**Digital modes**_" and "_**Test signals**_". Every mode has its own UI script, installed as a command named after its [transmitter module](#transmitter-modules) (_e.g. `pinfm-ui`_). The main menu starts this script and passes it the output frequency you have set; started on its own, the script has a menu with the same settings. The UI scripts share the [`ui`](./src/utils/ui/README.md) library.

The user interface lets you select the specific file used for transmission. The menu filters files by the extension or name required for the chosen mode:
- "_**WFM**_" / "_**NFM**_" / "_**SSB**_" / "_**AM**_" - any libsndfile-supported audio file (`.aif`, `.aiff`, `.caf`, `.flac`, `.mp3`, `.wav`)
- "_**Spectrum**_" - `.jpg` (_pictures larger than 320x256 are scaled down_)
- "_**SSTV**_" - `.jpg` (_pictures are scaled to fit the picture size of the selected SSTV mode and centered on a black background_)
- "_**DVB**_" - any video file `ffmpeg` decodes (`.avi`, `.mkv`, `.mov`, `.mp4`, `.mpeg`, `.mpg`, `.ts`, `.webm`), converted to the bit rate of the selection
- "_**IQ**_" - the recordings of the mode in the home directory (_`rpitx-ui-iq-record-<date>-<time>.iq`_)

After selecting a file for transmission, you can choose the playback mode: "_**loop**_" (_replay continuously_) or "_**once**_" (_play once and stop at end of file_).

Added the ability to send a custom message in the "_**Pocsag**_", "_**RTTY**_", "_**CW**_", "_**FSQ**_", "_**OOK**_" and "_**FT8**_" modes and to specify your callsign in the "_**Opera**_", "_**Foxhunt**_", "_**FSQ**_" and "_**FT8**_" modes.

Added the "_**CW**_", "_**RFgen**_", "_**Foxhunt**_", "_**FSQ**_", "_**OOK**_", "_**DVB**_" and "_**FT8**_" modes to the main menu, and the selection of mode-specific settings to the "_**WFM**_" (_"**FmRds**" in `./easytest.sh`_), "_**NFM**_", "_**SSB**_", "_**SSTV**_", "_**Pocsag**_", "_**Opera**_" and "_**RTTY**_" modes - see [transmitter modules](#transmitter-modules).

The "_**FreeDV**_" mode of `./easytest.sh` and the separate `./ft8menu.sh` UI script were removed. The "_**RfMyFace**_" entry of `./easytest.sh` is now the "_**Camera**_" picture source of the "_**Spectrum**_" mode. The separate `./rtlmenu.sh` UI script of the original [rpitx] has become the independent UI of the "_**IQ**_" mode, `pisendiq-ui`, which can also be opened from the main menu. It records, plays and retransmits with an RTL-SDR receiver.

Added the "_**Set crystal error**_" entry to the main menu, which stores the crystal error of the board for every mode - see [crystal error of the board](#crystal-error-of-the-board).

In custom-input modes, required values are validated before transmission starts: empty required fields are rejected, and numeric / mode-specific inputs are additionally checked for malformed or out-of-range values. If validation fails, a clear error message is shown and **the transmission is not started**.

A window with a "_**Stop**_" button is shown while a transmission runs, and closes by itself when the transmission ends. A transmission that starts later, e.g. in the next time slot of FT8, is shown as waiting until its signal is on the air. The UI respects the [transmitter lock](./src/utils/runtime/README.md): after "_**Stop**_" it returns to the menu only when the transmitter has ended and released the lock, and a transmission does not start while another transmitter holds it. If a transmitter refuses to start or fails, its error message is shown, e.g. for a frequency that it cannot transmit.

### Transmitter modules
Every transmitter of **rpitx-ui** is a standalone C++20 binary written from scratch. The README of a transmitter describes the signal, how to receive it, the CLI parameters with examples of the command line and, where the transmitter replaces one of the original [rpitx], what has changed against it:

| Module | Description |
|:---|:---|
| [`piam`](./src/piam/README.md) | Audio file or audio stream as an AM signal with a full carrier |
| [`pichirp`](./src/pichirp/README.md) | Carrier that sweeps a band back and forth |
| [`pidvb`](./src/pidvb/README.md) | Video file as digital television in the "_**DVB-S**_" or "_**DVB-S2**_" standard, with a selectable symbol rate and code rate |
| [`pifmrds`](./src/pifmrds/README.md) | Audio file or audio stream as wideband FM (_WFM_) broadcast, mono or stereo, with RDS (_PI code, PS name, RadioText_) and a 50 us or 75 us pre-emphasis |
| [`pifoxhunt`](./src/pifoxhunt/README.md) | Transmitter of a fox hunt (_amateur radio direction finding, ARDF_): the "_**MO**_" finish beacon or one of the transmitters "_**MOE**_" - "_**MO5**_" in the "_**A1A**_" or "_**A2A**_" emission mode, with an optional callsign |
| [`pifsq`](./src/pifsq/README.md) | Fast Simple QSO (_FSQ_) text message, "_**Directed**_" or "_**Undirected**_", in the "_**FSQ-2**_", "_**FSQ-3**_", "_**FSQ-4.5**_" or "_**FSQ-6**_" mode |
| [`pift8`](./src/pift8/README.md) | Weak-signal FT8 message, a "_**CQ**_" call or a "_**Text**_" of up to 13 characters, in the "_**Even**_", "_**Odd**_" or "_**Any**_" time slot |
| [`pimorse`](./src/pimorse/README.md) | Custom message in Morse code (_CW_) at an adjustable speed in words per minute |
| [`pinfm`](./src/pinfm/README.md) | Audio file or audio stream as narrowband FM (_NFM_) with a "_**Wide**_" (_+-5 kHz_) or "_**Narrow**_" (_+-2.5 kHz_) deviation |
| [`piook`](./src/piook/README.md) | On-off keying (_OOK_) of the carrier with the pulses and gaps of any protocol, entered as "_**Symbols**_" or as "_**Timings**_" |
| [`piopera`](./src/piopera/README.md) | Opera callsign beacon in the "_**Op05**_", "_**Op1**_", "_**Op2**_", "_**Op4**_", "_**Op8**_", "_**Op16**_" or "_**Op32**_" mode |
| [`pipocsag`](./src/pipocsag/README.md) | POCSAG pager call with an "_**Alphanumeric**_", "_**Numeric**_" or "_**Tone-only**_" message for function "_**A**_" - "_**D**_" in the "_**POCSAG-512**_", "_**POCSAG-1200**_" or "_**POCSAG-2400**_" mode |
| [`pirfgen`](./src/pirfgen/README.md) | Wideband RF signal for laboratory use: "_**Noise**_", "_**Sweep**_" or "_**Multitone**_" |
| [`pirtty`](./src/pirtty/README.md) | Radioteletype (_RTTY_) message in the "_**RTTY-45**_", "_**RTTY-50**_" or "_**RTTY-75**_" mode |
| [`pisendiq`](./src/pisendiq/README.md) | IQ samples of an SDR recording or of another program |
| [`pispectrumpaint`](./src/pispectrumpaint/README.md) | Picture painted onto the waterfall of a receiver |
| [`pissb`](./src/pissb/README.md) | Audio file or audio stream as single sideband (_SSB_), "_**USB**_" or "_**LSB**_" |
| [`pisstv`](./src/pisstv/README.md) | Slow-scan television (_SSTV_) picture in the "_**Martin-M1**_" / "_**M2**_", "_**Scottie-S1**_" / "_**S2**_", "_**Robot-36**_" / "_**72**_" or "_**PD-90**_" / "_**120**_" / "_**180**_" mode |
| [`pitune`](./src/pitune/README.md) | Unmodulated carrier |

### Changes to core functionality
The transmitters share a common foundation of libraries, which changes the following against the original [rpitx]:

- **DMA integration via librpitx.** The binaries call into `librpitx` directly instead of pipelining audio through external `csdr` stages, which removes the intermediate format conversions and the long start-up delays of the original shell pipelines.
- **Carrier PLL setup.** A carrier or a modulated band that the hardware would transmit somewhere else is refused, the PLL divider is chosen so that a modulated band stays in one piece, and every transmission runs the carrier PLL with the same loop gains - see [`clock`](./src/utils/clock/README.md).
- **Crystal error of the board.** The carrier and the sample rate are corrected for the [crystal error of the board](#crystal-error-of-the-board) instead of the frequency correction of the system clock synchronization, with which successive transmissions drifted by several ppm in the hour after a boot - see [`clock`](./src/utils/clock/README.md).
- **Clean start and end of transmission.** The input is transmitted from its first sample to its last and the carrier is on only during the transmission - see [`dma`](./src/utils/dma/README.md). GPIO 0 - 27 get back the drive strength, hysteresis and slew setting they had before it.
- **One transmitter at a time.** A transmitter refuses to start while another one is active instead of breaking its transmission, and stops cleanly on the stop signals (_`SIGTERM`, `SIGINT`, `SIGQUIT`, `SIGTSTP`, `SIGPIPE`, `SIGHUP`_), where most of the original transmitters ended on any signal, a resized terminal window included; one that feeds a DMA buffer runs with real-time scheduling, so the buffer stays fed while other processes load the CPU - see [`runtime`](./src/utils/runtime/README.md).
- **Killed or crashed transmitter.** A guard process releases the hardware when a transmitter is killed (_`SIGKILL`_) or crashes: it stops the DMA engine and the clock generator, which would go on transmitting, and frees the memory of the engine - see [`runtime`](./src/utils/runtime/README.md).
- **CLI.** Named options with checked values and uniform help and error messages replace the legacy `atof` / `strtol` parsing, which silently accepted invalid input; the carrier frequency is kept in whole Hz, where most of the original transmitters rounded it to a `float` - see [`cli`](./src/utils/cli/README.md).
- **Error handling.** A failure (_invalid arguments, a missing input file, a DMA bring-up error, a runtime DSP error_) is reported as a single human-readable diagnostic and ends the binary with an error status.
- **Audio I/O.** Mono or stereo audio in any format libsndfile reads is taken from a file or from stdin (_a few formats from a file only_) and resampled to the rate of each modulator, so the binaries can be driven from a live capture or an external DSP chain without temporary files; IQ samples are read as raw samples without a header as well - see [`audio`](./src/utils/audio/README.md).
- **Signal processing.** The filters, the AGC and the Hilbert transformer of the audio modes run inside the binaries - see [`dsp`](./src/utils/dsp/README.md).
- **Picture I/O.** Pictures are read as PGM / PPM images, whose header states their size, from a file or from stdin, instead of files of raw pixels without a header - see [`image`](./src/utils/image/README.md).
- **Morse code.** Every binary that keys Morse code takes its code table and its timing from one place - see [`morse`](./src/utils/morse/README.md).

## How to contact me?
- E-mail: igor.nikolaevich.96@gmail.com
- Telegram: https://t.me/igrikxd
- LinkedIn: https://www.linkedin.com/in/igor-yatsevich/

[rpitx]: https://github.com/F5OEO/rpitx
[BuyMeACoffee-badge]: https://img.shields.io/badge/Buy%20Me%20a%20Coffee-Make%20a%20donation-FFDD00.svg?logo=buymeacoffee&style=for-the-badge
[PayPal-badge]: https://img.shields.io/badge/PayPal-Make%20a%20donation-blue.svg?logo=data:image/svg+xml;base64,PHN2ZyB2aWV3Qm94PSIwIDAgMjQgMjQiIHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8yMDAwL3N2ZyI+PHBhdGggZD0iTTE5LjcxNSA2LjEzM2MuMjQ5LTEuODY2IDAtMy4xMS0uOTk5LTQuMjY2QzE3LjYzNC42MjIgMTUuNzIxIDAgMTMuMzA3IDBINi4yMzVjLS40MTggMC0uOTE2LjQ0NC0xIC44ODlMMi4zMjMgMjAuNjIyYzAgLjM1Ni4yNS44LjY2NS44aDQuMzI4bC0uMjUgMS45NTZjLS4wODQuMzU1LjE2Ni42MjIuNDk4LjYyMmgzLjY2M2MuNDE3IDAgLjgzMi0uMjY3LjkxNS0uNzExdi0uMjY3bC43NDktNC42MjJ2LS4xNzhjLjA4My0uNDQ0LjUtLjguOTE1LS44aC41YzMuNTc4IDAgNi4zMjUtMS41MSA3LjE1Ni01Ljk1NS40MTgtMS44NjcuMjUyLTMuMzc4LS43NDctNC40NDUtLjI1LS4zNTUtLjY2Ni0uNjIyLTEtLjg4OSIgZmlsbD0iIzAwOWNkZSIvPjxwYXRoIGQ9Ik0xOS43MTUgNi4xMzNjLjI0OS0xLjg2NiAwLTMuMTEtLjk5OS00LjI2NkMxNy42MzQuNjIyIDE1LjcyMSAwIDEzLjMwNyAwSDYuMjM1Yy0uNDE4IDAtLjkxNi40NDQtMSAuODg5TDIuMzIzIDIwLjYyMmMwIC4zNTYuMjUuOC42NjUuOGg0LjMyOGwxLjE2NC03LjM3OC0uMDgzLjI2N2MuMDg0LS41MzMuNS0uODg5Ljk5OC0uODg5aDIuMDhjNC4wNzkgMCA3LjI0MS0xLjc3OCA4LjI0LTYuNzU1LS4wODMtLjI2NyAwLS4zNTYgMC0uNTM0IiBmaWxsPSIjMDEyMTY5Ii8+PHBhdGggZD0iTTkuNTYzIDYuMTMzYy4wODItLjI2Ni4yNS0uNTMzLjQ5OC0uNzEuMTY2IDAgLjI1LS4wOS40MTYtLjA5aDUuNDk0Yy42NjYgMCAxLjMzLjA5IDEuODMuMTc4LjE2NiAwIC4zMzMgMCAuNDk4LjA4OS4xNjguMDg5LjMzNC4wODkuNDE4LjE3OGguMjVjLjI0OC4wODkuNDk3LjI2Ni43NDguMzU1LjI0OC0xLjg2NiAwLTMuMTEtLjk5OS00LjM1NUMxNy43MTcuNTMzIDE1LjgwNCAwIDEzLjM5IDBINi4yMzVjLS40MTggMC0uOTE2LjM1Ni0xIC44ODlMMi4zMjMgMjAuNjIyYzAgLjM1Ni4yNS44LjY2NS44aDQuMzI4bDEuMTY0LTcuMzc4IDEuMDg0LTcuOTF6IiBmaWxsPSIjMDAzMDg3Ii8+PC9zdmc+&style=for-the-badge
[Revolut-badge]: https://img.shields.io/badge/Revolut-Make%20a%20donation-black.svg?logo=data:image/svg+xml;base64,PHN2ZyByb2xlPSJpbWciIHZpZXdCb3g9IjAgMCAyNCAyNCIgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzIwMDAvc3ZnIj48dGl0bGU+UmV2b2x1dDwvdGl0bGU+PHBhdGggZD0iTTIwLjkxMzMgNi45NTY2QzIwLjkxMzMgMy4xMjA4IDE3Ljc4OTggMCAxMy45NTAzIDBIMi40MjR2My44NjA1aDEwLjk3ODJjMS43Mzc2IDAgMy4xNzcgMS4zNjUxIDMuMjA4NyAzLjA0My4wMTYuODQtLjI5OTQgMS42MzMtLjg4NzggMi4yMzI0LS41ODg2LjU5OTgtMS4zNzUuOTMwMy0yLjIxNDQuOTMwM0g5LjIzMjJhLjI3NTYuMjc1NiAwIDAgMC0uMjc1NS4yNzUydjMuNDMxYzAgLjA1ODUuMDE4LjExNDIuMDUyLjE2MTJMMTYuMjY0NiAyNGg1LjMxMTRsLTcuMjcyNy0xMC4wOTRjMy42NjI1LS4xODM4IDYuNjEtMy4yNjEyIDYuNjEtNi45NDk0ek02Ljg5NDMgNS45MjI5SDIuNDI0VjI0aDQuNDcwNHoiLz48L3N2Zz4=&style=for-the-badge
[rpitx-ui-64-bit-build-badge]: https://img.shields.io/github/actions/workflow/status/IgrikXD/rpitx-ui/rpitx-ui-64-bit-build.yml?&longCache=true&style=for-the-badge&label=rpitx-ui%2064-bit%20build&logo=raspberry-pi
[rpitx-ui-32-bit-build-badge]: https://img.shields.io/github/actions/workflow/status/IgrikXD/rpitx-ui/rpitx-ui-32-bit-build.yml?&longCache=true&style=for-the-badge&label=rpitx-ui%2032-bit%20build&logo=raspberry-pi
