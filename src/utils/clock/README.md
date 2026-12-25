# clock
Clocks of a transmission: the setup of the carrier PLL of `librpitx`, its loop gains and the correction of the carrier and the sample rate for the crystal error of the board.

## Purpose
For every transmitter. Each of them sets its carrier up through this library, which refuses a carrier or a band that the hardware would transmit somewhere else before anything reaches the air. The transmitters whose tones are finer than the frequency step of the PLL use its error feedback as well.

## Features
- **Carriers without a PLL setting.** A carrier that has no PLL setting on the board is refused with the reason: the PLL would have to run below its 600 MHz minimum, or the carrier lies above the range of the board.
- **Integer steps of the PLL multiplier.** The DMA engines of `librpitx` change only the fraction of the PLL multiplier, so the part of a modulated band behind an integer step would be transmitted a whole step away. The PLL divider is chosen for the whole modulated band, and once more for that band where the divider chosen for the sample rate puts an integer step into it. A band that no divider keeps between two steps is refused.
- **PLL programming.** The clock generator is stopped while the PLL is programmed (_a running one ignores a new divider_), and a warning is printed when the PLL reports no lock.
- **Loop gains.** Every transmission runs the carrier PLL with the same loop gains (_integral 3, proportional 4_), whatever ran before it, and sets the gains it found again at its end.
- **Crystal error of the board.** The carrier and the sample rate are corrected for the [crystal error of the board](../../../README.md#crystal-error-of-the-board): the value of `--ppm`, or else the one stored in `/etc/rpitx-ui-crystal-ppm`. Without the file no correction is made; while it holds anything but such a value, a transmitter refuses to start without `--ppm`.
- **Frequencies finer than the PLL step.** The DMA engines round every frequency sample down to the frequency step of the PLL. The part of a sample that the PLL cannot express is carried into the next sample, so tones and shifts keep their spacing on every band.
