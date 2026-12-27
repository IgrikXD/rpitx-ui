#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pipocsag module: transmits a POCSAG pager call.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_POCSAG_ADDRESS="1234567"
DEFAULT_POCSAG_MESSAGE="Hello world from rpitx-ui"
DEFAULT_POCSAG_NUMERIC_MESSAGE="0123456789"
DEFAULT_POCSAG_TYPE="Alphanumeric"
DEFAULT_POCSAG_MODE="POCSAG-512"

# Ask for the pager address, the message type, the message, the function and the POCSAG mode, and transmit:
# do_transmit
do_transmit() {
  local address type message pocsag_function mode
  local default_function="A"
  local message_option=()

  # Pager address: decimal, without the addresses of the idle and of the synchronization codeword
  address=$(ui_input "POCSAG pager address" "Enter pager address (RIC, 0-2097151):" "$DEFAULT_POCSAG_ADDRESS") || return
  ui_check_integer "$address" 0 2097151 "Address must be an integer in [0, 2097151]!" || return
  if [ "$address" -ge 2007664 ] && [ "$address" -le 2007671 ]; then
    ui_error "Addresses 2007664-2007671 belong to the idle codeword!"
    return 1
  elif [ "$address" -ge 2045056 ] && [ "$address" -le 2045063 ]; then
    ui_error "Addresses 2045056-2045063 belong to the synchronization codeword!"
    return 1
  fi

  type=$(ui_menu "POCSAG message type" "Select POCSAG message type:" "$DEFAULT_POCSAG_TYPE" \
    "Alphanumeric" "Text in 7-bit ASCII" \
    "Numeric" "Digits, space, U, - and brackets" \
    "Tone-only" "Call without a message") || return

  # Message of the selected type; the standard assigns function A to numeric and D to alphanumeric messages
  if [ "$type" = "Numeric" ]; then
    message=$(ui_input_message "POCSAG" "$DEFAULT_POCSAG_NUMERIC_MESSAGE") || return
    ui_check "$message" '^[][0-9U ()-]*$' \
      "Numeric message must contain only digits, spaces, U, - and brackets!" || return
    message_option=(--message "$message")
  elif [ "$type" = "Alphanumeric" ]; then
    default_function="D"
    message=$(ui_input_message "POCSAG" "$DEFAULT_POCSAG_MESSAGE") || return
    ui_check "$message" '^[ -~]*$' "Alphanumeric message must contain only printable ASCII (0x20-0x7E)!" || return
    message_option=(--message "$message")
  fi

  # Function: one of the four addresses of the pager
  pocsag_function=$(ui_menu "POCSAG function" "Select POCSAG function (address A-D of the pager):" "$default_function" \
    "A" "Function bits 00 (numeric messages by the standard)" \
    "B" "Function bits 01" \
    "C" "Function bits 10" \
    "D" "Function bits 11 (alphanumeric messages by the standard)") || return

  # POCSAG mode: the bit rate
  mode=$(ui_menu "POCSAG mode" "Select POCSAG mode:" "$DEFAULT_POCSAG_MODE" \
    "POCSAG-512" "512 bit/s" \
    "POCSAG-1200" "1200 bit/s" \
    "POCSAG-2400" "2400 bit/s") || return

  ui_run_transmitter pipocsag --address "$address" --type "${type,,}" --mode "${mode#POCSAG-}" \
    "${message_option[@]}" --function "${pocsag_function,,}"
}

ui_module_main "Pocsag" "Pager message" do_transmit "$@"
