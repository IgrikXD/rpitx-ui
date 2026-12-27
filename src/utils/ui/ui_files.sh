# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# Files for transmission: the selection of a file and of its playback mode.

# Directory of the files for transmission
UI_RESOURCES_LOCATION="${RPITX_RESOURCES_LOCATION:-/usr/share/rpitx-ui}"

# Ask for a file of a directory whose name matches an extended regular expression in any letter case, and print its
# path; with "last" the last file of the menu is preselected: ui_select_file <description> <directory> <pattern> [last]
ui_select_file() {
  local description=$1
  local directory=$2
  local pattern=$3
  local preselected_file=""
  local path file
  local files=()

  # Matched in the C locale: some languages map the letter case differently from ASCII
  while IFS= read -r -d '' file; do
    files+=("$file" "")
  done < <(
    for path in "$directory"/*; do
      if [ -f "$path" ]; then
        printf '%s\0' "${path##*/}"
      fi
    done | LC_ALL=C grep -azEi -- "$pattern"
  )

  if ((${#files[@]} == 0)); then
    ui_message "No Files Found" "No $description files were found in $directory"
    return 1
  fi
  if [ "${4:-}" = "last" ]; then
    preselected_file=${files[-2]}
  fi

  file=$(ui_menu "Select a file to transmit" "Choose $description file"$'\n'"located in $directory:" \
    "$preselected_file" "${files[@]}") || return
  printf '%s\n' "${directory%/}/$file"
}

# Ask for an audio file to transmit and print its path: ui_select_audio_file
ui_select_audio_file() {
  ui_select_file "audio (.aif, .aiff, .caf, .flac, .mp3, .wav)" "$UI_RESOURCES_LOCATION" \
    '\.(aif|aiff|caf|flac|mp3|wav)$'
}

# Ask for a picture file to transmit and print its path: ui_select_picture_file
ui_select_picture_file() {
  ui_select_file ".jpg" "$UI_RESOURCES_LOCATION" '\.jpg$'
}

# Ask for the playback mode of a file and print it, loop or once: ui_select_playback
ui_select_playback() {
  ui_menu "Playback mode" "Select playback mode:" "loop" \
    "loop" "Replay the file continuously" \
    "once" "Play once and stop at end of file"
}

# Ask for the playback mode of a file and print the option of a transmitter for it, --loop or nothing:
# ui_select_loop_option
ui_select_loop_option() {
  local playback

  playback=$(ui_select_playback) || return
  if [ "$playback" = "loop" ]; then
    echo "--loop"
  fi
}
