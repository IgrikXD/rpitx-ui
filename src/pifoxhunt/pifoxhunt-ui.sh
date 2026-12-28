#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# UI script of the pifoxhunt module: transmits the code of a fox hunting transmitter (ARDF).

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_FOX_CODE="MO"
DEFAULT_FOX_MODE="A1A"
DEFAULT_FOX_WPM=8
DEFAULT_FOX_CALLSIGN=""

# Ask for the transmitter code, the emission mode, the keying speed and the callsign, and transmit: do_transmit
do_transmit() {
  local code mode wpm callsign
  local callsign_option=()

  # Transmitter of the classic ARDF competition: the code it sends and its operating period
  code=$(ui_menu "Foxhunt transmitter" "Select transmitter code:" "$DEFAULT_FOX_CODE" \
    "MO" "Finish beacon, continuously" \
    "MOE" "Transmitter 1, first minute of every 5 minutes" \
    "MOI" "Transmitter 2, second minute of every 5 minutes" \
    "MOS" "Transmitter 3, third minute of every 5 minutes" \
    "MOH" "Transmitter 4, fourth minute of every 5 minutes" \
    "MO5" "Transmitter 5, fifth minute of every 5 minutes") || return
  mode=$(ui_menu "Foxhunt emission mode" "Select emission mode:" "$DEFAULT_FOX_MODE" \
    "A1A" "Keyed carrier (3.5 MHz band)" \
    "A2A" "Keyed carrier modulated by a 1000 Hz tone (144 MHz band)") || return

  # Keying speed: the range of the IARU ARDF rules
  wpm=$(ui_input "Foxhunt keying speed" "Enter keying speed (WPM, 8-15):" "$DEFAULT_FOX_WPM") || return
  ui_check_integer "$wpm" 8 15 "WPM must be an integer in [8, 15]!" || return

  # Optional callsign: DE and the callsign end every minute of operation
  callsign=$(ui_input "Foxhunt callsign" "Enter callsign to identify the transmitter (empty for none):" \
    "$DEFAULT_FOX_CALLSIGN") || return
  ui_check "$callsign" '^[A-Za-z0-9/]{0,15}$' "Callsign must be 1-15 letters, digits or / (empty for none)!" || return
  if [ -n "$callsign" ]; then
    callsign_option=(--callsign "$callsign")
  fi

  # Transmitters 1 - 5 are silent for the other four minutes
  if [ "$code" != "MO" ]; then
    local UI_TRANSMISSION_TEXT="Transmitting in its minute of every 5 minutes"
  fi

  ui_run_transmitter pifoxhunt --code "$code" --mode "$mode" --wpm "$wpm" "${callsign_option[@]}"
}

ui_module_main "Foxhunt" "Fox hunting transmitter (ARDF)" do_transmit "$@"
