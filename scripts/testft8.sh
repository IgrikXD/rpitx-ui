#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Usage: testft8.sh <freq_Hz> <message> [playback] [slot]
# Invokes: pift8 --freq <Hz> --message <text> [--loop] --slot <slot>
#   --message : a message receivers would not print as written is refused.
#   --loop    : send the message in every period of the slot when requested by the UI.
#   --slot    : even (default) | odd | any - the 15 s periods of every minute to transmit in.
FREQ="$1"
MESSAGE="$2"
PLAYBACK="${3:-loop}"
SLOT="${4:-even}"

# Check if loop playback mode is requested
LOOP_FLAG=""
if [ "$PLAYBACK" = "loop" ]; then
  LOOP_FLAG="--loop"
fi

sudo pift8 --freq "$FREQ" --message "$MESSAGE" $LOOP_FLAG --slot "$SLOT"
