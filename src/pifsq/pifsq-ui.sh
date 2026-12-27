#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pifsq module: transmits a message as FSQ.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_FSQ_CALLSIGN="q0cal"
DEFAULT_FSQ_TYPE="Directed"
DEFAULT_FSQ_DESTINATION="allcall"
DEFAULT_FSQ_MESSAGE="hello world from rpitx-ui"
DEFAULT_FSQ_MODE="FSQ-2"

# Ask for the callsign, the message type, the destination of a directed message, the message and the FSQ mode, and
# transmit: do_transmit
do_transmit() {
  local callsign type destination message mode
  local destination_option=()

  # Callsign of the sender, sent as it is written
  callsign=$(ui_input "FSQ callsign" "Enter your callsign (FSQ stations write theirs in lower case):" \
    "$DEFAULT_FSQ_CALLSIGN") || return
  ui_check "$callsign" '^[A-Za-z0-9/]{1,19}$' "Callsign must be 1-19 letters, digits or /!" || return

  type=$(ui_menu "FSQ message type" "Select FSQ message type:" "$DEFAULT_FSQ_TYPE" \
    "Directed" "Message for a station or for all stations (FSQCall)" \
    "Undirected" "Message for stations with FSQCall off (FSQ chat)") || return

  # Destination of a directed message: a callsign as its station writes it, or allcall
  if [ "$type" = "Directed" ]; then
    destination=$(ui_input "FSQ destination" "Enter callsign of the destination (allcall for all stations):" \
      "$DEFAULT_FSQ_DESTINATION") || return
    ui_check "$destination" '^[A-Za-z0-9/]{1,19}$' "Destination must be 1-19 letters, digits or /!" || return
    destination_option=(--to "$destination")
  fi

  message=$(ui_input_message "FSQ" "$DEFAULT_FSQ_MESSAGE") || return
  ui_check "$message" '^[ -~]*$' "Message must contain only printable ASCII (0x20-0x7E)!" || return

  # FSQ mode: the nominal baud rate
  mode=$(ui_menu "FSQ mode" "Select FSQ mode:" "$DEFAULT_FSQ_MODE" \
    "FSQ-2" "2 baud (about 20 WPM)" \
    "FSQ-3" "3 baud (about 30 WPM)" \
    "FSQ-4.5" "4.5 baud (about 40 WPM)" \
    "FSQ-6" "6 baud (about 60 WPM)") || return

  ui_run_transmitter pifsq --callsign "$callsign" --message "$message" --mode "${mode#FSQ-}" --type "${type,,}" \
    "${destination_option[@]}"
}

ui_module_main "FSQ" "Fast Simple QSO" do_transmit "$@"
