# morse
Morse code of the transmitters that key it: the code table, the conversion of text into on-off keying symbols and the length of a symbol at a given speed.

## Purpose
For every transmitter that sends Morse code, whether a message, a callsign or the identification of a beacon, so that all of them send the same characters with the same timing.

## Features
- **Characters.** The letters A - Z in either case, the digits 0 - 9, the word space and the punctuation of Recommendation ITU-R M.1677-1 with `!` and `;` in addition: 52 characters. A character without a code is reported to the transmitter and never sent as another one.
- **Keying symbols.** A dit is one symbol of carrier, a dah three; one symbol of silence follows each of them, three symbols of silence separate two characters and seven separate two words.
- **Speed.** The length of a symbol follows the reference word PARIS: at N words per minute a symbol lasts 1.2 / N seconds.
