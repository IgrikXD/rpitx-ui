#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pimorse module: transmits a message in Morse code.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_CW_MESSAGE="CQ CQ DE RPITX"
DEFAULT_CW_WPM=5

# Ask for the message and the speed, and transmit: do_transmit
do_transmit() {
  local message wpm

  message=$(ui_input_message "CW" "$DEFAULT_CW_MESSAGE") || return
  # Characters of the Morse code table only (letters are sent whatever their case)
  ui_check "$message" "^[[:alnum:] !\"'()+,./:;=?@-]*\$" \
    "Message must contain only characters of the Morse code table (Latin letters, digits, space and ! \" ' ( ) + , - . / : ; = ? @)!" || return
  wpm=$(ui_input "CW speed" "Enter CW speed (WPM):" "$DEFAULT_CW_WPM") || return
  ui_check "$wpm" '.' "Empty WPM value!" || return
  ui_check_integer "$wpm" 1 200 "WPM must be an integer in [1, 200]!" || return

  ui_run_transmitter pimorse --wpm "$wpm" --message "$message"
}

ui_module_main "CW" "Continuous Wave (Morse code)" do_transmit "$@"
