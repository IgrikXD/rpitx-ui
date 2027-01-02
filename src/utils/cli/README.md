# cli
Command line of the transmitters: helpers on top of [CLI11](https://github.com/CLIUtils/CLI11) that parse the options, check the values several transmitters share and write numbers for the console output.

## Purpose
For every transmitter. Each of them registers its own options and leaves the parsing, the shared checks and the form of the help and error output to this library, so every binary accepts and refuses the same input in the same way.

## Features
- **Help and errors.** `-h` / `--help` prints the options of the binary and ends with status 0. A wrong command line prints what is wrong and ends with status 1 before anything is transmitted; an error that the option parser finds itself (_an unknown or missing option, a value that its option refuses_) is followed by the help.
- **Numbers.** Numbers are read independently of the locale. A count or a rate is written in decimal digits only: a leading zero does not make it an octal number, and a hexadecimal one is refused.
- **Named values.** An option with a fixed list of values takes the name of one of them in either case of its letters. Any other text is refused with the list of the names. The help lists the values one per line and marks the default.
- **Frequency.** `--freq` takes a frequency in Hz in decimal or scientific notation (_`434000000`, `434e6`, `144.5e6`_). A value that is not a whole number of Hz is refused.
- **Crystal error.** `--ppm` takes the crystal error of the board as a number in decimal or scientific notation within `[-200, 200]` ppm, the same numbers that the stored crystal error may hold.
- **Input files.** An input given as a path has to be a regular file. A pipe or a device is read through `--stdin`, because only a read of stdin ends on a stop signal.
- **Console output.** A number is written in decimal notation without an exponent: the shortest text that reads back as the value, or a time in seconds rounded to the millisecond.
