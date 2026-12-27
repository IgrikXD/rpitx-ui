#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# Unit tests of the windows of the UI library: menus, input boxes, messages and the check of an input.

source "$BATS_TEST_DIRNAME/test_helper.sh"

@test "a window is drawn on the terminal, and only the answer of the user is printed" {
  # whiptail draws on its standard output and answers on its standard error
  whiptail() {
    echo "Drawing of the window"
    printf '%s' "Hello world" >&2
  }

  run --separate-stderr ui_input "RDS radio text" "Enter the radio text:" "Initial text"

  assert_success
  assert_output "Hello world"
  assert_equal "$stderr" "Drawing of the window"
}

@test "ui_menu shows the entries with their descriptions and prints the entry that the user chose" {
  answer "Narrow"

  run ui_menu "NFM deviation mode" "Select NFM deviation mode:" "Wide" \
    "Wide" "+-5 kHz deviation" "Narrow" "+-2.5 kHz deviation"

  assert_success
  assert_output "Narrow"
  assert_window 1 --title "NFM deviation mode" --cancel-button "Cancel" --default-item "Wide" --menu -- \
    "Select NFM deviation mode:" 10 78 2 "Wide" "+-5 kHz deviation" "Narrow" "+-2.5 kHz deviation"
  assert_window_count 1
}

@test "ui_menu shows twelve rows of a longer menu at once" {
  local entries=()
  local number

  for number in {1..13}; do
    entries+=("Mode $number" "Description $number")
  done
  answer "Mode 13"

  run ui_menu "Modes" "Choose a mode:" "Mode 1" "${entries[@]}"

  assert_success
  assert_output "Mode 13"
  assert_window 1 --title "Modes" --cancel-button "Cancel" --default-item "Mode 1" --menu -- \
    "Choose a mode:" 20 78 12 "${entries[@]}"
}

@test "ui_menu sizes its window for a text of several rows" {
  # The second line is folded at the 74 columns that a window has for its text
  local text="Choose audio file"$'\n'
  text+="located in a directory with a very long name that does not fit into the width of the window:"

  answer "a.wav"

  run ui_menu "Select a file to transmit" "$text" "" "a.wav" "" "b.wav" ""

  assert_success
  assert_window 1 --title "Select a file to transmit" --cancel-button "Cancel" --default-item "" --menu -- \
    "$text" 12 78 2 "a.wav" "" "b.wav" ""
}

@test "ui_navigation_menu names the button that leaves the menu" {
  answer "Tune"

  run ui_navigation_menu "Back" "Test signals" "Choose a mode:" "Tune" "Chirp" "Frequency sweep" "Tune" "Carrier"

  assert_success
  assert_output "Tune"
  assert_window 1 --title "Test signals" --cancel-button "Back" --default-item "Tune" --menu -- \
    "Choose a mode:" 10 78 2 "Chirp" "Frequency sweep" "Tune" "Carrier"
}

@test "ui_input shows the initial value and prints the value that the user entered" {
  answer "Hello world"

  run ui_input "RDS radio text" "Enter the radio text:" "-initial text-"

  assert_success
  assert_output "Hello world"
  assert_window 1 --title "RDS radio text" --inputbox -- "Enter the radio text:" 8 78 "-initial text-"
  assert_window_count 1
}

# A function that asks the user fails and prints nothing when the user cancels:
# check_cancelled <function> [arguments...]
check_cancelled() {
  answer cancel

  run "$@"

  assert_failure 1
  assert_output ""
  assert_window_count 1
}

bats_test_function --description "ui_menu fails without an entry when the user cancels" \
  -- check_cancelled ui_menu "Modes" "Choose a mode:" "" "Tune" "Carrier"
bats_test_function --description "ui_input fails without a value when the user cancels" \
  -- check_cancelled ui_input "RDS radio text" "Enter the radio text:" "Initial text"
bats_test_function --description "ui_input_message fails without a message when the user cancels" \
  -- check_cancelled ui_input_message "CW" "CQ DE Q1A"
bats_test_function --description "ui_input_frequency fails without a frequency when the user cancels" \
  -- check_cancelled ui_input_frequency "Receiver frequency" "Enter receiver frequency (in MHz):" "434.0"

@test "ui_input_message asks for the message of a mode and prints it" {
  answer "CQ CQ DE Q0CAL"

  run --separate-stderr ui_input_message "CW" "CQ DE Q1A"

  assert_success
  assert_output "CQ CQ DE Q0CAL"
  assert_equal "$stderr" ""
  assert_window 1 --title "Enter message to transmit" --inputbox -- "Type custom CW message:" 8 78 "CQ DE Q1A"
  assert_window_count 1
}

@test "ui_input_message refuses an empty message" {
  answer "" ok

  run ui_input_message "CW" "CQ DE Q1A"

  assert_failure 1
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "Empty message!" 8 78
  assert_window_count 2
}

# ui_input_frequency prints a frequency as the user entered it: check_accepted_frequency <frequency>
check_accepted_frequency() {
  answer "$1"

  run --separate-stderr ui_input_frequency "Receiver frequency" "Enter receiver frequency (in MHz):" "434.0"

  assert_success
  assert_output "$1"
  assert_equal "$stderr" ""
  assert_window 1 --title "Receiver frequency" --inputbox -- "Enter receiver frequency (in MHz):" 8 78 "434.0"
  assert_window_count 1
}

