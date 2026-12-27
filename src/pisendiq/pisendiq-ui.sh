#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pisendiq module: records the IQ samples of an RTL-SDR receiver, transmits a recording, or
# retransmits what the receiver receives.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Frequency of the receiver in MHz and its gain: a gain of its tuner in dB, or "AGC" for the automatic gain control
# of the tuner, which rtl_sdr takes as 0 dB
RECEIVER_FREQUENCY=434.0
RECEIVER_GAIN=28.0
# File that keeps both until the main menu that started the UI script ends; empty for a UI script started on its own
RECEIVER_SETTINGS_FILE=${RPITX_UI_SESSION_DIRECTORY:+$RPITX_UI_SESSION_DIRECTORY/pisendiq-ui}
if [ -r "$RECEIVER_SETTINGS_FILE" ]; then
  read -r RECEIVER_FREQUENCY RECEIVER_GAIN < "$RECEIVER_SETTINGS_FILE"
fi
# Sample rate of the receiver and of its recordings in samples per second
SAMPLE_RATE=250000
# Smallest distance of the receiver frequency from the output frequency of a transponder in MHz, the width of the
# received band: a receiver that hears the transmission of its own board retransmits it again and again
TRANSPONDER_DISTANCE=0.25
# Time that a test of the receiver gets, in seconds: the one that names the gains of a tuner goes on for some tuners
RECEIVER_TEST_TIME=5
# Directory of the recordings and the pattern of their names
RECORDINGS_LOCATION=$HOME
RECORDING_PATTERN='^rpitx-ui-iq-record-[0-9]{8}-[0-9]{6}\.iq$'

# Keep the settings of the receiver for the main menu: keep_receiver_settings
keep_receiver_settings() {
  if [ -n "$RECEIVER_SETTINGS_FILE" ]; then
    echo "$RECEIVER_FREQUENCY $RECEIVER_GAIN" > "$RECEIVER_SETTINGS_FILE"
  fi
}

# Ask for the frequency of the receiver: do_set_receiver_frequency
do_set_receiver_frequency() {
  local frequency

  frequency=$(ui_input_frequency "RTL-SDR receiver frequency" \
    "Enter receiver frequency (in MHz). Current is $RECEIVER_FREQUENCY MHz" "$RECEIVER_FREQUENCY") || return
  RECEIVER_FREQUENCY=$frequency
  keep_receiver_settings
}

# Ask for the gain of the receiver, one of the gains that the connected receiver has: do_set_receiver_gain
do_set_receiver_gain() {
  local rows=("AGC" "Automatic gain control of the tuner")
  local report gains gain

  # A test of the receiver names the gains of its tuner
  report=$(timeout "$RECEIVER_TEST_TIME" rtl_test -t 2>&1)
  if ! gains=$(LC_ALL=C grep '^Supported gain values' <<< "$report"); then
    ui_error "$report"
    return
  fi
  # The gains stand behind the colon of the line
  for gain in ${gains#*: }; do
    # A gain of 0 dB cannot be asked for: it stands for the automatic gain control
    if [ "$gain" != "0.0" ]; then
      rows+=("$gain" "dB")
    fi
  done
  gain=$(ui_menu "RTL-SDR receiver gain" "Select receiver gain:" "$RECEIVER_GAIN" "${rows[@]}") || return
  RECEIVER_GAIN=$gain
  keep_receiver_settings
}

# Check in a short run of the receiver that it takes its settings, and show its report otherwise; RECEIVER_OPTIONS
# gets the options of rtl_sdr for the settings: check_receiver
check_receiver() {
  local report

  RECEIVER_OPTIONS=(-s "$SAMPLE_RATE" -g "${RECEIVER_GAIN/AGC/0}" -f "${RECEIVER_FREQUENCY}e6")
  # One block of 16384 bytes ends the run right after the set-up of the receiver
  if ! report=$(timeout "$RECEIVER_TEST_TIME" rtl_sdr "${RECEIVER_OPTIONS[@]}" -b 16384 -n 1 /dev/null 2>&1) \
    || LC_ALL=C grep -q '^WARNING' <<< "$report"; then
    ui_error "$report"
    return 1
  fi
}

# Write what the receiver receives to the standard output: receive
receive() {
  rtl_sdr "${RECEIVER_OPTIONS[@]}" - | buffer
}

# Record what the receiver receives into a new file until the user stops it: do_record
do_record() {
  local recording

  check_receiver || return
  recording="$RECORDINGS_LOCATION/rpitx-ui-iq-record-$(date +%Y%m%d-%H%M%S).iq"
  ui_run_command "Record IQ on $RECEIVER_FREQUENCY MHz" "Recording" rtl_sdr "${RECEIVER_OPTIONS[@]}" "$recording"
  # A recording without a sample leaves no file
  if [ ! -s "$recording" ]; then
    rm -f "$recording"
  fi
}

# Ask for a recording and the playback mode, and transmit: do_play
do_play() {
  local recording loop_option

  recording=$(ui_select_file "IQ (.iq)" "$RECORDINGS_LOCATION" "$RECORDING_PATTERN" last) || return
  loop_option=$(ui_select_loop_option) || return

  ui_run_transmitter pisendiq --iq "$recording" ${loop_option:+"$loop_option"} --format u8 --sample-rate "$SAMPLE_RATE"
}

# Retransmit what the receiver receives: do_transponder
do_transponder() {
  # The frequencies in MHz with decimals are compared in whole Hz
  if LC_ALL=C awk -v receiver="$RECEIVER_FREQUENCY" -v output="$RPITX_UI_FREQUENCY" \
    -v distance="$TRANSPONDER_DISTANCE" 'BEGIN {
      hz = int(receiver * 1e6 + 0.5) - int(output * 1e6 + 0.5)
      limit = int(distance * 1e6 + 0.5)
      exit !(hz < limit && -hz < limit)
    }'; then
    ui_error "Receiver frequency must differ from the output frequency by at least $TRANSPONDER_DISTANCE MHz!"
    return
  fi
  check_receiver || return
  ui_run_transmitter_with_input receive -- pisendiq --stdin --format u8 --sample-rate "$SAMPLE_RATE"
}

# Fill UI_MODULE_ROWS with the menu rows of the mode: set_rows
set_rows() {
  local gain=$RECEIVER_GAIN

  if [ "$gain" != "AGC" ]; then
    gain+=" dB"
  fi
  UI_MODULE_ROWS=(
    "Record" "Record spectrum on $RECEIVER_FREQUENCY MHz"
    "Play" "Replay spectrum"
    "Transponder" "Retransmit $RECEIVER_FREQUENCY MHz on $RPITX_UI_FREQUENCY MHz"
    "Set receiver frequency" "Modify receiver frequency (actual $RECEIVER_FREQUENCY MHz)"
    "Set receiver gain" "Modify receiver gain (actual $gain)"
  )
}

# Carry out the chosen menu entry of the mode: do_entry <entry>
do_entry() {
  case "$1" in
    "Record") do_record ;;
    "Play") do_play ;;
    "Transponder") do_transponder ;;
    "Set receiver frequency") do_set_receiver_frequency ;;
    "Set receiver gain") do_set_receiver_gain ;;
  esac
}

ui_module_menu "IQ" "IQ samples of an RTL-SDR receiver" set_rows do_entry "$@"
