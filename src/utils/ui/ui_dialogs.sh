# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Windows of the UI scripts: menus, input boxes, messages and the check of an input.

# Width of every window
UI_WINDOW_WIDTH=78
# Largest number of menu rows shown at once
UI_MENU_ROWS=12
# Frequency in MHz with up to 6 decimals, which are whole Hz
UI_FREQUENCY_PATTERN='^[0-9]+(\.[0-9]{1,6})?$'

# Run whiptail with its window on the terminal and its answer on the standard output; "--" ends its options, so a
# text, an entry or a value may begin with "-": _ui_whiptail <options...> -- <arguments...>
_ui_whiptail() {
  whiptail "$@" 3>&1 1>&2 2>&3
}

# Print the number of rows that a text takes in a window: _ui_text_rows <text>
_ui_text_rows() {
  printf '%s\n' "$1" | fold -s -w "$((UI_WINDOW_WIDTH - 4))" | wc -l
}

# Ask for an entry of a menu and print it: ui_menu <title> <text> <preselected entry> <entry> <description>...
ui_menu() {
  ui_navigation_menu "Cancel" "$@"
}

# Ask for an entry of a menu that the named button leaves, and print the entry:
# ui_navigation_menu <button> <title> <text> <preselected entry> <entry> <description>...
ui_navigation_menu() {
  local button=$1
  local title=$2
  local text=$3
  local preselected_entry=$4
  shift 4
  local rows=$(($# / 2))

  if [ "$rows" -gt "$UI_MENU_ROWS" ]; then
    rows=$UI_MENU_ROWS
  fi
  _ui_whiptail --title "$title" --cancel-button "$button" --default-item "$preselected_entry" \
    --menu -- "$text" "$((rows + 7 + $(_ui_text_rows "$text")))" "$UI_WINDOW_WIDTH" "$rows" "$@"
}

# Ask for a value and print it: ui_input <title> <text> <initial value>
ui_input() {
  _ui_whiptail --title "$1" --inputbox -- "$2" "$((7 + $(_ui_text_rows "$2")))" "$UI_WINDOW_WIDTH" "$3"
}

# Ask for the message that a mode transmits and print it: ui_input_message <mode> <initial message>
ui_input_message() {
  local message

  message=$(ui_input "Enter message to transmit" "Type custom $1 message:" "$2") || return
  if [ -z "$message" ]; then
    ui_error "Empty message!"
    return 1
  fi
  printf '%s\n' "$message"
}

# Ask for a frequency in MHz and print it: ui_input_frequency <title> <text> <initial frequency>
ui_input_frequency() {
  local frequency

  frequency=$(ui_input "$1" "$2" "$3") || return
  ui_check "$frequency" "$UI_FREQUENCY_PATTERN" "Frequency must be a number of MHz with up to 6 decimals!" || return
  printf '%s\n' "$frequency"
}

# Show a message; of one that is taller than the terminal its end is shown, where a report names the cause:
# ui_message <title> <text>
ui_message() {
  local text=$2
  local rows terminal_rows

  rows=$(_ui_text_rows "$text")
  terminal_rows=$(tput lines 2> /dev/null) || terminal_rows=$((rows + 7))
  if ((rows + 7 > terminal_rows)); then
    rows=$((terminal_rows - 7))
    text=$(printf '%s\n' "$text" | fold -s -w "$((UI_WINDOW_WIDTH - 4))" | tail -n "$rows")
  fi
  _ui_whiptail --title "$1" --msgbox -- "$text" "$((rows + 7))" "$UI_WINDOW_WIDTH"
}

# Show an error message: ui_error <text>
ui_error() {
  ui_message "Error!" "$1"
}

# Check that a value matches an extended regular expression, in the C locale, and show the error message otherwise:
# ui_check <value> <pattern> <error message>
ui_check() {
  if ! LC_ALL=C grep -Eq -- "$2" <<< "$1"; then
    ui_error "$3"
    return 1
  fi
}

# Check that a value is a decimal integer within a range and show the error message otherwise:
# ui_check_integer <value> <minimum> <maximum> <error message>
ui_check_integer() {
  # Up to 18 digits behind the leading zeros, which fit a 64-bit integer
  ui_check "$1" '^0*[0-9]{1,18}$' "$4" || return
  # Base 10: a leading zero makes no octal number
  if ((10#$1 < $2 || 10#$1 > $3)); then
    ui_error "$4"
    return 1
  fi
}