for frequency in 1000 434.123456 007.50; do
  bats_test_function --description "ui_input_frequency accepts '$frequency'" \
    -- check_accepted_frequency "$frequency"
done

# ui_input_frequency refuses what is no number of MHz with up to 6 decimals: check_refused_frequency <frequency>
check_refused_frequency() {
  answer "$1" ok

  run ui_input_frequency "Receiver frequency" "Enter receiver frequency (in MHz):" "434.0"

  assert_failure 1
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "Frequency must be a number of MHz with up to 6 decimals!" 8 78
  assert_window_count 2
}

for frequency in "" "434." ".5" "434.1234567" "4e2" "-434" "+434" "434,5" " 434" "0x1F"; do
  bats_test_function --description "ui_input_frequency refuses '$frequency'" \
    -- check_refused_frequency "$frequency"
done

# No row of the table: bats loses a test whose last argument ends with a space
@test "ui_input_frequency refuses '434 '" {
  check_refused_frequency "434 "
}

# ui_message gives its window the rows that the text takes at the 74 columns a window has for it:
# check_message_height <text> <height of the window>
check_message_height() {
  answer ok

  run ui_message "Warning!" "$1"

  assert_success
  assert_output ""
  assert_window 1 --title "Warning!" --msgbox -- "$1" "$2" 78
  assert_window_count 1
}

bats_test_function --description "ui_message shows every line of a text in a row of its own" \
  -- check_message_height $'pinfm: The audio is clipped!\npinfm: The audio is mono!' 9
bats_test_function --description "ui_message shows a line of 74 characters in one row" \
  -- check_message_height "$(printf '%074d' 0)" 8
bats_test_function --description "ui_message shows a line of 75 characters in two rows" \
  -- check_message_height "$(printf '%075d' 0)" 9
bats_test_function --description "ui_message breaks a line after the last word that fits its row" \
  -- check_message_height "$(printf '%040d %040d %040d' 0 0 0)" 10

@test "ui_message shows the last rows of a text that is taller than the terminal" {
  # A line of four words, a row each, of which a terminal of ten rows shows three
  TERMINAL_ROWS=10
  answer ok

  run ui_message "Error!" "$(printf '%040d %040d %040d %040d' 1 2 3 4)"

  assert_success
  assert_window 1 --title "Error!" --msgbox -- "$(printf '%040d \n%040d \n%040d' 2 3 4)" 10 78
}

@test "ui_message shows the whole text when the terminal does not tell its size" {
  tput() {
    echo "tput: No value for \$TERM and no -T specified" >&2
    return 1
  }
  answer ok

  run ui_message "Error!" "$(printf 'Line %d\n' {1..30})"

  assert_success
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "$(printf 'Line %d\n' {1..30})" 37 78
}

@test "ui_check accepts a value that matches the pattern, without a window" {
  run ui_check "1A2B" '^[0-9A-F]{4}$' "PI must be four hexadecimal digits!"

  assert_success
  assert_output ""
  assert_window_count 0
}

@test "ui_check refuses a value that does not match the pattern, with the error message" {
  answer ok

  run ui_check "1A2G" '^[0-9A-F]{4}$' "PI must be four hexadecimal digits!"

  assert_failure 1
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "PI must be four hexadecimal digits!" 8 78
  assert_window_count 1
}

@test "ui_check matches in the C locale, whatever the locale of the session" {
  LC_ALL=C.UTF-8
  answer ok

  run ui_check "CAFÉ" '^[[:alnum:]]+$' "Message must contain only Latin letters and digits!"

  assert_failure 1
  assert_window_count 1
}

# ui_check_integer accepts a decimal integer within the range: check_accepted_integer <value> <minimum> <maximum>
check_accepted_integer() {
  run ui_check_integer "$1" "$2" "$3" "Value must be a whole number in [$2, $3]!"

  assert_success
  assert_output ""
  assert_window_count 0
}

for integer in 1 200 008; do
  bats_test_function --description "ui_check_integer accepts '$integer' within [1, 200]" \
    -- check_accepted_integer "$integer" 1 200
done
bats_test_function --description "ui_check_integer reads '010' as ten" -- check_accepted_integer 010 10 10
bats_test_function --description "ui_check_integer accepts eighteen digits after leading zeros" \
  -- check_accepted_integer 000999999999999999999 0 999999999999999999

# ui_check_integer refuses what is no decimal integer within [1, 200], also 2^64 + 5, which is 5 in the 64 bits of
# the shell arithmetic: check_refused_integer <value>
check_refused_integer() {
  answer ok

  run ui_check_integer "$1" 1 200 "Value must be a whole number in [1, 200]!"

  assert_failure 1
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "Value must be a whole number in [1, 200]!" 8 78
  assert_window_count 1
}

for integer in "0" "201" "18446744073709551621" "" " 5" "-5" "0x10" "5.0"; do
  bats_test_function --description "ui_check_integer refuses '$integer' for the range [1, 200]" \
    -- check_refused_integer "$integer"
done
