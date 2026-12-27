#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pichirp module: transmits a carrier that sweeps a band.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Width of the swept band in Hz and the time of a sweep cycle in seconds
BANDWIDTH=100000
SWEEP_TIME=5

# Transmit the sweep: do_transmit
do_transmit() {
  ui_run_transmitter pichirp --bandwidth "$BANDWIDTH" --sweep-time "$SWEEP_TIME"
}

ui_module_main "Chirp" "Moving carrier" do_transmit "$@"
