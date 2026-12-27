#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pispectrumpaint module: paints a picture file or a snapshot of the camera onto the waterfall of a
# receiver.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_PICTURE_SOURCE="File"
# Width of the painted band in Hz
BANDWIDTH=100000
# Largest picture that is painted, in pixels
PICTURE_SIZE=320x256

# Print the camera tool that the installed Raspberry Pi OS release ships: find_camera_tool
find_camera_tool() {
  local camera_tool

  for camera_tool in rpicam-still libcamera-still raspistill; do
    if command -v "$camera_tool" > /dev/null 2>&1; then
      printf '%s\n' "$camera_tool"
      return 0
    fi
  done
  ui_error "No camera tool found (rpicam-still, libcamera-still or raspistill)!"
  return 1
}

# Ask for the source of the picture, the picture file and the playback mode, and transmit: do_transmit
do_transmit() {
  local picture_source picture_file loop_option camera_tool
  local picture="$UI_TEMPORARY_DIRECTORY/picture.pgm"

  picture_source=$(ui_menu "Picture source" "Select picture source:" "$DEFAULT_PICTURE_SOURCE" \
    "File" "Picture file (.jpg)" \
    "Camera" "Snapshot taken with the camera of the board") || return
  if [ "$picture_source" = "File" ]; then
    picture_file=$(ui_select_picture_file) || return
  else
    camera_tool=$(find_camera_tool) || return
    picture_file="$UI_TEMPORARY_DIRECTORY/snapshot.jpg"
  fi
  loop_option=$(ui_select_loop_option) || return

  if [ "$picture_source" = "Camera" ]; then
    ui_prepare "Taking the snapshot" "$camera_tool" -n -t 1 --width "${PICTURE_SIZE%x*}" \
      --height "${PICTURE_SIZE#*x}" -o "$picture_file" || return
  fi
  # A binary PGM: flipped for the waterfall, scaled down when larger, its contrast stretched for dark pictures
  ui_prepare "Preparing the picture" convert "$picture_file" -flip -resize "$PICTURE_SIZE>" -colorspace Gray \
    -contrast-stretch 0.2% -depth 8 "pgm:$picture" || return

  ui_run_transmitter pispectrumpaint --bandwidth "$BANDWIDTH" --image "$picture" ${loop_option:+"$loop_option"}
}

ui_module_main "Spectrum" "Spectrum painting" do_transmit "$@"
