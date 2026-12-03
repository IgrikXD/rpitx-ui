#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 03.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Usage: testdvb.sh <freq_Hz> <video> [playback] [mode] [symbol_rate] [fec]
# Invokes: pidvb --freq <Hz> --stdin --mode <mode> --fec <code rate> --symbol-rate <symbols/s>
#   video         : any format ffmpeg decodes, converted to an H.264 / AAC transport stream of the bit rate that the
#                   mode, the symbol rate and the code rate leave for it.
#   playback      : loop (default) | once
#   --mode        : dvb-s (default) | dvb-s2
#   --symbol-rate : 125000 by default.
#   --fec         : 1/2 by default.
FREQ="$1"
VIDEO="$2"
PLAYBACK="${3:-loop}"
MODE="${4:-dvb-s}"
SYMBOL_RATE="${5:-125000}"
FEC="${6:-1/2}"

# Check if loop playback mode is requested
LOOP_FLAG=()
if [ "$PLAYBACK" = "loop" ]; then
  LOOP_FLAG=(-stream_loop -1)
fi

# Bit rate of the transport stream, rounded: QPSK carries two bits per symbol, the error correction takes its part
if [ "${MODE,,}" = "dvb-s2" ]; then
  # Data field of a short frame in bits, sent in 8190 symbols
  declare -A FRAME_BITS=(
    [1/4]=2992 [1/3]=5152 [2/5]=6232 [1/2]=6952 [3/5]=9472 [2/3]=10552 [3/4]=11632 [4/5]=12352 [5/6]=13072 [8/9]=14152
  )
  BIT_RATE=$(((SYMBOL_RATE * ${FRAME_BITS[$FEC]:-0} + 4095) / 8190))
else
  BIT_RATE=$(((SYMBOL_RATE * 2 * ${FEC%/*} * 188 + ${FEC#*/} * 102) / (${FEC#*/} * 204)))
fi

# Picture size, frame rate and sound that the bit rate allows; the rest of it is overhead of the transport stream
AUDIO_RATE=0
if [ "$BIT_RATE" -lt 35000 ]; then
  SIZE=160x120 FRAME_RATE=5 VIDEO_SHARE=45
elif [ "$BIT_RATE" -lt 45000 ]; then
  SIZE=160x120 FRAME_RATE=6 VIDEO_SHARE=30 AUDIO_RATE=8000
elif [ "$BIT_RATE" -lt 60000 ]; then
  SIZE=160x120 FRAME_RATE=6 VIDEO_SHARE=42 AUDIO_RATE=8000
elif [ "$BIT_RATE" -lt 100000 ]; then
  SIZE=224x168 FRAME_RATE=8 VIDEO_SHARE=55 AUDIO_RATE=12000
elif [ "$BIT_RATE" -lt 150000 ]; then
  SIZE=320x240 FRAME_RATE=12 VIDEO_SHARE=58 AUDIO_RATE=16000
else
  SIZE=320x240 FRAME_RATE=15 VIDEO_SHARE=62 AUDIO_RATE=24000
fi
VIDEO_RATE=$(((BIT_RATE - AUDIO_RATE) * VIDEO_SHARE / 100))
# AAC at one sample per bit, at most 16 kHz
AUDIO_FLAGS=(-an)
if [ "$AUDIO_RATE" -gt 0 ]; then
  AUDIO_FLAGS=(-map '0:a:0?' -c:a aac -b:a "$AUDIO_RATE" -ar $((AUDIO_RATE < 16000 ? AUDIO_RATE : 16000)) -ac 1)
fi

# A low bit rate: a slower preset, rarer key frames and tables save bits, and small sound packets keep the sound in time
PRESET=veryfast GOP_SIZE=$((FRAME_RATE * 2))
MUX_FLAGS=(-muxdelay 1 -pat_period 0.5 -pcr_period 80)
if [ "$BIT_RATE" -lt 100000 ]; then
  PRESET=medium GOP_SIZE=$((FRAME_RATE * 4))
  MUX_FLAGS=(-muxdelay 1.5 -pat_period 1 -pcr_period 100 -pes_payload_size 538)
fi

# The picture gets square pixels and keeps its aspect ratio on a black background
FRAME_FILTER="fps=${FRAME_RATE},scale=iw*sar:ih"
FRAME_FILTER+=",scale=${SIZE/x/:}:force_original_aspect_ratio=decrease:force_divisible_by=2"
FRAME_FILTER+=",pad=${SIZE/x/:}:(ow-iw)/2:(oh-ih)/2,setsar=1,format=yuv420p"

# A short lookahead starts the stream sooner, at the same quality
ffmpeg -hide_banner -loglevel error -nostdin "${LOOP_FLAG[@]}" -i "$VIDEO" \
  -map 0:v:0 -vf "$FRAME_FILTER" -c:v libx264 -preset "$PRESET" -rc-lookahead 10 -profile:v main \
  -b:v "$VIDEO_RATE" -maxrate "$VIDEO_RATE" -bufsize "$VIDEO_RATE" -g "$GOP_SIZE" -sc_threshold 0 \
  "${AUDIO_FLAGS[@]}" -metadata service_name=rpitx-ui \
  -f mpegts -muxrate "$BIT_RATE" "${MUX_FLAGS[@]}" -sdt_period 2 - \
  | sudo pidvb --freq "$FREQ" --stdin --mode "$MODE" --fec "$FEC" --symbol-rate "$SYMBOL_RATE"
