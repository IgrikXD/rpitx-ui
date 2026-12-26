#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# UI script of the pisendiq module: records the IQ samples of an RTL-SDR receiver, transmits a recording, or
# transmits what the receiver receives.

# shellcheck source=ui.sh
source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Frequency in MHz and gain in dB of the receiver, 0 dB for its automatic gain
INPUT_FREQUENCY="434.0"
INPUT_GAIN="35"
# Sample rate of the receiver and of its recordings in samples per second
SAMPLE_RATE=250000
# Directory of the recordings and the pattern of their names
RECORDINGS_LOCATION=$HOME
RECORDING_PATTERN='^rpitx-ui-iq-record-[0-9]{8}-[0-9]{6}\.iq$'

# Ask for the frequency of the receiver: do_set_input_frequency
do_set_input_frequency() {
  local frequency

  frequency=$(ui_input_frequency "RTL-SDR receive frequency" \
    "Enter input frequency (in MHz). Current is $INPUT_FREQUENCY MHz" "$INPUT_FREQUENCY") || return
  INPUT_FREQUENCY=$frequency
}

# Ask for the gain of the receiver: do_set_input_gain
do_set_input_gain() {
  local gain

  gain=$(ui_input "RTL-SDR receive gain" "Enter input gain (in dB, 0 for automatic gain). Current is $INPUT_GAIN dB" \
    "$INPUT_GAIN") || return
  ui_check "$gain" '^[0-9]{1,2}(\.[0-9])?$' "Gain must be a number of dB below 100 with up to 1 decimal!" || return
  INPUT_GAIN=$gain
}

# Write what the receiver receives to the standard output: receive
receive() {
  rtl_sdr -s "$SAMPLE_RATE" -g "$INPUT_GAIN" -f "${INPUT_FREQUENCY}e6" - | buffer
}

# Record what the receiver receives into a new file until the user stops it: do_record
do_record() {
  local recording

  recording="$RECORDINGS_LOCATION/rpitx-ui-iq-record-$(date +%Y%m%d-%H%M%S).iq"
  ui_run_command "Record IQ on $INPUT_FREQUENCY MHz" "Recording" \
    rtl_sdr -s "$SAMPLE_RATE" -g "$INPUT_GAIN" -f "${INPUT_FREQUENCY}e6" "$recording"
  # A recording without a sample leaves no file
  if [ ! -s "$recording" ]; then
    rm -f "$recording"
  fi
}

# Ask for a recording and the playback mode, and transmit: do_play
do_play() {
  local recording playback
  local loop_option=()

  recording=$(ui_select_file "IQ recording (.iq)" "$RECORDINGS_LOCATION" "$RECORDING_PATTERN" last) || return
  playback=$(ui_select_playback) || return
  if [ "$playback" = "loop" ]; then
    loop_option=(--loop)
  fi

  ui_run_transmitter pisendiq --iq "$recording" "${loop_option[@]}" --format u8 --sample-rate "$SAMPLE_RATE"
}

# Transmit what the receiver receives: do_transponder
do_transponder() {
  ui_run_transmitter_with_input receive -- pisendiq --stdin --format u8 --sample-rate "$SAMPLE_RATE"
}

# Fill UI_MODULE_ROWS with the menu rows of the mode: set_rows
set_rows() {
  UI_MODULE_ROWS=(
    "Record" "Record spectrum on $INPUT_FREQUENCY MHz"
    "Play" "Replay spectrum"
    "Transponder" "Transmit $INPUT_FREQUENCY MHz on $RPITX_UI_FREQUENCY MHz"
    "Set input frequency" "Modify input frequency (actual $INPUT_FREQUENCY MHz)"
    "Set input gain" "Modify input gain (actual $INPUT_GAIN dB)"
  )
}

# Carry out the chosen menu entry of the mode: do_entry <entry>
do_entry() {
  case "$1" in
    "Record") do_record ;;
    "Play") do_play ;;
    "Transponder") do_transponder ;;
    "Set input frequency") do_set_input_frequency ;;
    "Set input gain") do_set_input_gain ;;
  esac
}

ui_module_menu "IQ" "IQ samples of an RTL-SDR receiver" set_rows do_entry "$@"
