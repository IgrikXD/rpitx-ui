#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pift8 module: transmits an FT8 message once.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_FT8_TYPE="CQ"
DEFAULT_FT8_CALLSIGN="Q0CAL"
DEFAULT_FT8_GRID="JN06"
DEFAULT_FT8_MESSAGE="TNX 73 GL"
DEFAULT_FT8_SLOT="Even"

# Ask for the message type, the callsign and the grid locator of a CQ call or the free text, and the time slot, and
# transmit: do_transmit
do_transmit() {
  local type callsign grid message slot
  local words=()

  # Message type: a CQ call or free text
  type=$(ui_menu "FT8 message type" "Select FT8 message type:" "$DEFAULT_FT8_TYPE" \
    "CQ" "Call CQ with your callsign and grid locator" \
    "Text" "Free text of up to 13 characters") || return

  if [ "$type" = "CQ" ]; then
    # Standard callsign, the one a CQ with a grid locator carries
    callsign=$(ui_input "FT8 callsign" "Enter your callsign:" "$DEFAULT_FT8_CALLSIGN") || return
    ui_check "$callsign" '^([A-Za-z][A-Za-z0-9]?|[0-9][A-Za-z])[0-9][A-Za-z]{1,3}(/[PpRr])?$' \
      "Callsign must be one or two letters or digits (at least one letter), a digit and one to three letters, optionally followed by /P or /R!" || return

    # Grid locator: 4 characters of the Maidenhead system
    grid=$(ui_input "FT8 grid locator" "Enter your grid locator (4 characters):" "$DEFAULT_FT8_GRID") || return
    ui_check "$grid" '^[A-Ra-r]{2}[0-9]{2}$' "Grid locator must be two letters A-R and two digits!" || return
    message="CQ $callsign $grid"
  else
    message=$(ui_input_message "FT8" "$DEFAULT_FT8_MESSAGE") || return
    ui_check "$message" '^[A-Za-z0-9 +./?-]*$' "Message must contain only letters, digits, spaces and + - . / ?!" || return
    # pift8 sends the words separated by single spaces
    read -ra words <<< "$message"
    message="${words[*]}"
    ui_check "$message" '^.{1,13}$' "Message must have 1-13 characters!" || return
  fi

  # Time slot: the 15 s periods of every minute to transmit in
  slot=$(ui_menu "FT8 time slot" "Select FT8 time slot (15 s periods):" "$DEFAULT_FT8_SLOT" \
    "Even" "From 0 and 30 s of every minute" \
    "Odd" "From 15 and 45 s of every minute" \
    "Any" "Every period") || return

  ui_run_transmitter pift8 --message "$message" --slot "${slot,,}"
}

ui_module_main "FT8" "Weak-signal digital messages" do_transmit "$@"
