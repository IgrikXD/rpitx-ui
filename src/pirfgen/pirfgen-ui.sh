#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pirfgen module: transmits a wideband RF signal.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_RFGEN_MODE="Noise"
DEFAULT_RFGEN_BANDWIDTH=200000
DEFAULT_MULTITONE_TONES=8
# Sample rate of the generator in Hz
SAMPLE_RATE=500000

# Ask for the generator mode, the bandwidth and the tone count of the multitone mode, and transmit: do_transmit
do_transmit() {
  local mode bandwidth tones
  local tone_option=()

  mode=$(ui_menu "RF generator mode" "Select RF generator mode:" "$DEFAULT_RFGEN_MODE" \
    "Noise" "Uniform pseudo-random noise across the bandwidth" \
    "Sweep" "Fast sawtooth sweep across the bandwidth" \
    "Multitone" "Random fast-hopping across equidistant tones") || return

  bandwidth=$(ui_input "RF generator bandwidth" "Enter RF generator bandwidth (Hz, must be below $SAMPLE_RATE):" \
    "$DEFAULT_RFGEN_BANDWIDTH") || return
  ui_check_integer "$bandwidth" 1 "$((SAMPLE_RATE - 1))" \
    "Bandwidth must be a positive integer below $SAMPLE_RATE Hz!" || return

  # The tone count is asked for and passed only in the multitone mode
  if [ "$mode" = "Multitone" ]; then
    tones=$(ui_input "Multitone tone count" "Enter tone count:" "$DEFAULT_MULTITONE_TONES") || return
    ui_check_integer "$tones" 2 1024 "Tone count must be an integer in [2, 1024]!" || return
    tone_option=(--tone-count "$tones")
  fi

  ui_run_transmitter pirfgen --bandwidth "$bandwidth" --sample-rate "$SAMPLE_RATE" --mode "${mode,,}" \
    "${tone_option[@]}"
}

ui_module_main "RFgen" "Wideband RF generator" do_transmit "$@"
