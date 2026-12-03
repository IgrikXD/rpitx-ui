![rpitx-ui-logo](/doc/rpitx-ui-logo.png)
## About rpitx-ui
[rpitx] is a general radio frequency SDR transmitter for Raspberry Pi which can work on frequencies from **5 kHz** up to **1500 MHz**. 

**rpitx-ui** is a modernized fork of [rpitx] that ships a [convenient console user interface](#user-interface-changes), replaces the legacy Makefiles with a modern CMake-based build system, and rewrites most transmitter binaries in modern C++20 around a shared DSP / audio / CLI infrastructure - see [changes to core functionality](#changes-to-core-functionality) for the full list.

The [`install.sh`](./install.sh) script installs all system dependencies, builds `librpitx` (_and optionally `ft8_lib`_) under the local tree, and installs binaries to `/usr/bin` and resource files to `/usr/share/rpitx-ui`, so **rpitx-ui** can be run from any directory without being tied to the cloned repository.

> [!WARNING]
> The current upstream [rpitx] has a `dvb/dvbsenco8.s` build error. **rpitx-ui** is based on [rpitx] commit [cce1fe6](https://github.com/F5OEO/rpitx/commit/cce1fe6acf90d4d34ce304aed48fe80ec4ff51e7), builds cleanly, and is adapted to work on **Raspberry Pi OS (_64-bit, Debian Trixie_)**. Synchronization with upstream is no longer maintained - **rpitx-ui** evolves independently as its own ecosystem focused on fixing upstream bugs and building a modular, reusable architecture.

## Project support
[![BTC: Make a donation][BTC-badge]](https://nowpayments.io/donation/wsprbeacon)&nbsp;[![PayPal: Make a donation][PayPal-badge]](https://www.paypal.com/donate/?hosted_button_id=Q8PRFPXKKSDAQ)&nbsp;[![Revolut: Make a donation][Revolut-badge]](https://revolut.me/iharygxob)

Your support helps me continue developing open-source projects like [WSPR-beacon](https://github.com/IgrikXD/WSPR-beacon) and [Easy-SDR](https://github.com/IgrikXD/Easy-SDR), while also enabling the creation of new tools that benefit the community.

## Current development progress
[![GitHub Actions: rpitx-ui 64-bit build status][rpitx-ui-64-bit-build-badge]](https://github.com/IgrikXD/rpitx-ui/actions/workflows/rpitx-ui-64-bit-build.yml)&nbsp;[![GitHub Actions: rpitx-ui 32-bit build status][rpitx-ui-32-bit-build-badge]](https://github.com/IgrikXD/rpitx-ui/actions/workflows/rpitx-ui-32-bit-build.yml)&nbsp;![Package version](https://img.shields.io/badge/latest%20package%20version-1.45-blue.svg?longCache=true&style=for-the-badge)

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

To build only the core targets used directly by the `rpitx-ui` interface (_skipping optional binaries and the ft8_lib dependency_), use the `--skip-optional` flag:
```sh
./install.sh --skip-optional
```

To run the tests for the [shared utility libraries](#changes-to-core-functionality) during installation, use the `--enable-testing` flag. A failing test aborts the installation before any binaries are installed system-wide or the Raspberry Pi boot configuration is modified:
```sh
./install.sh --enable-testing
```

Before making any change to the system, the installer checks that it is running on [supported hardware](#supported-hardware) and aborts the installation otherwise. To skip this check (_e.g. in an emulated build environment or on unsupported hardware_), use the `--skip-hardware-check` flag:
```sh
./install.sh --skip-hardware-check
```

To add new files for transmission after installation, place them directly into `/usr/share/rpitx-ui` - a later reinstallation or update of **rpitx-ui** keeps them. You can override the default resource directory path by setting the `RPITX_RESOURCES_LOCATION` environment variable.

## Uninstallation process
To remove **rpitx-ui** from the system, run the uninstallation script from the project directory:
```sh
./uninstall.sh
```
This will remove all **rpitx-ui** binaries, shell scripts, and resource files.

## Usage
Connect a wire (_acts as an antenna_) to [GPIO 4](https://www.raspberrypi.com/documentation/computers/images/GPIO-Pinout-Diagram-2.png) or use [a separate PCB with SMA output](https://github.com/IgrikXD/rpitx-coax-pcb). Using an expansion board is the best option, as it allows you to use a coaxial SMA connector to connect radio equipment and an output filter to suppress interference.

Run the **rpitx-ui** application:
```sh
rpitx-ui
```

## Differences from the original [rpitx] package

### User interface changes
You no longer need to run the [`./easytest.sh`](./easytest.sh) command from the project directory every time. You can simply run the `rpitx-ui` command from anywhere on the system - during installation, [`./easytest.sh`](./easytest.sh) is copied to `/usr/bin/rpitx-ui` via CMake.  
![rpitx-ui-running](./doc/rpitx-ui-running.gif)

[`easytest.sh`](./easytest.sh) now has a friendlier user interface and lets you select the specific file used for transmission in the "_**Spectrum**_", "_**WFM**_", "_**NFM**_", "_**SSB**_", "_**AM**_", "_**SSTV**_" and "_**DVB**_" modes. The menu filters files by the extension required for the chosen mode:
- "_**WFM**_" / "_**NFM**_" / "_**SSB**_" / "_**AM**_" - any libsndfile-supported audio file (`.aif`, `.aiff`, `.caf`, `.flac`, `.mp3`, `.wav`)
- "_**Spectrum**_" - `.jpg` (_pictures larger than 320x256 are scaled down_)
- "_**SSTV**_" - `.jpg` (_pictures are scaled to the picture size of the selected SSTV mode_)
- "_**DVB**_" - any video file `ffmpeg` decodes (`.avi`, `.mkv`, `.mov`, `.mp4`, `.mpeg`, `.mpg`, `.ts`, `.webm`), converted to the bit rate of the selected mode

After selecting a file for transmission, you can choose the playback mode: "_loop_" (_replay continuously_) or "_once_" (_play once and stop at end of file_).

Added the ability to send a custom message in the "_**Pocsag**_", "_**RTTY**_", "_**CW**_", "_**FSQ**_" and "_**OOK**_" modes and to specify your call sign in the "_**Opera**_", "_**Foxhunt**_" and "_**FSQ**_" modes.

Added "_**CW**_" mode for Morse code transmission with a custom message and adjustable transmission speed in words per minute (_WPM_).  
![rpitx-ui-cw-mode](./doc/rpitx-ui-cw-mode.gif)

Added "_**RFgen**_" mode for wideband RF signal generation. You can choose one of three generator types - "_**Noise**_" (_uniform pseudo-random noise_), "_**Sweep**_" (_fast sawtooth sweep_), or "_**Multitone**_" (_random fast-hopping across equidistant tones_) - then enter the bandwidth in Hz (_and the number of tones for "**Multitone**"_).  
![rpitx-ui-rfgen-mode](./doc/rpitx-ui-rfgen-mode.gif)

Added NFM deviation-mode selection for the "_**NFM**_" transmitter: "_**Wide**_" (_+-5 kHz deviation for 25 kHz amateur VHF/UHF channels_) or "_**Narrow**_" (_+-2.5 kHz deviation for 12.5 kHz PMR/DMR-style channels_).  
![rpitx-ui-nfm-mode](./doc/rpitx-ui-nfm-mode.gif)

Added SSB sideband selection ("_**USB**_" / "_**LSB**_") for the "_**SSB**_" transmitter, replacing the original [rpitx] hard-coded single-sideband behavior.  
![rpitx-ui-ssb-mode](./doc/rpitx-ui-ssb-mode.gif)

Added RDS parameter setup for the "_**WFM**_" transmitter (_formerly labeled "**FmRds**" in the menu_): RDS Programme Identification (_PI_) code, Programme Service (_PS_) name, RadioText (_RT_), and 50 us / 75 us FM pre-emphasis selection.  
![rpitx-ui-wfm-mode](./doc/rpitx-ui-wfm-mode.gif)

Added SSTV mode selection for the "_**SSTV**_" transmitter - "_**Martin M1**_" / "_**M2**_", "_**Scottie S1**_" / "_**S2**_", "_**Robot 36**_" / "_**72**_" and "_**PD-90**_" / "_**120**_" / "_**180**_" - replacing the original [rpitx] hard-coded Martin M1 mode.  
![rpitx-ui-sstv-mode](./doc/rpitx-ui-sstv-mode.gif)

Added RTTY mode selection for the "_**RTTY**_" transmitter - "_**RTTY-45**_" (_45.45 baud_), "_**RTTY-50**_" and "_**RTTY-75**_", all with a 170 Hz shift - replacing the original [rpitx] hard-coded 45.45 baud mode.  
![rpitx-ui-rtty-mode](./doc/rpitx-ui-rtty-mode.gif)

Added pager address, message type, function and POCSAG mode selection for the "_**Pocsag**_" transmitter - an "_**Alphanumeric**_", "_**Numeric**_" or "_**Tone-only**_" message for function "_**A**_" - "_**D**_" in the "_**POCSAG-512**_", "_**POCSAG-1200**_" or "_**POCSAG-2400**_" mode - replacing the original [rpitx] hard-coded alphanumeric messages at 1200 bit/s.  
![rpitx-ui-pocsag-mode](./doc/rpitx-ui-pocsag-mode.gif)

Added Opera mode selection for the "_**Opera**_" transmitter - "_**Op05**_", "_**Op1**_", "_**Op2**_", "_**Op4**_", "_**Op8**_", "_**Op16**_" and "_**Op32**_" (_31 seconds to 33 minutes per callsign_) - replacing the original [rpitx] hard-coded Op05 mode.  
![rpitx-ui-opera-mode](./doc/rpitx-ui-opera-mode.gif)

Added "_**Foxhunt**_" mode for fox hunting (_amateur radio direction finding, ARDF_). You can choose the transmitter of the classic ARDF competition - the "_**MO**_" finish beacon or one of the transmitters "_**MOE**_", "_**MOI**_", "_**MOS**_", "_**MOH**_" and "_**MO5**_" - and the "_**A1A**_" or "_**A2A**_" emission mode, then enter the keying speed in words per minute (_WPM_) and, optionally, a callsign.  
![rpitx-ui-foxhunt-mode](./doc/rpitx-ui-foxhunt-mode.gif)

Added "_**FSQ**_" mode for Fast Simple QSO text messages. You can enter your callsign, choose a "_**Directed**_" message (_for the station of a callsign or for all stations_) or an "_**Undirected**_" one, enter the message and choose the FSQ mode - "_**FSQ-2**_", "_**FSQ-3**_", "_**FSQ-4.5**_" or "_**FSQ-6**_".  
![rpitx-ui-fsq-mode](./doc/rpitx-ui-fsq-mode.gif)

Added "_**OOK**_" mode for on-off keying of the carrier with the pulses and gaps of any protocol. You can choose the message type - "_**Symbols**_" (_a string of 1 and 0: the carrier on or off for a symbol time each_) or "_**Timings**_" (_the durations of the pulses and gaps in microseconds_) - then enter the sequence, the symbol time of a message of symbols, the repeat count and the pause between the repetitions.  
![rpitx-ui-ook-mode](./doc/rpitx-ui-ook-mode.gif)

Added "_**DVB**_" mode for digital television. You can choose a video file, the standard - "_**DVB-S**_" or "_**DVB-S2**_" - the symbol rate ("_**125000**_", "_**66000**_" or "_**33000**_" symbols per second) and the error correction (_code rate_). The file is converted by `ffmpeg` to a transport stream of the bit rate the selection leaves, so it needs no preparation.  
![rpitx-ui-dvb-mode](./doc/rpitx-ui-dvb-mode.gif)

In custom-input modes, required values are validated before transmission starts: empty required fields are rejected, and numeric / mode-specific inputs are additionally checked for malformed or out-of-range values. If validation fails, a clear error message is shown and **the transmission is not started**.

Fixed the "_Bye bye_" exit message not being displayed correctly when leaving the program.

### Changes to core functionality
Most transmit modes have been rewritten from scratch as standalone C++20 binaries that share a common foundation:

- **Audio I/O.** Mono or stereo audio at any libsndfile-supported sample rate is accepted via the shared [`AudioPipeline`](./src/utils/audio/audio_pipeline.h) / [`AudioRateConverter`](./src/utils/audio/audio_rate_converter.h) (_[libsndfile](https://github.com/libsndfile/libsndfile) + [libsoxr](https://github.com/chirlu/soxr/)_), which downmixes and resamples to the rate required by each modulator. Raw samples without a header (_unsigned 8-bit, signed 16-bit, 32-bit or 64-bit float_) are read as well once their format is stated. The audio source can be either a file `--audio` or stdin `--stdin`, so the binaries can be driven from a live capture or an external DSP chain without intermediate temporary files.
- **Signal processing.** Audio is filtered and leveled by the shared [`dsp`](./src/utils/dsp/) blocks: second-order IIR [`Biquad`](./src/utils/dsp/biquad.h) sections (_Direct Form I, Butterworth high- and low-pass designs with a configurable pole-pair Q for higher-order cascades_) and an [`Agc`](./src/utils/dsp/agc.h) for IQ and real samples (_fast attack, slow decay, an envelope that holds below a gate level, so a pause does not raise the gain_). A Blackman-windowed FIR [`Hilbert`](./src/utils/dsp/hilbert.h) transformer turns real audio into the analytic [`IqSample`](./src/utils/dsp/iq_sample.h) signal that single-sideband modulation needs.
- **Picture I/O.** Pictures are read as binary PGM (_P5, grayscale_) or PPM (_P6, color_) images through the shared [`PnmReader`](./src/utils/image/pnm_reader.h): the helper scripts convert the selected file with ImageMagick, so the binaries parse a trivial text header instead of linking an image-decoding library. 8- and 16-bit samples and streams of concatenated images (_e.g. `ffmpeg -f image2pipe -vcodec pgm`_) are accepted, from a file `--image` or from stdin `--stdin`.
- **Morse code.** Text is turned into Morse code by the shared [`morse_encoder`](./src/utils/morse/morse_encoder.h) helpers: a table of the letters, digits, word space and punctuation (_sorted for a binary-search lookup that ignores the case of letters, the character and word gaps of every pattern checked at compile time_), the conversion of dits, dahs and gaps into on-off keying symbols, and the length of a symbol at a given speed in words per minute after the PARIS reference word.
- **CLI.** Argument parsing is delegated to the shared [`cli`](./src/utils/cli/) helpers built on top of [CLI11](https://github.com/CLIUtils/CLI11) (_locale-independent numeric conversion, type-checked option binding, mutually exclusive option groups, uniform help/parse-error reporting_), replacing the legacy `atof` / `strtol` parsing that silently accepted invalid input.
- **Error handling.** Resource construction and the streaming loop are wrapped in `try`/`catch` so failures (_invalid arguments, missing audio file, DMA bring-up errors, runtime DSP errors_) are reported as a single human-readable diagnostic instead of an uncaught exception terminating the process.
- **DMA integration via librpitx.** The new binaries call into `librpitx` (_`iqdmasync`, `amdmasync`, `ngfmdmasync`_) directly instead of pipelining audio through external `csdr` stages, eliminating intermediate format conversions and the long start-up delays of the original shell pipelines.
- **Clean start and end of transmission.** The new binaries transmit the input from its first sample to its last (_shared [`dma`](./src/utils/dma/) helpers_): they absorb the samples that the DMA engine of `librpitx` plays back to back while its pacing FIFO fills at the start (_more than the 64 of the FIFO at the higher rates_), and let it play the samples still queued at the end - about 60 ms of audio at 48 kHz - before it stops, instead of discarding them. Every slot of the ring of the engine holds the idle sample before the start, so an engine that runs ahead of a late input plays the idle sample instead of the samples an earlier transmission left in its memory.
- **Stop signals.** The new binaries stop cleanly on `SIGTERM` (_rpitx-ui or a service manager_), `SIGINT` (_Ctrl+C_), `SIGQUIT` (_Ctrl+\\_), `SIGPIPE` (_a write to a closed output pipe_) and `SIGHUP` (_a closed terminal or SSH session_), for which the shared [`realtime`](./src/utils/realtime/) helpers install their handler: the destructors stop the DMA engine and the clock generator, which the default action of these signals leaves running. Started under `nohup`, the binaries keep ignoring `SIGHUP`. A stop signal also ends a read of stdin that waits for its producer; `--audio` and `--image` take regular files, a pipe or a device is read through `--stdin`.
- **Real-time operation.** The new binaries run with real-time scheduling, the audio ones also in flush-to-zero floating-point mode (_shared [`realtime`](./src/utils/realtime/) helpers_), so the DMA buffer stays fed while other processes load the CPU and during digital silence. On single-core boards those processes run only in the CPU time the transmitter leaves unused. A `--stdin` producer has to deliver its data at least as fast as it is transmitted: while a binary waits for input, the DMA engine repeats the samples it already holds.
- **Carrier PLL setup.** The new binaries refuse the carriers for which `librpitx` would program a PLL setting the board cannot run (_no setting for the carrier, a PLL rate below its 600 MHz minimum_) or transmit a part of the modulated band a whole integer step of the PLL multiplier away (_27 MHz for the carriers above 375 MHz on BCM2711_). The binaries that program the carrier PLL themselves choose its divider for the whole modulated band through the same shared [`clock`](./src/utils/clock/) helpers, which also warn when the PLL reports no lock.

#### Per-mode changes

**SSB ([`pissb`](./src/pissb/)) - rewritten.** The original SSB option in [rpitx] suffered from a significant delay between initiating transmission and the actual RF output, making it impractical for real use. The new binary runs the DSP chain internally - 300-3000 Hz bandpass filtering, 255-tap Blackman-windowed Hilbert transform for analytic signal generation, and asymmetric attack/decay AGC - and drives `librpitx::iqdmasync` directly with no perceptible start-up delay.

**Morse ([`pimorse`](./src/pimorse/)) - rewritten.** Renamed from `morse` to align with the project's naming convention (_pinfm, pissb, pirtty, etc._). The legacy implementation used C-style I/O, `atof` parsing, and a fixed-size `char cw[23]` buffer that could overflow on longer patterns. The new version uses `std::optional` for safe Morse table lookup, `std::string` for dynamically sized CW buffers, and named `constexpr` constants. Dit timing was corrected to the canonical PARIS relation (_one dit = `1200/WPM` ms_), replacing the earlier approximation that ran ~4 % slow. The encoding logic (_table lookup + CW OOK conversion_) was extracted into reusable [`morse_encoder`](./src/utils/morse/morse_encoder.h) utilities, and the table now covers A-Z, 0-9, space, and 15 punctuation characters so typical beacon and CQ messages transmit without silently skipping characters. The message is sent character by character, so a stop signal ends the transmission after the character in progress.

**Chirp ([`pichirp`](./src/pichirp/)) - rewritten.** The original implementation used `atof` for argument parsing (_which silently returns 0 on invalid input_), ran non-async-signal-safe `fprintf` from a handler installed for all 64 signals, mutated a plain `bool running` flag from that handler (_data race_), accepted bandwidths above the Nyquist limit without diagnosis, and contained dead code. The new version uses `std::atomic<int>` for the stop flag with the handler restricted to the stop signals, uses shared CLI parser for input validation, adds an explicit Nyquist check, and switches phase accumulation to `double` with `std::numbers::pi_v<double>` for full precision on long sweeps.

**AM ([`piam`](./src/piam/)) - rewritten.** The original path piped audio through `csdr dsb_fc` and fed `rpitx` in `IQFLOAT` mode; the Raspberry Pi has no amplitude-capable DAC (_the only on-chip amplitude control is a coarse 3-bit GPIO pad-drive quantizer_), so the `IQFLOAT` pipeline could not reproduce the AM envelope cleanly and the on-air spectrum lacked a clean constant carrier. The new version drives `librpitx::amdmasync` directly - a purpose-built AM path that maps the audio envelope onto the pad-drive quantizer while keeping the carrier frequency fixed - and runs the audio through a dedicated [`AmProcessor`](./src/piam/am_processor.h) chain (_HPF -> LPF -> scalar AGC -> DSB-FC envelope formation_).

**RFgen ([`pirfgen`](./src/pirfgen/)) - new.** A wideband RF generator with no equivalent in the original [rpitx]. Provides three modes: **Noise** (_uniform pseudo-random frequency offsets with sample-and-hold band-limiting_), **Sweep** (_deterministic linear sawtooth ramp_), and **Multitone** (_FHSS-style random hopping across a pre-computed equidistant tone comb_).

> [!CAUTION]
> The "_**RFgen**_" mode is intended **exclusively for laboratory use** (_shielded-room interference testing, receiver sensitivity/selectivity/blocking evaluation, RF front-end and filter characterization, radio protocol resilience evaluation_) and research purposes only. Using this mode to transmit over the air may violate radio spectrum regulations and result in serious legal consequences. The author assumes no responsibility for any misuse of this functionality.

**NFM ([`pinfm`](./src/pinfm/)) - rewritten.** The original NFM mode had no dedicated binary at all - it converted PCM audio through several external `csdr` stages and fed the result into the generic `rpitx` raw-RF entry point, with no built-in deviation presets, AGC, or audio-bandwidth guard. The new standalone binary drives `librpitx::ngfmdmasync` directly with per-sample frequency-deviation values, and its [`NfmProcessor`](./src/pinfm/nfm_processor.h) chain applies a 30 Hz HPF, a cascaded 4th-order 3000 Hz Butterworth LPF, scalar AGC, and a hard clamp before scaling to the selected peak deviation (_+-5 kHz wide / +-2.5 kHz narrow_).

**WFM + RDS ([`pifmrds`](./src/pifmrds/)) - rewritten.** Replaces the legacy PiFmRds stack (_mixed C/C++ sources, separate control-pipe path, `atof` / `strtol` parsing, auxiliary `rds_wav` helper_) with a self-contained C++20 binary. Audio is resampled to the 228 kHz MPX rate; the [`FmRdsProcessor`](./src/pifmrds/fmrds_processor.h) chain applies a 30 Hz HPF, selectable 50 us / 75 us broadcast pre-emphasis, a cascaded 4th-order 15 kHz Butterworth LPF, joint AGC, and MPX composition (_mono + RDS, or stereo `(L+R) + 19 kHz pilot + 38 kHz DSB-SC (L-R) + 57 kHz RDS`_), clamped to 75 kHz peak deviation. RDS generation is split into reusable [`RdsEncoder`](./src/pifmrds/rds_encoder.h) (_EN 50067 PI / PS / RT / CT groups with CRC and block offset words_) and [`RdsModulator`](./src/pifmrds/rds_modulator.h) (_differential encoding, RRC-shaped biphase pulse overlap-add, phase-locked 57 kHz subcarrier_) components. The RDS injection level is analytically normalized to 5 % of peak deviation (_3.75 kHz - the EN 50067 "high pilot level" preset_), instead of the empirically tuned scalar used in upstream PiFmRds.

**Spectrum ([`pispectrumpaint`](./src/pispectrumpaint/)) - rewritten.** Renamed from `spectrumpaint` to align with the project's naming convention. The original binary stopped the DMA engine before the last ~0.9 s of every picture (_27 of 256 rows_) had been sent and lost the first 64 pixels in the start-up burst of the engine, hard-coded the picture width to 320 pixels, chose the PLL divider for a 10 kHz window while sweeping 100 kHz (_part of the sweep could wrap by a whole step of the PLL multiplier_), used only three of the eight GPIO pad drive strengths (_the brightest pixel 17.8 dB below the full drive_), and parsed its arguments with `atof` under a handler installed for all 64 signals. The new binary reads a binary PGM picture of any size from a file or stdin (_`--loop` to repaint it_), maps black to carrier-off and the gray levels onto the six strongest drive strengths, sizes the PLL guard band to the real bandwidth, switches the carrier off as soon as `librpitx` has set it up, absorbs the start-up burst with carrier-off samples and ends the transmission only after the engine has sent the last row. The helper scripts convert the picture with ImageMagick into a temporary PGM file instead of leaving `picture.Y` / `picture.U` / `picture.V` behind, and `snap2spectrum.sh` takes its snapshot with `rpicam-still` or `libcamera-still` where `raspistill` is gone.

**Tune ([`pitune`](./src/pitune/)) - rewritten.** Renamed from `tune` to align with the project's naming convention. The original binary stored the carrier frequency as `float` (_carriers above 16.8 MHz were rounded to the nearest representable value - by up to 16 Hz at 434 MHz and 64 Hz at 1.5 GHz_), parsed its arguments with `atof`, installed a handler calling `fprintf` and toggling a plain `bool` for all 64 signals, programmed the PLL with an out-of-range multiplier when `librpitx` found no setting for the requested frequency, and reset GPIO 20 to an input on exit although the carrier never used it. The new binary validates the frequency through the shared CLI parser, sets the carrier up through the shared `clock` helpers (_which refuse the carriers below 73.3 kHz and above 1 GHz on BCM2711, below 146.5 kHz and above 2 GHz on the earlier SoCs_) and keeps it on until a stop signal.

**SSTV ([`pisstv`](./src/pisstv/)) - rewritten.** The original binary knew a single mode, Martin M1, and receivers could not decode it properly: every tone was cut down to a whole number of 10 us samples, so a scan line lasted 439.14 ms instead of 446.446 ms and the picture came out slanted, a 0.94 s trailer sat between the calibration header and the first line, and the last line was sent twice. It read a headerless RGB file that had to be exactly 320x256, parsed its arguments with `atof` and stored the carrier frequency as `float`. The new binary reads a binary PPM picture from a file or stdin (_`--loop` to retransmit it_) and sends it in the Martin M1 / M2, Scottie S1 / S2, Robot 36 / 72 or PD-90 / 120 / 180 mode (_`--mode`_) from [mode tables](./src/pisstv/sstv_mode.h) that follow the N7CXI specification. Every tone ends within half a sample of its position in the 48 kHz sample stream, and the rounding of each sample to the frequency step of the PLL is carried into the next one, so the levels and the colors stay accurate. `testsstv.sh` scales the selected picture to the picture size of the mode, and a receiver decodes the signal in USB mode at the transmit frequency, as before.

**RTTY ([`pirtty`](./src/pirtty/)) - rewritten.** The original binary sent 45.45 baud only, with two stop bits instead of 1.5, and stopped the DMA engine before the last character of the message had been sent. It did not repeat the figures shift after a space, so receivers that unshift on space (_the default of fldigi and minimodem_) printed the figures behind a space as letters ("456" as "RTY"). It swapped CR and LF, sent "@" as the "$" of the figures case, read past the end of its code table for characters the ITA2 alphabet does not have, copied the message into a 44-byte buffer (_a longer message overwrote the memory behind it_), parsed its arguments with `atof` / `atoi` and stored the carrier frequency as `float`. The new binary sends the message in the RTTY 45, 50 or 75 mode (_`--mode`: 45.45, 50 or 75 baud with a 170 Hz shift and 1.5 stop bits_) in the ITA2 alphabet of the US teleprinters (_a message with a character it does not have is refused_), opens with two LTRS codes and puts the message on a line of its own. A receiver decodes it in USB mode at the transmit frequency, as before (_space at 1000 Hz, mark at 1170 Hz_), and the rounding of each sample to the frequency step of the PLL is carried into the next one, so the shift stays at 170 Hz.

**POCSAG ([`pipocsag`](./src/pipocsag/)) - rewritten.** Renamed from `pocsag` to align with the project's naming convention. The original binary sent every message four times, kept the line feed of its input line as the last character of the message and filled a numeric message with zeros instead of spaces ("123" arrived as "12300"). For one message length in sixteen it sent an idle codeword where the synchronization codeword of the next batch belongs, it sent a pager address above 2 097 151 as another address or as none at all, did not transmit at all once the four copies exceeded 12 000 bits (_a message of more than about 200 characters, or six short ones_), and went on transmitting after `killall` had ended its process. The new binary calls one pager (_`--address`_) per transmission with an alphanumeric, numeric or tone-only message (_`--type`_) for function A - D (_`--function`_) in the POCSAG 512, 1200 or 2400 mode (_`--mode`_), from an [encoder](./src/pipocsag/pocsag_encoder.h) that follows Recommendation ITU-R M.584-2; an address no pager can have or a message with a character its type does not have is refused. A receiver decodes the signal at the transmit frequency, as before (_a 0 is sent 4.5 kHz above it, a 1 4.5 kHz below it; `--invert` swaps the two tones_).

**Opera ([`piopera`](./src/piopera/)) - rewritten.** The original binary never transmitted the last of the 239 symbols of a transmission (_a carrier-on symbol for about half of the callsigns_) and copied the callsign into a 7-byte buffer: a callsign of seven characters wrote past its end and was cut ("QA1ABCD" was sent as "QA1ABC"), and a callsign the code cannot carry went out as the frame of another one ("QA10RS" as "QA2 RS"). Its DMA engine (_`librpitx::amdmasync`_) switched GPIO 0 to another function and GPIO 1 - 3 and 5 - 9 to inputs (_the I2C pins GPIO 2 / 3 among them_) and left them so. It parsed the mode with `atof` (_"0" divided by zero, any other number was taken as a mode_) and stored the carrier frequency as `float`, and the UI sent the Op05 mode only. The new binary sends the callsign (_`--callsign`_) in the Op05, Op1, Op2, Op4, Op8, Op16 or Op32 mode (_`--mode`: symbols of 128 ms to 8.192 s_) from an [encoder](./src/piopera/opera_encoder.h) that follows the coding of the Opera program by EA5HVK (_a callsign the code cannot carry is refused_), keys the carrier through `librpitx::iqdmasync` and keeps the functions of the other GPIO pins. A receiver decodes the signal in USB mode 1500 Hz below the transmit frequency, as before.

**Foxhunt ([`pifoxhunt`](./src/pifoxhunt/)) - rewritten.** Renamed from `foxhunt` to align with the project's naming convention. The original binary, which the UI never offered, sent no Morse code: it switched an unmodulated carrier between two frequencies every second and so transmitted all the time. It crashed when its frequency shift was left out, and on BCM2711 the second frequency could go out a whole step of the PLL multiplier away. The new binary sends the signal of the IARU rules for championships in amateur radio direction finding: the code of the finish beacon, continuously, or of one of the transmitters 1 - 5 in its minute of every 5 minutes of the system clock (_`--code`_), in Morse code at 8 - 15 WPM (_`--wpm`_), as a keyed carrier (_`--mode A1A`, the 3.5 MHz band_) or as a keyed carrier modulated by a 1000 Hz tone (_`--mode A2A`, the 144 MHz band, at a modulation depth of about 77 %_). Transmitters 1 - 5 take turns only when their clocks are synchronized. With a callsign (_`--callsign`_), it ends every minute in which it operates with `DE` and the callsign.

**FSQ ([`pifsq`](./src/pifsq/)) - rewritten.** The original binary, which the UI never offered, sent every message under the fixed callsign `F5OEO` at 2 baud, with its tones rounded down to the frequency step of the PLL, so on the UHF bands - on BCM2711 from 144 MHz on - a receiver read other characters. A message of more than 26 characters wrote past the end of its buffer, and a stopped process left the carrier on the air. The new binary sends a message in printable ASCII (_`--message`_) under your callsign (_`--callsign`_) in the FSQ 2, 3, 4.5 or 6 mode (_`--mode`_), as a directed message of the FSQCall protocol - for the station of a callsign or for all stations (_`--to`_) - or as an undirected one (_`--type`_), from an [encoder](./src/pifsq/fsq_encoder.h) that follows the sentences and the varicode of the FSQCall program and fldigi. A receiver decodes the signal in USB mode at the transmit frequency (_tones at 1350 - 1631 Hz, where both programs look for them by default_), and the tones keep their 8.79 Hz spacing on every band.

**OOK ([`piook`](./src/piook/)) - rewritten.** Renamed from `sendook` to align with the project's naming convention. The original binary, which the UI never offered, wrote past the end of a buffer when its message had a space (_the separator its help allows_), shortened the first pulse of every message, cut every duration down to a multiple of 10 us and paused longer between the repetitions than requested. It took GPU memory in proportion to the duration of the message without a limit, reported success when a mistyped repeat count had made it send nothing, and a stop signal did not end the message in progress. The new binary takes the keying sequence as a string of 1 and 0 with the duration of a symbol (_`--type symbols`, `--symbol-time`_) or as the durations of its pulses and gaps in microseconds, the way receivers and signal analyzers list them (_`--type timings`_). It sends the sequence the requested number of times with a pause between the repetitions (_`--repeat`, `--pause`_) as one transmission that the DMA engine times on a grid of 10 us, every edge at the step nearest to its place, and a stop signal ends it at once. A transmission of more than 16 384 pulses and gaps (_one longer than 163.83 ms counts for several_) is refused.

**IQ ([`pisendiq`](./src/pisendiq/)) - rewritten.** Replaces `sendiq` and `rpitx`, the two original binaries that transmitted IQ samples. Both kept the carrier on at full strength while they waited for their input, never sent the last samples of it (_83 - 167 ms at 48 kHz_) nor an input shorter than a quarter of their sample buffer, and rounded every frequency sample down to the frequency step of the PLL. `sendiq` took a sample rate above 200 kHz by dropping samples without a filter, stored the carrier frequency as `float` and ended its transmission on any signal, a resized terminal included; the other modes of `rpitx` (_RF, RFA, VFO_) did not do what its help stated. The new binary reads a stereo sound file in any format libsndfile supports (_I in the left, Q in the right channel_) or raw samples (_`--format`: unsigned 8-bit, signed 16-bit, 32-bit or 64-bit float, with `--sample-rate`_), from a file or stdin, and resamples an input above 160 kHz to that rate. Every sample is sent as the frequency deviation that carries its phase, the rounding to the frequency step of the PLL carried into the next sample, at the nearest of the eight drive strengths of the GPIO pads for its magnitude; a sample below 1/16 of full scale switches the carrier off, and `--gain` raises the level of a weak recording.

**DVB ([`pidvb`](./src/pidvb/)) - rewritten.** Replaces `dvbrf`, an optional binary of the original package that the UI never offered. It was written in 32-bit ARM assembly and so existed only on 32-bit systems, and it sent its signal on GPIO 12 through the PWM engine of `librpitx`, which generates carriers up to 90 MHz (_a higher one only as a harmonic_). It sent DVB-S2 at code rate 3/4 whatever was requested, repeated packets it had already sent at the end of a file and stopped with symbols still queued in the DMA ring. The new binary sends a transport stream from a file or stdin (`--ts` / `--stdin`) on GPIO 4 like the other ones, in DVB-S (_code rates 1/2 - 7/8_) or DVB-S2 (_QPSK with short frames, code rates 1/4 - 8/9_) at 10 000 - 250 000 symbols per second (`--mode`, `--fec`, `--symbol-rate`), from [encoders](./src/pidvb/dvbs_encoder.h) that follow EN 300 421 and EN 302 307-1. The carrier has a constant amplitude: every symbol is one [frequency sample](./src/pidvb/qpsk_modulator.h), and a fixed pre-emphasis of the phase steps keeps the interference between the symbols low. A delayed memory access disturbs the phase only when the delay exceeds a symbol, which a busy GPU causes at 125 000 symbols per second and not at 33 000. The stream needs the bit rate that the binary states when it starts; where the input is late, null packets take its place.

## How to contact me?
- E-mail: igor.nikolaevich.96@gmail.com
- Telegram: https://t.me/igrikxd
- LinkedIn: https://www.linkedin.com/in/igor-yatsevich/

[rpitx]: https://github.com/F5OEO/rpitx
[BTC-badge]: https://img.shields.io/badge/BTC-Make%20a%20donation-orange.svg?logo=bitcoin&style=for-the-badge
[PayPal-badge]: https://img.shields.io/badge/PayPal-Make%20a%20donation-blue.svg?logo=data:image/svg+xml;base64,PHN2ZyB2aWV3Qm94PSIwIDAgMjQgMjQiIHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8yMDAwL3N2ZyI+PHBhdGggZD0iTTE5LjcxNSA2LjEzM2MuMjQ5LTEuODY2IDAtMy4xMS0uOTk5LTQuMjY2QzE3LjYzNC42MjIgMTUuNzIxIDAgMTMuMzA3IDBINi4yMzVjLS40MTggMC0uOTE2LjQ0NC0xIC44ODlMMi4zMjMgMjAuNjIyYzAgLjM1Ni4yNS44LjY2NS44aDQuMzI4bC0uMjUgMS45NTZjLS4wODQuMzU1LjE2Ni42MjIuNDk4LjYyMmgzLjY2M2MuNDE3IDAgLjgzMi0uMjY3LjkxNS0uNzExdi0uMjY3bC43NDktNC42MjJ2LS4xNzhjLjA4My0uNDQ0LjUtLjguOTE1LS44aC41YzMuNTc4IDAgNi4zMjUtMS41MSA3LjE1Ni01Ljk1NS40MTgtMS44NjcuMjUyLTMuMzc4LS43NDctNC40NDUtLjI1LS4zNTUtLjY2Ni0uNjIyLTEtLjg4OSIgZmlsbD0iIzAwOWNkZSIvPjxwYXRoIGQ9Ik0xOS43MTUgNi4xMzNjLjI0OS0xLjg2NiAwLTMuMTEtLjk5OS00LjI2NkMxNy42MzQuNjIyIDE1LjcyMSAwIDEzLjMwNyAwSDYuMjM1Yy0uNDE4IDAtLjkxNi40NDQtMSAuODg5TDIuMzIzIDIwLjYyMmMwIC4zNTYuMjUuOC42NjUuOGg0LjMyOGwxLjE2NC03LjM3OC0uMDgzLjI2N2MuMDg0LS41MzMuNS0uODg5Ljk5OC0uODg5aDIuMDhjNC4wNzkgMCA3LjI0MS0xLjc3OCA4LjI0LTYuNzU1LS4wODMtLjI2NyAwLS4zNTYgMC0uNTM0IiBmaWxsPSIjMDEyMTY5Ii8+PHBhdGggZD0iTTkuNTYzIDYuMTMzYy4wODItLjI2Ni4yNS0uNTMzLjQ5OC0uNzEuMTY2IDAgLjI1LS4wOS40MTYtLjA5aDUuNDk0Yy42NjYgMCAxLjMzLjA5IDEuODMuMTc4LjE2NiAwIC4zMzMgMCAuNDk4LjA4OS4xNjguMDg5LjMzNC4wODkuNDE4LjE3OGguMjVjLjI0OC4wODkuNDk3LjI2Ni43NDguMzU1LjI0OC0xLjg2NiAwLTMuMTEtLjk5OS00LjM1NUMxNy43MTcuNTMzIDE1LjgwNCAwIDEzLjM5IDBINi4yMzVjLS40MTggMC0uOTE2LjM1Ni0xIC44ODlMMi4zMjMgMjAuNjIyYzAgLjM1Ni4yNS44LjY2NS44aDQuMzI4bDEuMTY0LTcuMzc4IDEuMDg0LTcuOTF6IiBmaWxsPSIjMDAzMDg3Ii8+PC9zdmc+&style=for-the-badge
[Revolut-badge]: https://img.shields.io/badge/Revolut-Make%20a%20donation-black.svg?logo=data:image/svg+xml;base64,PHN2ZyByb2xlPSJpbWciIHZpZXdCb3g9IjAgMCAyNCAyNCIgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzIwMDAvc3ZnIj48dGl0bGU+UmV2b2x1dDwvdGl0bGU+PHBhdGggZD0iTTIwLjkxMzMgNi45NTY2QzIwLjkxMzMgMy4xMjA4IDE3Ljc4OTggMCAxMy45NTAzIDBIMi40MjR2My44NjA1aDEwLjk3ODJjMS43Mzc2IDAgMy4xNzcgMS4zNjUxIDMuMjA4NyAzLjA0My4wMTYuODQtLjI5OTQgMS42MzMtLjg4NzggMi4yMzI0LS41ODg2LjU5OTgtMS4zNzUuOTMwMy0yLjIxNDQuOTMwM0g5LjIzMjJhLjI3NTYuMjc1NiAwIDAgMC0uMjc1NS4yNzUydjMuNDMxYzAgLjA1ODUuMDE4LjExNDIuMDUyLjE2MTJMMTYuMjY0NiAyNGg1LjMxMTRsLTcuMjcyNy0xMC4wOTRjMy42NjI1LS4xODM4IDYuNjEtMy4yNjEyIDYuNjEtNi45NDk0ek02Ljg5NDMgNS45MjI5SDIuNDI0VjI0aDQuNDcwNHoiLz48L3N2Zz4=&style=for-the-badge
[rpitx-ui-64-bit-build-badge]: https://img.shields.io/github/actions/workflow/status/IgrikXD/rpitx-ui/rpitx-ui-64-bit-build.yml?&longCache=true&style=for-the-badge&label=rpitx-ui%2064-bit%20build&logo=raspberry-pi
[rpitx-ui-32-bit-build-badge]: https://img.shields.io/github/actions/workflow/status/IgrikXD/rpitx-ui/rpitx-ui-32-bit-build.yml?&longCache=true&style=for-the-badge&label=rpitx-ui%2032-bit%20build&logo=raspberry-pi
