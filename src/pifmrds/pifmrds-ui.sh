#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# UI script of the pifmrds module: transmits an audio file as wideband FM with RDS.

# shellcheck source=ui.sh
source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_RDS_PI="0x1234"
DEFAULT_RDS_PS="rpitx-ui"
DEFAULT_RDS_RT="rpitx-ui Broadcast WFM with RDS"
DEFAULT_RDS_PE="50"

# Printable ASCII that the default RDS code table shows as typed: all of it but [ ] ^ ` { } ~
RDS_TEXT_PATTERN='^[ -Z\_a-z|]*$'
RDS_TEXT_RULE="must contain only printable ASCII (0x20-0x7E) without [ ] ^ \` { } ~, which RDS receivers show as"
RDS_TEXT_RULE+=" other characters or may not show at all!"

# Ask for the audio file, the RDS data, the pre-emphasis and the playback mode, and transmit: do_transmit
do_transmit() {
  local audio_file pi ps rt pre_emphasis playback
  local loop_option=()

  audio_file=$(ui_select_audio_file) || return

  # PI code (Programme Identification): 1-4 hex digits, optional 0x prefix
  pi=$(ui_input "RDS Programme Identification (PI)" \
    "Enter RDS Programme Identification (1-4 hex digits, optional 0x prefix):" "$DEFAULT_RDS_PI") || return
  ui_check "$pi" '^(0[xX])?[0-9a-fA-F]{1,4}$' "PI must be 1-4 hex digits, optionally prefixed with 0x/0X!" || return

  # PS name (Programme Service): 1-8 characters
  ps=$(ui_input "RDS Programme Service (PS)" "Enter RDS Programme Service name (1-8 ASCII chars):" \
    "$DEFAULT_RDS_PS") || return
  ui_check "$ps" '.' "PS cannot be empty!" || return
  ui_check "$ps" "$RDS_TEXT_PATTERN" "PS $RDS_TEXT_RULE" || return
  ui_check "$ps" '^.{1,8}$' "PS must not exceed 8 characters!" || return

  # RT (RadioText): 1-64 characters
  rt=$(ui_input "RDS RadioText (RT)" "Enter RDS RadioText (1-64 ASCII chars):" "$DEFAULT_RDS_RT") || return
  ui_check "$rt" '.' "RT cannot be empty!" || return
  ui_check "$rt" "$RDS_TEXT_PATTERN" "RT $RDS_TEXT_RULE" || return
  ui_check "$rt" '^.{1,64}$' "RT must not exceed 64 characters!" || return

  pre_emphasis=$(ui_menu "FM pre-emphasis" "Select pre-emphasis time constant (microseconds):" "$DEFAULT_RDS_PE" \
    "50" "Europe, Brazil, most of Africa, Asia and Oceania" \
    "75" "Most of the Americas, Gambia, Philippines, South Korea, Taiwan") || return
  playback=$(ui_select_playback) || return
  if [ "$playback" = "loop" ]; then
    loop_option=(--loop)
  fi

  ui_run_transmitter pifmrds --audio "$audio_file" "${loop_option[@]}" \
    --rds-pi "$pi" --rds-ps "$ps" --rds-rt "$rt" --pre-emphasis "$pre_emphasis"
}

ui_module_main "WFM" "Wideband Frequency Modulation with RDS" do_transmit "$@"
