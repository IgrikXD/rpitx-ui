#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# UI script of the pisstv module: transmits a picture in an SSTV mode.

# shellcheck source=ui.sh
source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_SSTV_MODE="Martin-M1"

# Ask for the picture, the SSTV mode and the playback mode, and transmit: do_transmit
do_transmit() {
  local picture_file mode playback picture_size
  local picture="$UI_TEMPORARY_DIRECTORY/picture.ppm"
  local loop_option=()

  picture_file=$(ui_select_picture_file) || return
  mode=$(ui_menu "SSTV mode" "Select SSTV mode:" "$DEFAULT_SSTV_MODE" \
    "Martin-M1" "320x256 picture in 114 seconds" \
    "Martin-M2" "320x256 picture in 58 seconds" \
    "Scottie-S1" "320x256 picture in 110 seconds" \
    "Scottie-S2" "320x256 picture in 71 seconds" \
    "Robot-36" "320x240 picture in 36 seconds" \
    "Robot-72" "320x240 picture in 72 seconds" \
    "PD-90" "320x256 picture in 90 seconds" \
    "PD-120" "640x496 picture in 126 seconds" \
    "PD-180" "640x496 picture in 187 seconds") || return
  playback=$(ui_select_playback) || return
  if [ "$playback" = "loop" ]; then
    loop_option=(--loop)
  fi

  # Picture size of the SSTV mode
  case "$mode" in
    Robot-*) picture_size=320x240 ;;
    PD-120 | PD-180) picture_size=640x496 ;;
    *) picture_size=320x256 ;;
  esac
  # A binary PPM: the picture is scaled to fit the picture size and centred on a black background
  ui_prepare convert "$picture_file" -resize "$picture_size" -background black -gravity center \
    -extent "$picture_size" -depth 8 "ppm:$picture" || return

  ui_run_transmitter pisstv --image "$picture" --mode "${mode,,}" "${loop_option[@]}"
}

ui_module_main "SSTV" "Slow-Scan Television" do_transmit "$@"
