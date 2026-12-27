#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pissb module: transmits an audio file as SSB.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_SSB_SIDEBAND="USB"

# Ask for the audio file, the sideband and the playback mode, and transmit: do_transmit
do_transmit() {
  local audio_file sideband loop_option

  audio_file=$(ui_select_audio_file) || return
  sideband=$(ui_menu "SSB sideband" "Select SSB sideband:" "$DEFAULT_SSB_SIDEBAND" \
    "USB" "Upper Side Band modulation" \
    "LSB" "Lower Side Band modulation") || return
  loop_option=$(ui_select_loop_option) || return

  ui_run_transmitter pissb --audio "$audio_file" ${loop_option:+"$loop_option"} --sideband "${sideband,,}"
}

ui_module_main "SSB" "Single Sideband modulation" do_transmit "$@"
