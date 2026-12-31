#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# Unit tests of the shared settings of the UI library: their menu rows and their modification.

source "$BATS_TEST_DIRNAME/test_helper.sh"

# Modify the shared setting of a menu entry after filling in the menu rows, as a UI script does: modify_setting <entry>
modify_setting() {
  ui_set_settings_rows
  ui_modify_setting "$1"
}

# Modify the output frequency and print it: modify_frequency
modify_frequency() {
  modify_setting "Set output frequency" || return
  echo "$RPITX_UI_FREQUENCY"
}

@test "ui_set_settings_rows names the shared settings with their values" {
  print_settings_rows() {
    ui_set_settings_rows
    printf '%s\n' "${UI_SETTINGS_ROWS[@]}"
  }
  echo "-10.4" > crystal-ppm

  run in_ui_script print_settings_rows

  assert_success
  assert_line --index 0 "Set output frequency"
  assert_line --index 1 "Modify output frequency (actual 434.0 MHz)"
  assert_line --index 2 "Set crystal error"
  assert_line --index 3 "Modify crystal error (actual -10.4 ppm)"
  assert_equal "${#lines[@]}" 4
}

@test "ui_modify_setting asks for the output frequency and takes the entered one" {
  answer "145.5"

  run in_ui_script modify_frequency

  assert_success
  assert_output "145.5"
  assert_window 1 --title "rpitx-ui output frequency" --inputbox -- \
    "Enter output frequency (in MHz, 0.15-1000). Current is 434.0 MHz" 8 78 "434.0"
  assert_window_count 1
}

# ui_modify_setting keeps the output frequency without a valid new one: check_kept_frequency <answer>...
check_kept_frequency() {
  answer "$@"

  run in_ui_script modify_frequency

  assert_success
  assert_output "434.0"
  assert_window_count "$#"
}

bats_test_function --description "ui_modify_setting keeps the output frequency when the entered one is refused" \
  -- check_kept_frequency "434,5" ok
bats_test_function --description "ui_modify_setting keeps the output frequency when the user cancels" \
  -- check_kept_frequency cancel

@test "ui_modify_setting asks for the crystal error and stores it with root rights, readable for every user" {
  answer "5.5"

  run in_ui_script modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 1 --title "rpitx-ui crystal error" --inputbox -- \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" 8 78 "0"
  assert_window_count 1
  assert_command 1 tee crystal-ppm
  assert_command 2 chmod 644 crystal-ppm
  assert_command_count 2
  assert_equal "$(< crystal-ppm)" "5.5"
}

@test "ui_modify_setting shows the stored crystal error and keeps it when the user cancels" {
  echo "-10.4" > crystal-ppm
  answer cancel

  run in_ui_script modify_setting "Set crystal error"

  assert_success
  assert_window 1 --title "rpitx-ui crystal error" --inputbox -- \
    "Enter crystal error (ppm, above 0 when the board transmits too high):" 8 78 "-10.4"
  assert_window_count 1
  assert_command_count 0
}

# ui_modify_setting stores a crystal error as the user entered it: check_stored_crystal_error <crystal error>
check_stored_crystal_error() {
  answer "$1"

  run in_ui_script modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window_count 1
  assert_equal "$(< crystal-ppm)" "$1"
}

for crystal_error in -10.4 +0.5 -.5 199.999 -200 200.0 007.5; do
  bats_test_function --description "ui_modify_setting stores the crystal error '$crystal_error'" \
    -- check_stored_crystal_error "$crystal_error"
done

# ui_modify_setting refuses what is no decimal number in [-200, 200]: check_refused_crystal_error <crystal error>
check_refused_crystal_error() {
  answer "$1" ok

  run in_ui_script modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "Crystal error must be a decimal number in [-200, 200] ppm!" 8 78
  assert_window_count 2
  assert_command_count 0
}

for crystal_error in "" "200.01" "201" "1000" "1e1" "5." "abc" "--5" "5,5" " 5" "0x5"; do
  bats_test_function --description "ui_modify_setting refuses the crystal error '$crystal_error'" \
    -- check_refused_crystal_error "$crystal_error"
done

# ui_modify_setting tells that the crystal error could not be stored when writing the file or setting its access
# rights fails: check_unstored_crystal_error <program that fails>
check_unstored_crystal_error() {
  local failing_program=$1

  sudo() {
    if [ "$1" = "$failing_program" ]; then
      return 1
    fi
    "$@"
  }
  answer "5.5" ok

  run in_ui_script modify_setting "Set crystal error"

  assert_success
  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "The crystal error could not be stored in crystal-ppm!" 8 78
  assert_window_count 2
}

for program in tee chmod; do
  bats_test_function --description "ui_modify_setting tells that the crystal error is not stored when $program fails" \
    -- check_unstored_crystal_error "$program"
done

@test "the crystal error is stored in the file that the transmitters read" {
  run print_library_variable UI_CRYSTAL_ERROR_FILE

  assert_success
  assert_output "/etc/rpitx-ui-crystal-ppm"
}

@test "ui_modify_setting asks for the setting of every menu row that ui_set_settings_rows fills in" {
  modify_every_setting() {
    local index

    ui_set_settings_rows
    for ((index = 0; index < ${#UI_SETTINGS_ROWS[@]}; index += 2)); do
      ui_modify_setting "${UI_SETTINGS_ROWS[index]}" || return
    done
    echo "$((${#UI_SETTINGS_ROWS[@]} / 2))"
  }

  run in_ui_script modify_every_setting

  assert_success
  assert_window_count "$output"
}

@test "ui_modify_setting fails for an entry of no shared setting, without a window" {
  # No row is filled in when the shared settings were handed over
  run in_ui_script ui_modify_setting "Set receiver gain"

  assert_failure 1
  assert_output ""
  assert_window_count 0
}
