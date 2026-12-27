#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# Main menu of rpitx-ui: the groups of the modes, the shared settings, and the start of the UI script of a mode.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

# Modes of the main menu in the order of its menus, one record each: group, mode, description, UI script of the
# module; the records of a group stand together, a mode without a group is an entry of the main menu itself
MODES=(
  "Analog modes" "AM" "Amplitude Modulation" "piam-ui"
  "Analog modes" "NFM" "Narrowband Frequency Modulation" "pinfm-ui"
  "Analog modes" "Spectrum" "Spectrum painting" "pispectrumpaint-ui"
  "Analog modes" "SSB" "Single Sideband modulation" "pissb-ui"
  "Analog modes" "SSTV" "Slow-Scan Television" "pisstv-ui"
  "Analog modes" "WFM" "Wideband Frequency Modulation with RDS" "pifmrds-ui"
  "Digital modes" "CW" "Continuous Wave (Morse code)" "pimorse-ui"
  "Digital modes" "DVB" "Digital television (DVB-S / DVB-S2)" "pidvb-ui"
  "Digital modes" "Foxhunt" "Fox hunting transmitter (ARDF)" "pifoxhunt-ui"
  "Digital modes" "FSQ" "Fast Simple QSO" "pifsq-ui"
  "Digital modes" "FT8" "Weak-signal digital messages" "pift8-ui"
  "Digital modes" "OOK" "On-Off Keying" "piook-ui"
  "Digital modes" "Opera" "Weak-signal ASK beacon" "piopera-ui"
  "Digital modes" "Pocsag" "Pager message" "pipocsag-ui"
  "Digital modes" "RTTY" "Radioteletype" "pirtty-ui"
  "Test signals" "Chirp" "Moving carrier" "pichirp-ui"
  "Test signals" "RFgen" "Wideband RF generator" "pirfgen-ui"
  "Test signals" "Tune" "Unmodulated carrier" "pitune-ui"
  "" "IQ" "Record, play, retransmit with an RTL-SDR receiver" "pisendiq-ui"
)
# Number of fields of a record
MODE_FIELDS=4

# Fill MODE_ROWS with the menu rows of the modes: a group with the names of its modes, a mode without a group with
# its description: set_mode_rows
set_mode_rows() {
  local group=""
  local index

  MODE_ROWS=()
  for ((index = 0; index < ${#MODES[@]}; index += MODE_FIELDS)); do
    if [ -z "${MODES[index]}" ]; then
      MODE_ROWS+=("${MODES[index + 1]}" "${MODES[index + 2]}")
    elif [ "${MODES[index]}" = "$group" ]; then
      MODE_ROWS[-1]+=", ${MODES[index + 1]}"
    else
      group=${MODES[index]}
      MODE_ROWS+=("$group" "${MODES[index + 1]}")
    fi
  done
}

# Run the UI script of a mode without a group; for a group, show its menu until the user leaves it and run the UI
# script of a chosen mode: do_entry <entry>
do_entry() {
  local entry=$1
  local -A ui_script_of_mode=()
  local mode_rows=()
  local mode=""
  local index

  for ((index = 0; index < ${#MODES[@]}; index += MODE_FIELDS)); do
    if [ -z "${MODES[index]}" ] && [ "${MODES[index + 1]}" = "$entry" ]; then
      ui_run_script "${MODES[index + 3]}"
      return
    fi
    if [ "${MODES[index]}" = "$entry" ]; then
      mode_rows+=("${MODES[index + 1]}" "${MODES[index + 2]}")
      ui_script_of_mode["${MODES[index + 1]}"]=${MODES[index + 3]}
    fi
  done

  while mode=$(ui_navigation_menu "Back" "$entry on $RPITX_UI_FREQUENCY MHz" "Choose a mode:" "$mode" \
    "${mode_rows[@]}"); do
    ui_run_script "${ui_script_of_mode[$mode]}"
  done
}

ui_start "rpitx-ui" "Main menu of rpitx-ui: the groups of the modes and the shared settings of their transmitters" "$@"
# The UI script of a mode keeps its own settings in this directory until the main menu ends
export RPITX_UI_SESSION_DIRECTORY=$UI_TEMPORARY_DIRECTORY
set_mode_rows

entry=""
while true; do
  ui_set_settings_rows
  entry=$(ui_navigation_menu "Exit" "rpitx-ui on $RPITX_UI_FREQUENCY MHz" \
    "Choose a group of modes, a mode or a setting:" "$entry" "${MODE_ROWS[@]}" "${UI_SETTINGS_ROWS[@]}") || break
  ui_modify_setting "$entry" || do_entry "$entry"
done
ui_finish
