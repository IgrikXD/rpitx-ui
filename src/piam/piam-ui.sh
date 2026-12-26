#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# UI script of the piam module: transmits an audio file as AM.

# shellcheck source=ui.sh
source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Ask for the audio file and the playback mode, and transmit: do_transmit
do_transmit() {
  local audio_file playback
  local loop_option=()

  audio_file=$(ui_select_audio_file) || return
  playback=$(ui_select_playback) || return
  if [ "$playback" = "loop" ]; then
    loop_option=(--loop)
  fi

  ui_run_transmitter piam --audio "$audio_file" "${loop_option[@]}"
}

ui_module_main "AM" "Amplitude Modulation" do_transmit "$@"
