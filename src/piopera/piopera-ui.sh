#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the piopera module: transmits a callsign as an Opera beacon.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_OPERA_CALLSIGN="Q0CAL"
DEFAULT_OPERA_MODE="Op05"

# Ask for the callsign and the Opera mode, and transmit: do_transmit
do_transmit() {
  local callsign mode

  callsign=$(ui_input "Enter callsign to transmit" "Type callsign:" "$DEFAULT_OPERA_CALLSIGN") || return
  ui_check "$callsign" '.' "Empty callsign!" || return
  ui_check "$callsign" '^[A-Za-z0-9]{1,2}[0-9][A-Za-z]{1,3}$' \
    "Callsign must be one or two letters or digits, a digit and one to three letters!" || return
  mode=$(ui_menu "Opera mode" "Select Opera mode:" "$DEFAULT_OPERA_MODE" \
    "Op05" "Callsign in 31 seconds" \
    "Op1" "Callsign in 61 seconds" \
    "Op2" "Callsign in 2 minutes" \
    "Op4" "Callsign in 4 minutes" \
    "Op8" "Callsign in 8 minutes" \
    "Op16" "Callsign in 16 minutes" \
    "Op32" "Callsign in 33 minutes") || return

  ui_run_transmitter piopera --callsign "$callsign" --mode "${mode,,}"
}

ui_module_main "Opera" "Weak-signal ASK beacon" do_transmit "$@"
