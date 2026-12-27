#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the piook module: transmits a keying sequence of the carrier (OOK).

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_OOK_TYPE="Symbols"
DEFAULT_OOK_SYMBOLS="1010101001010101"
DEFAULT_OOK_SYMBOL_TIME=500
DEFAULT_OOK_TIMINGS="500 -500 500 -500 500 -500 500 -1000 500 -500 500 -500 500 -500 500"
DEFAULT_OOK_REPEAT=1
DEFAULT_OOK_PAUSE=0

# A duration in microseconds: at least 10 and below 10000000
DURATION='0*[1-9][0-9]{1,6}(\.[0-9]+)?'

# Ask for the message type, the keying sequence, the symbol time of a message of symbols, the repeat count and the
# pause, and transmit: do_transmit
do_transmit() {
  local type message symbol_time repeat pause
  local symbol_time_option=()

  # Message type: the notation of the keying sequence
  type=$(ui_menu "OOK message type" "Select OOK message type:" "$DEFAULT_OOK_TYPE" \
    "Symbols" "1 and 0: carrier on / off for a symbol time each" \
    "Timings" "Durations of the pulses and gaps in microseconds") || return

  # Keying sequence in the notation of the type; only a message of symbols has a symbol time
  if [ "$type" = "Symbols" ]; then
    message=$(ui_input_message "OOK" "$DEFAULT_OOK_SYMBOLS") || return
    ui_check "$message" '^[01 ]*1[01 ]*$' "Message must contain only 1, 0 and spaces, with at least one 1!" || return

    symbol_time=$(ui_input "OOK symbol time" "Enter symbol time (microseconds, at least 10):" \
      "$DEFAULT_OOK_SYMBOL_TIME") || return
    ui_check "$symbol_time" "^$DURATION\$" \
      "Symbol time must be a number of at least 10 and below 10000000 microseconds!" || return
    symbol_time_option=(--symbol-time "$symbol_time")
  else
    message=$(ui_input_message "OOK" "$DEFAULT_OOK_TIMINGS") || return
    ui_check "$message" "^[ ,]*-?$DURATION([ ,]+-?$DURATION)*[ ,]*\$" \
      "Message must contain only durations of at least 10 and below 10000000 microseconds, separated by spaces or commas (negative for a gap)!" || return
    ui_check "$message" '(^|[ ,])[0-9]' "Message must contain at least one pulse (a positive duration)!" || return
  fi

  repeat=$(ui_input "OOK repeat count" "Enter number of times the sequence is sent (1-100):" \
    "$DEFAULT_OOK_REPEAT") || return
  ui_check_integer "$repeat" 1 100 "Repeat count must be an integer in [1, 100]!" || return

  pause=$(ui_input "OOK pause" "Enter pause between the repetitions (microseconds, 0 or at least 10):" \
    "$DEFAULT_OOK_PAUSE") || return
  ui_check "$pause" "^(0+(\.0+)?|$DURATION)\$" \
    "Pause must be 0 or a number of at least 10 and below 10000000 microseconds!" || return

  ui_run_transmitter piook --message "$message" --type "${type,,}" "${symbol_time_option[@]}" \
    --repeat "$repeat" --pause "$pause"
}

ui_module_main "OOK" "On-Off Keying" do_transmit "$@"
