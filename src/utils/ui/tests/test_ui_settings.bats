#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Unit tests of the shared settings of the UI library: their menu rows and their modification.

source "$BATS_TEST_DIRNAME/test_helper.sh"

setup() {
  set_up_test
}

# Print the menu rows of the shared settings, a line each: print_settings_rows
print_settings_rows() {
  ui_set_settings_rows
  printf '%s\n' "${UI_SETTINGS_ROWS[@]}"
}

# Modify the shared setting of a menu entry and print the output frequency: modify_setting <entry>
modify_setting() {
  ui_modify_setting "$1" || return
  echo "$RPITX_UI_FREQUENCY"
}

@test "ui_set_settings_rows names the shared settings with their values" {
  run in_ui_script print_settings_rows

  assert_success
  assert_line --index 0 "Set output frequency"
  assert_line --index 1 "Modify output frequency (actual 434.0 MHz)"
  assert_line --index 2 "Set crystal error"
  assert_line --index 3 "Modify crystal error (actual 0 ppm)"
  assert_equal "${#lines[@]}" 4
}

@test "ui_set_settings_rows names the crystal error that is stored for the board" {
  echo "-10.4" > "$UI_CRYSTAL_ERROR_FILE"

  run in_ui_script print_settings_rows

  assert_success
  assert_line --index 3 "Modify crystal error (actual -10.4 ppm)"
}

@test "ui_modify_setting asks for the output frequency and takes the entered one" {
  answer "145.5"

  run in_ui_script modify_setting "Set output frequency"

  assert_success
  assert_output "145.5"
  assert_window 1 --title "rpitx-ui output frequency" --inputbox -- \
    "Enter output frequency (in MHz, 0.15-1000). Current is 434.0 MHz" 8 78 "434.0"
  assert_window_count 1
}

@test "ui_modify_setting keeps the output frequency when the entered one is refused" {
  answer "434,5" ok

  run in_ui_script modify_setting "Set output frequency"

  assert_success
  assert_output "434.0"
  assert_window 2 --title "Error!" --msgbox -- "Frequency must be a number of MHz with up to 6 decimals!" 8 78
  assert_window_count 2
}

@test "ui_modify_setting keeps the output frequency when the user cancels" {
  answer cancel

  run in_ui_script modify_setting "Set output frequency"

  assert_success
  assert_output "434.0"
  assert_window_count 1
}

@test "ui_modify_setting asks for the crystal error and stores the entered one with root rights for every user to read" {
  # A new file of root is not readable for the other users
  umask 077
  answer "5.5"

  run in_ui_script ui_modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 1 --title "rpitx-ui crystal error" --inputbox -- \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" 8 78 "0"
  assert_window_count 1
  assert_command 1 tee "crystal-ppm"
  assert_command 2 chmod 644 "crystal-ppm"
  assert_command_count 2
  assert_equal "$(< "$UI_CRYSTAL_ERROR_FILE")" "5.5"
  assert_equal "$(stat -c '%a' "$UI_CRYSTAL_ERROR_FILE")" "644"
}

@test "ui_modify_setting shows the stored crystal error as the initial value" {
  echo "-10.4" > "$UI_CRYSTAL_ERROR_FILE"
  answer cancel

  run in_ui_script ui_modify_setting "Set crystal error"

  assert_success
  assert_window 1 --title "rpitx-ui crystal error" --inputbox -- \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" 8 78 "-10.4"
  assert_window_count 1
  assert_command_count 0
  assert_equal "$(< "$UI_CRYSTAL_ERROR_FILE")" "-10.4"
}

# ui_modify_setting stores a crystal error as the user entered it: check_stored_crystal_error <crystal error>
check_stored_crystal_error() {
  answer "$1"

  run in_ui_script ui_modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window_count 1
  assert_equal "$(< "$UI_CRYSTAL_ERROR_FILE")" "$1"
}

for crystal_error in 0 5 -10.4 +0.5 .5 -.5 199.999 200 -200 200.0 007.5; do
  bats_test_function --description "ui_modify_setting stores the crystal error '$crystal_error'" \
    -- check_stored_crystal_error "$crystal_error"
done

# ui_modify_setting refuses what is no decimal number in [-200, 200]: check_refused_crystal_error <crystal error>
check_refused_crystal_error() {
  answer "$1" ok

  run in_ui_script ui_modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "Crystal error must be a decimal number in [-200, 200] ppm!" 8 78
  assert_window_count 2
  assert_command_count 0
  assert [ ! -e "$UI_CRYSTAL_ERROR_FILE" ]
}

for crystal_error in "" "200.5" "200.01" "201" "-201" "1000" "1e1" "5." "abc" "--5" "5,5" " 5" "0x5"; do
  bats_test_function --description "ui_modify_setting refuses the crystal error '$crystal_error'" \
    -- check_refused_crystal_error "$crystal_error"
done

# ui_modify_setting tells that the crystal error could not be stored when writing the file or setting its access
# rights fails: check_unstored_crystal_error <program that fails>
check_unstored_crystal_error() {
  FAILING_PROGRAM=$1
  sudo() {
    if [ "$1" = "$FAILING_PROGRAM" ]; then
      return 1
    fi
    "$@"
  }
  answer "5.5" ok

  run in_ui_script ui_modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "The crystal error could not be stored in crystal-ppm!" 8 78
  assert_window_count 2
}

for program in tee chmod; do
  bats_test_function --description "ui_modify_setting tells that the crystal error could not be stored when $program fails" \
    -- check_unstored_crystal_error "$program"
done

@test "the crystal error is stored in the file that the transmitters read" {
  print_crystal_error_file() {
    bash -c 'source "$1" && echo "$UI_CRYSTAL_ERROR_FILE"' bash "$BATS_TEST_DIRNAME/../ui.sh"
  }

  run print_crystal_error_file

  assert_success
  assert_output "/etc/rpitx-ui-crystal-ppm"
}

@test "ui_modify_setting fails for an entry of no shared setting, without a window" {
  run in_ui_script ui_modify_setting "Transmit"

  assert_failure 1
  assert_output ""
  assert_window_count 0
}
