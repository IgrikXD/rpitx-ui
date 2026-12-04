#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Usage: testft8.sh <freq_Hz> <message> [slot]
# Invokes: pift8 --freq <Hz> --message <text> --slot <slot> --loop
#   --message : a message receivers would not print as written is refused.
#   --slot    : even (default) | odd | any - the 15 s periods of every minute to transmit in.
#   --loop    : the message is sent in every period of the slot until the UI stops pift8.
FREQ="$1"
MESSAGE="$2"
SLOT="${3:-even}"

sudo pift8 --freq "$FREQ" --message "$MESSAGE" --slot "$SLOT" --loop
