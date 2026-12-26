# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Shared settings of the UI scripts: every UI script shows and modifies them in the same way, and a UI script hands
# them to the UI scripts it starts.

# Transmit frequency of a UI script started on its own, in MHz
UI_DEFAULT_FREQUENCY="434.0"
# File of the crystal error stored for the board, which every transmitter reads
UI_CRYSTAL_ERROR_FILE="/etc/rpitx-ui-crystal-ppm"

# Take the shared settings that the starting UI script handed over in the environment, the defaults without them:
# ui_load_settings
ui_load_settings() {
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

# Options that the shared settings give every transmitter, into UI_TRANSMITTER_OPTIONS: ui_transmitter_options
ui_transmitter_options() {
  # The transmitter reads the frequency in Hz from the text in MHz: no arithmetic rounds it here
  UI_TRANSMITTER_OPTIONS=(--freq "${RPITX_UI_FREQUENCY}e6")
}

# Print the crystal error stored for the board, 0 without the file: ui_crystal_error
ui_crystal_error() {
  local crystal_error=0

  if [ -f "$UI_CRYSTAL_ERROR_FILE" ]; then
    read -r crystal_error < "$UI_CRYSTAL_ERROR_FILE"
  fi
  printf '%s\n' "$crystal_error"
}

# Ask for the transmit frequency: ui_set_frequency
ui_set_frequency() {
  local frequency

  frequency=$(ui_input_frequency "rpitx-ui transmit frequency" \
    "Enter output frequency (in MHz, range 0.15 - 1000). Current is $RPITX_UI_FREQUENCY MHz" \
    "$RPITX_UI_FREQUENCY") || return
  RPITX_UI_FREQUENCY=$frequency
}

# Ask for the crystal error of the board and store it: ui_set_crystal_error
ui_set_crystal_error() {
  local crystal_error

  crystal_error=$(ui_input "rpitx-ui crystal error" \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" "$(ui_crystal_error)") || return
  ui_check "$crystal_error" '^[+-]?0*((1[0-9]{2}|[0-9]{1,2})(\.[0-9]+)?|200(\.0+)?|\.[0-9]+)$' \
    "Crystal error must be a decimal number in [-200, 200] ppm!" || return
  if ! printf '%s\n' "$crystal_error" | sudo tee "$UI_CRYSTAL_ERROR_FILE" > /dev/null \
    || ! sudo chmod 644 "$UI_CRYSTAL_ERROR_FILE"; then
    ui_error "The crystal error could not be stored in $UI_CRYSTAL_ERROR_FILE!"
    return 1
  fi
}

# Menu rows of the shared settings, an entry and its description each, into UI_SETTINGS_ROWS: ui_settings_rows
ui_settings_rows() {
  UI_SETTINGS_ROWS=(
    "Set frequency" "Modify frequency (actual $RPITX_UI_FREQUENCY MHz)"
    "Set crystal error" "Modify crystal error (actual $(ui_crystal_error) ppm)"
  )
}

# Modify the shared setting of a menu entry; status 1 for an entry of no shared setting: ui_modify_setting <entry>
ui_modify_setting() {
  case "$1" in
    "Set frequency") ui_set_frequency ;;
    "Set crystal error") ui_set_crystal_error ;;
    *) return 1 ;;
  esac
  return 0
}
