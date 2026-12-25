# clock
Clocks of a transmission: the setup of the carrier PLL of `librpitx`, its loop gains and the correction of the carrier and the sample rate for the crystal error of the board.

## Purpose
For every transmitter. Each of them sets its carrier up through this library, which refuses a carrier or a band that the hardware would transmit somewhere else before anything reaches the air. The transmitters that need frequencies finer than the frequency step of the PLL use its error feedback as well.

## Features
- **Carriers without a PLL setting.** A carrier that has no PLL setting on the board is refused: one so low that the PLL would have to run below its 600 MHz minimum, and one above the range of the board.
- **Integer steps of the PLL multiplier.** The DMA engines of `librpitx` change only the fraction of the PLL multiplier, so the part of a modulated band behind an integer step would be transmitted a whole step away. A transmitter that programs the carrier PLL itself has the PLL divider chosen for its whole modulated band; one that modulates a band to both sides of the carrier of a DMA engine has the divider chosen again for that band where the divider of the engine puts an integer step into it. A band that no divider keeps between two steps is refused, and so is a carrier at which the tones of a transmitter with the error feedback would cross a step. The steps lie the closer together the lower the carrier frequency is: a band as wide as a tenth of the carrier frequency never fits between two of them.
- **PLL programming.** Where the library programs the PLL, it stops the clock generator for it (_a running one ignores a new divider_) and prints a warning when the PLL reports no lock.
- **Loop gains.** Every transmission runs the carrier PLL with the same loop gains (_integral 3, proportional 4_), whatever ran before it, and sets the gains it found again at its end.
- **Crystal error of the board.** The carrier and the sample rate are corrected for the [crystal error of the board](../../../README.md#crystal-error-of-the-board): the value of `--ppm`, or else the one stored in `/etc/rpitx-ui-crystal-ppm`. Without the file no correction is made; while it holds anything but such a value, a transmitter refuses to start without `--ppm`.
- **Frequencies finer than the PLL step.** The DMA engines round every frequency sample down to the frequency step of the PLL. With the error feedback, the part of a sample that the PLL cannot express is carried into the next sample, so tones and shifts keep their spacing on every band.
