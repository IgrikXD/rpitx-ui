#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pirtty module: transmits a message as RTTY.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_RTTY_MESSAGE="HELLO WORLD FROM RPITX-UI"
DEFAULT_RTTY_MODE="RTTY-45"

# Ask for the message and the RTTY mode, and transmit: do_transmit
do_transmit() {
  local message mode

  message=$(ui_input_message "RTTY" "$DEFAULT_RTTY_MESSAGE") || return
  # Characters of the ITA2 alphabet only (letters are sent in upper case)
  ui_check "$message" "^[[:alnum:] !\"#\$&'(),./:;?-]*\$" \
    "Message must contain only characters of the ITA2 alphabet (Latin letters, digits, space and ! \" # \$ & ' ( ) , - . / : ; ?)!" || return
  mode=$(ui_menu "RTTY mode" "Select RTTY mode (170 Hz shift):" "$DEFAULT_RTTY_MODE" \
    "RTTY-45" "45.45 baud (60 WPM)" \
    "RTTY-50" "50 baud (66 WPM)" \
    "RTTY-75" "75 baud (100 WPM)") || return

  ui_run_transmitter pirtty --message "$message" --mode "${mode#RTTY-}"
}

ui_module_main "RTTY" "Radioteletype" do_transmit "$@"
