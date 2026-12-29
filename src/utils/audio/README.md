# audio
Audio input of the transmitters: sound files and streams are decoded with [libsndfile](https://github.com/libsndfile/libsndfile) and resampled to the sample rate of the modulator with [libsoxr](https://github.com/chirlu/soxr/).

## Purpose
For every transmitter that takes sampled input, the audio of a voice or broadcast mode as well as IQ samples. The transmitter states the sample rate it needs and whether it takes one channel or the channels of the input, and receives blocks of samples in that form.

## Features
- **Input formats.** Mono or stereo audio in any format libsndfile reads (_WAV, AIFF, CAF, FLAC, MP3 and others_), at any sample rate within the range the transmitter accepts. Raw little-endian samples without a header (_unsigned 8-bit, signed 16-bit, 32-bit or 64-bit float_) are read for a transmitter that has an option to state their format.
- **File or stdin.** The input is a file or stdin, so a transmitter can be driven from a live capture or an external DSP chain without temporary files. A WAV stream of PCM, float, mu-law or A-law samples whose header states no length (_as `ffmpeg` writes it to a pipe_) is read to its end. CAF, RF64, FLAC with an ID3v2 tag, MP3 with a large one (_e.g. with a cover picture_) and a few rare formats are read correctly from a file only.
- **Channels and sample rate.** Stereo audio is downmixed to mono for a transmitter that sends one channel and kept for one that sends both; every channel is resampled to the rate of the modulator.
- **First samples.** A transmission starts once the input has delivered its first samples: nothing is transmitted while a stream on stdin has delivered none, and an input from which no sample can be read (_a sound file that holds none, a stream that ends behind its header, data the decoder cannot read from the start_) is refused before the transmission starts.
- **Loop.** A file is repeated sample for sample, without a gap between its end and its start. An input that cannot be rewound (_stdin, a pipe_) is refused for a loop before the transmission starts.
- **End of the input.** At the end of an input that is not repeated, the samples still inside the rate converter are sent as well. When the decoder meets data it cannot read, the audio before that data is sent and a warning is printed; on a read error of the system the transmission ends with an error. An MP3 file is read to the end of its first stream: what follows it (_a stream of another sample rate or channel count, a file appended to one whose header states its length_) is not sent.
