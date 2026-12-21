#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 28.04.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Invokes: pifmrds --freq <Hz> --audio <path> [--loop]
#                  [--rds-pi <hex>] [--rds-ps <text>] [--rds-rt <text>]
#                  [--pre-emphasis 50|75]
#   --audio        : any format libsndfile understands; mono/stereo input is
#                    resampled to the 228 kHz FM MPX rate internally.
#   --loop         : replay the audio file continuously when requested by the UI.
#   --rds-pi       : RDS PI, 1-4 hex digits, optional 0x prefix, 0x1234 by default
#   --rds-ps       : RDS PS, 1-8 ASCII chars, rpitx-ui by default
#   --rds-rt       : RDS RT, 1-64 ASCII chars, rpitx-ui Broadcast WFM with RDS by default
#   --pre-emphasis : FM pre-emphasis in us, 50 (default) | 75
FREQ="$1"
AUDIO="$2"
PLAYBACK="${3:-loop}"
PI="${4:-0x1234}"
PS="${5:-rpitx-ui}"
RT="${6:-rpitx-ui Broadcast WFM with RDS}"
PE="${7:-50}"

# Check if loop playback mode is requested
LOOP_FLAG=""
if [ "$PLAYBACK" = "loop" ]; then
  LOOP_FLAG="--loop"
fi

sudo pifmrds --freq "$FREQ" --audio "$AUDIO" $LOOP_FLAG \
  --rds-pi "$PI" --rds-ps "$PS" --rds-rt "$RT" --pre-emphasis "$PE"
