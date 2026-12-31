# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# Shared settings of the UI scripts: every UI script shows and modifies them in the same way, and a UI script hands
# them to the UI scripts it starts.

# Output frequency of a UI script started on its own, in MHz
UI_DEFAULT_FREQUENCY=434.0
# File of the crystal error stored for the board, which every transmitter reads
UI_CRYSTAL_ERROR_FILE="/etc/rpitx-ui-crystal-ppm"
# Functions that modify the shared settings, by the menu entries of the settings
declare -gA UI_SETTINGS_FUNCTIONS=()

# Take the shared settings that the starting UI script handed over in the environment, the defaults without them;
# UI_SETTINGS_HANDED_OVER tells which: _ui_load_settings
_ui_load_settings() {
  UI_SETTINGS_HANDED_OVER=true
  if [[ ! -v RPITX_UI_FREQUENCY ]]; then
    UI_SETTINGS_HANDED_OVER=false
    RPITX_UI_FREQUENCY=$UI_DEFAULT_FREQUENCY
  elif ! LC_ALL=C grep -Eq "$UI_FREQUENCY_PATTERN" <<< "$RPITX_UI_FREQUENCY"; then
    echo "[ERROR] RPITX_UI_FREQUENCY must be a number of MHz with up to 6 decimals: '$RPITX_UI_FREQUENCY'" >&2
    exit 1
  fi
  # Handed to the UI scripts that this one starts
  export RPITX_UI_FREQUENCY
}

# Fill UI_TRANSMITTER_OPTIONS with the options that the shared settings give every transmitter:
# _ui_set_transmitter_options
_ui_set_transmitter_options() {
  # The transmitter reads the frequency in Hz from the text in MHz: no arithmetic rounds it here
  UI_TRANSMITTER_OPTIONS=(--freq "${RPITX_UI_FREQUENCY}e6")
}

# Print the crystal error stored for the board, 0 without the file: _ui_print_crystal_error
_ui_print_crystal_error() {
  local crystal_error=0

  if [ -f "$UI_CRYSTAL_ERROR_FILE" ]; then
    read -r crystal_error < "$UI_CRYSTAL_ERROR_FILE"
  fi
  printf '%s\n' "$crystal_error"
}

# Ask for the output frequency: _ui_set_frequency
_ui_set_frequency() {
  local frequency

  frequency=$(ui_input_frequency "rpitx-ui output frequency" \
    "Enter output frequency (in MHz, 0.15-1000). Current is $RPITX_UI_FREQUENCY MHz" \
    "$RPITX_UI_FREQUENCY") || return
  RPITX_UI_FREQUENCY=$frequency
}

# Ask for the crystal error of the board and store it: _ui_set_crystal_error
_ui_set_crystal_error() {
  local crystal_error

  crystal_error=$(ui_input "rpitx-ui crystal error" \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" "$(_ui_print_crystal_error)") || return
  ui_check "$crystal_error" '^[+-]?0*((1[0-9]{2}|[0-9]{1,2})(\.[0-9]+)?|200(\.0+)?|\.[0-9]+)$' \
    "Crystal error must be a decimal number in [-200, 200] ppm!" || return
  if ! printf '%s\n' "$crystal_error" | sudo tee "$UI_CRYSTAL_ERROR_FILE" > /dev/null \
    || ! sudo chmod 644 "$UI_CRYSTAL_ERROR_FILE"; then
    ui_error "The crystal error could not be stored in $UI_CRYSTAL_ERROR_FILE!"
  fi
}

# Add the menu row of a shared setting to UI_SETTINGS_ROWS and its function to UI_SETTINGS_FUNCTIONS:
# _ui_add_setting <entry> <description> <function>
_ui_add_setting() {
  UI_SETTINGS_ROWS+=("$1" "$2")
  UI_SETTINGS_FUNCTIONS["$1"]=$3
}

# Fill UI_SETTINGS_ROWS with the menu rows of the shared settings, an entry and its description each:
# ui_set_settings_rows
ui_set_settings_rows() {
  UI_SETTINGS_ROWS=()
  _ui_add_setting "Set output frequency" "Modify output frequency (actual $RPITX_UI_FREQUENCY MHz)" _ui_set_frequency
  _ui_add_setting "Set crystal error" "Modify crystal error (actual $(_ui_print_crystal_error) ppm)" \
    _ui_set_crystal_error
}

# Modify the shared setting of an entry of UI_SETTINGS_ROWS; status 1 for any other entry: ui_modify_setting <entry>
ui_modify_setting() {
  if [ -z "${UI_SETTINGS_FUNCTIONS[$1]+set}" ]; then
    return 1
  fi
  "${UI_SETTINGS_FUNCTIONS[$1]}"
  return 0
}
