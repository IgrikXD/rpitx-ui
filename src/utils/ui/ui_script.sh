# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# Run of a UI script: its start and end, and the menu of the UI script of a module.

# End the UI script with its jobs ended and its temporary files removed: _ui_exit <exit status>
_ui_exit() {
  # A further signal does not interrupt the end
  trap '' INT TERM HUP
  _ui_end_jobs
  rm -rf "${UI_TEMPORARY_DIRECTORY:?}"
  exit "$1"
}

# Start a UI script, which takes no arguments but -h and --help: ui_start <mode> <help text> [arguments...]
ui_start() {
  local usage="Usage: ${0##*/} [-h | --help]"$'\n'"$2"$'\n'"  -h, --help  Print this help message and exit"

  UI_MODE=$1
  shift 2

  if [ "$#" -gt 0 ]; then
    case "$1" in
      -h | --help)
        echo "$usage"
        exit 0
        ;;
      *)
        echo "[ERROR] Unknown option: $1" >&2
        echo "$usage" >&2
        exit 1
        ;;
    esac
  fi

  _ui_load_settings
  # Directory of the temporary files of the UI script, removed at its end
  UI_TEMPORARY_DIRECTORY=$(mktemp -d --tmpdir rpitx-ui.XXXXXXXXXX) || exit 1
  # A signal stops the transmitter before the script ends; no EXIT trap, bash may run it in a child too. The bracket is
  # for bash 5.2, which reads the command of a signal that arrives as a substitution begins as a part of that one
  # shellcheck disable=SC1089 # The bracket has no match in the command of the trap
  trap $'_ui_exit 1\n)' INT TERM HUP
}

# Run another UI script to its end; a signal that ends this UI script ends that one first: ui_run_script <command>
ui_run_script() {
  # A job, so that a signal interrupts the wait for it; its standard input stays the terminal
  "$@" <&0 &
  wait "$!"
}

# Show the last window of a UI script and end the script: ui_finish
ui_finish() {
  ui_message "Bye bye" "Thanks for using rpitx-ui!"
  _ui_exit 0
}

# Show the menu of the UI script of a module until the user leaves it, and end the script; the menu has the shared
# settings unless they were handed over: _ui_show_module_menu <text> <rows function> <action function>
_ui_show_module_menu() {
  local text=$1
  local rows_function=$2
  local action_function=$3
  local entry=""
  local button="Exit"

  UI_SETTINGS_ROWS=()
  if [ "$UI_SETTINGS_HANDED_OVER" = true ]; then
    button="Back"
  fi
  while true; do
    "$rows_function"
    if [ "$UI_SETTINGS_HANDED_OVER" = false ]; then
      ui_set_settings_rows
    fi
    entry=$(ui_navigation_menu "$button" "$UI_MODE on $RPITX_UI_FREQUENCY MHz" "$text" "$entry" \
      "${UI_MODULE_ROWS[@]}" "${UI_SETTINGS_ROWS[@]}") || break
    ui_modify_setting "$entry" || "$action_function" "$entry"
  done
  if [ "$UI_SETTINGS_HANDED_OVER" = false ]; then
    ui_finish
  fi
  _ui_exit 0
}

# Fill UI_MODULE_ROWS with the menu row of a module with one transmission: _ui_set_transmit_row
_ui_set_transmit_row() {
  UI_MODULE_ROWS=("Transmit" "Start the transmission")
}

# Run the UI script of a module with one transmission to its end: at once with the shared settings handed over, from
# its menu otherwise; the transmit function asks for the parameters of the mode and transmits:
# ui_module_main <mode> <description> <transmit function> [arguments...]
ui_module_main() {
  local description=$2
  local transmit_function=$3

  ui_start "$1" "User interface of the $1 mode of rpitx-ui: $description" "${@:4}"
  if [ "$UI_SETTINGS_HANDED_OVER" = true ]; then
    "$transmit_function"
    _ui_exit 0
  fi
  _ui_show_module_menu "$description. Choose an action:" _ui_set_transmit_row "$transmit_function"
}

# Run the UI script of a module with a menu of its own to its end; the rows function fills UI_MODULE_ROWS with an
# entry and its description each, the action function takes the chosen entry:
# ui_module_menu <mode> <description> <rows function> <action function> [arguments...]
ui_module_menu() {
  local description=$2
  local rows_function=$3
  local action_function=$4

  ui_start "$1" "User interface of the $1 mode of rpitx-ui: $description" "${@:5}"
  _ui_show_module_menu "$description. Choose an action:" "$rows_function" "$action_function"
}
