# image
Picture input of the transmitters: a streaming reader for binary PGM (_P5, grayscale_) and PPM (_P6, color_) images.

## Purpose
For the transmitters that send a picture. A PGM / PPM image is a short text header in front of the raw pixels, so the transmitters link no image-decoding library: a picture of any other format is converted first (_e.g. with ImageMagick or `ffmpeg`_).

## Features
- **Formats.** A PGM image gives one gray value per pixel, a PPM image red, green and blue; a transmitter reads the type it needs and refuses the other. 8-bit and 16-bit samples are accepted and delivered as 8-bit values, also where the header states another maximum value than 255.
- **File or stdin.** A picture is read row by row from a file or from stdin, so the picture of a camera or of a converter can be transmitted without a temporary file.
- **Image streams.** A stream may hold several images one behind the other (_as `ffmpeg -f image2pipe -vcodec pgm` writes them_); they are read one after another.
- **Loop.** A file is read again from its first image when a transmitter repeats it. Stdin cannot be rewound, so it is refused for a loop.
- **Diagnostics.** A header that is not the expected PGM or PPM header, a picture wider or higher than 65 535 pixels and a stream that ends inside a picture are reported with their cause.
