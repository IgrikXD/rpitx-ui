#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# UI script of the pitune module: transmits an unmodulated carrier.

# shellcheck source=ui.sh
source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Transmit the carrier: do_transmit
do_transmit() {
  ui_run_transmitter pitune
}

ui_module_main "Tune" "Unmodulated carrier" do_transmit "$@"
