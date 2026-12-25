# audio
Audio input of the transmitters: sound files and streams are decoded with [libsndfile](https://github.com/libsndfile/libsndfile) and converted to the sample rate and the channels of the modulator with [libsoxr](https://github.com/chirlu/soxr/).

## Purpose
For every transmitter that takes sampled input, the audio of a voice or broadcast mode as well as IQ samples. The transmitter states the sample rate and the channels it needs and receives blocks of samples in that form, whatever the input holds.

## Features
- **Input formats.** Mono or stereo audio in any format libsndfile reads (_WAV, AIFF, CAF, FLAC, MP3 and others_), at any sample rate within the range the transmitter accepts. Raw samples without a header (_unsigned 8-bit, signed 16-bit, 32-bit or 64-bit float_) are read once their format is stated.
- **File or stdin.** The input is a file or stdin, so a transmitter can be driven from a live capture or an external DSP chain without temporary files. A WAV stream of PCM, float, mu-law or A-law samples whose header states no length (_as `ffmpeg` writes it to a pipe_) is read to its end.
- **Channels and sample rate.** Stereo audio is downmixed to mono for a transmitter that sends one channel and kept for one that sends both; every channel is resampled to the rate of the modulator.
- **Loop.** A file is repeated sample for sample, without a gap between its end and its start. An input that cannot be rewound (_stdin, a pipe_) is refused for a loop before the transmission starts.
- **End of the input.** At the end of an input that is not repeated, the samples still inside the rate converter are sent as well. Data that the decoder cannot read ends the audio in front of it, with a warning. An MP3 file is read to the end of its first stream: what follows it (_a stream of another sample rate or channel count, a file appended to one whose header states its length_) is not sent.
