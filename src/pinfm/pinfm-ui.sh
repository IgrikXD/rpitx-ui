#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pinfm module: transmits an audio file as narrowband FM.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_NFM_MODE="Wide"

# Ask for the audio file, the deviation mode and the playback mode, and transmit: do_transmit
do_transmit() {
  local audio_file mode loop_option

  audio_file=$(ui_select_audio_file) || return
  mode=$(ui_menu "NFM deviation mode" "Select NFM deviation mode:" "$DEFAULT_NFM_MODE" \
    "Wide" "+-5 kHz deviation for 25 kHz channels (amateur VHF/UHF)" \
    "Narrow" "+-2.5 kHz deviation for 12.5 kHz channels (PMR/DMR)") || return
  loop_option=$(ui_select_loop_option) || return

  ui_run_transmitter pinfm --audio "$audio_file" ${loop_option:+"$loop_option"} --mode "${mode,,}"
}

ui_module_main "NFM" "Narrowband Frequency Modulation" do_transmit "$@"
