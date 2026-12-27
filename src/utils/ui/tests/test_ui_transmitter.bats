#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Unit tests of the transmissions of the UI library: the run of a transmitter, of the command that feeds it, of a
# command that prepares a transmission and of a command of a module.

source "$BATS_TEST_DIRNAME/test_helper.sh"

# Window of a running transmission
TRANSMISSION_WINDOW=(--title "Transmit Test on 434.0 MHz" --ok-button "Stop" --msgbox "Transmitting" 8 78)

# Transmitter that stores its input and ends with it: receiving_transmitter
receiving_transmitter() {
  cat > received
}

# The transmitter gets the output frequency as its text in MHz with the exponent of MHz:
# check_transmitter_frequency <frequency>
check_transmitter_frequency() {
  export RPITX_UI_FREQUENCY=$1
  answer stop

  run in_ui_script ui_run_transmitter transmitter

  assert_command 2 -n transmitter --freq "${1}e6"
}

for frequency in 434.123456 0.1375; do
  bats_test_function --description "ui_run_transmitter hands the output frequency $frequency MHz to the transmitter" \
    -- check_transmitter_frequency "$frequency"
done

@test "ui_run_transmitter runs the transmitter with root rights and its options behind the output frequency" {
  answer stop

  run in_ui_script ui_run_transmitter transmitter --audio "My song.wav" --loop

  assert_success
  assert_output ""
  assert_command 1 true
  assert_command 2 -n transmitter --freq 434.0e6 --audio "My song.wav" --loop
  assert_command_count 2
}

# A transmission is shown until the user leaves its window; the transmitter is then stopped and waited for:
# check_stopped_transmission <answer>
check_stopped_transmission() {
  answer "$1"

  run in_ui_script ui_run_transmitter slow_transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_events "The transmitter ended"
}

bats_test_function --description "ui_run_transmitter stops the transmitter and waits for its end on Stop" \
  -- check_stopped_transmission stop
bats_test_function --description "ui_run_transmitter stops the transmitter and waits for its end on Esc" \
  -- check_stopped_transmission esc

@test "ui_run_transmitter reports no failure of a transmitter that the stop signal ends" {
  answer stop

  run in_ui_script ui_run_transmitter idle

  assert_success
  assert_output ""
  assert_window_count 1
}

@test "ui_run_transmitter shows the wait for a transmitter that takes long to stop, and goes on behind that window" {
  transmitter() {
    run_until_stopped
    wait_for_window 2
  }
  transmit() {
    ui_run_transmitter transmitter
    echo "The UI script went on" >> events
  }
  answer stop

  run in_ui_script transmit

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window 2 --title "Transmit Test on 434.0 MHz" --gauge "Stopping..." 7 78 0
  assert_window_count 2
  assert_events "The wait window closed" "The UI script went on"
}

@test "ui_run_transmitter closes the window of a transmission that ends by itself and restores the terminal" {
  transmitter() {
    wait_for_window 1
  }
  answer wait

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window_count 1
  assert_restored_terminal
}

@test "ui_run_transmitter reports a transmitter that fails during the transmission" {
  transmitter() {
    wait_for_window 1
    echo "[ERROR] transmitter: The audio could not be read!" >&2
    return 1
  }
  answer wait ok

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window 2 --title "Error!" --msgbox -- "[ERROR] transmitter: The audio could not be read!" 8 78
  assert_window_count 2
}

@test "ui_run_transmitter reports only the lines of the transmitter itself and of sudo" {
  transmitter() {
    echo "RPi4 GPIO detected"
    echo "transmitter: carrier=434000000 Hz, crystal_error=0 ppm"
    echo "sudo: unable to resolve host raspberrypi" >&2
    echo "[WARNING] transmitter: The audio is clipped!" >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter transmitter

  assert_window 2 --title "Warning!" --msgbox -- \
    $'sudo: unable to resolve host raspberrypi\n[WARNING] transmitter: The audio is clipped!' 9 78
  assert_window_count 2
}

@test "ui_run_transmitter names the window of a report 'Error!' when an error is among its lines" {
  transmitter() {
    echo "[WARNING] transmitter: The audio is clipped!" >&2
    echo "[ERROR] transmitter: The audio could not be read!" >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter transmitter

  assert_window 2 --title "Error!" --msgbox -- \
    $'[WARNING] transmitter: The audio is clipped!\n[ERROR] transmitter: The audio could not be read!' 9 78
  assert_window_count 2
}

@test "ui_run_transmitter starts no transmitter without root rights" {
  sudo() {
    echo "sudo $*" >> commands
    return 1
  }
  answer ok

  run in_ui_script ui_run_transmitter transmitter

  assert_failure 1
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "Root rights are needed to transmit!" 8 78
  assert_window_count 1
  assert_equal "$(< commands)" "sudo true"
}

@test "ui_run_transmitter shows why sudo did not start the transmitter" {
  sudo() {
    if [ "$1" = "-n" ]; then
      echo "sudo: a password is required" >&2
      return 1
    fi
  }
  answer ok

  run in_ui_script ui_run_transmitter transmitter

  assert_window 1 --title "Error!" --msgbox -- "sudo: a password is required" 8 78
  assert_window_count 1
}

# What the user types reaches neither the transmitter nor the command that feeds it:
# check_no_typed_input <function> [arguments...]
check_no_typed_input() {
  run in_ui_script "$@" <<< "Typed by the user"

  assert_success
  assert_output ""
  assert_equal "$(< received)" ""
}

bats_test_function --description "ui_run_transmitter gives the transmitter no input of the terminal" \
  -- check_no_typed_input ui_run_transmitter receiving_transmitter
bats_test_function --description "ui_run_transmitter_with_input gives the feeding command no input of the terminal" \
  -- check_no_typed_input ui_run_transmitter_with_input cat -- receiving_transmitter

@test "ui_run_transmitter_with_input feeds the transmitter with the output of the command" {
  run in_ui_script ui_run_transmitter_with_input printf '%s\n' "first sample" second -- \
    receiving_transmitter --mode test

  assert_success
  assert_output ""
  assert_window_count 0
  assert_command 2 -n receiving_transmitter --freq 434.0e6 --mode test
  assert_equal "$(< received)" $'first sample\nsecond'
}

# Feeding command of two programs: feed_through_pipe
feed_through_pipe() {
  idle | idle
}

# The feeding command ends with the transmission, or teardown finds it: check_ended_feeding_command <command>
check_ended_feeding_command() {
  answer stop

  run in_ui_script ui_run_transmitter_with_input "$1" -- transmitter

  assert_success
  assert_output ""
  assert_window_count 1
}

bats_test_function --description "ui_run_transmitter_with_input ends the feeding command with the transmission" \
  -- check_ended_feeding_command idle
bats_test_function --description "ui_run_transmitter_with_input ends every program of the feeding command" \
  -- check_ended_feeding_command feed_through_pipe

@test "ui_run_transmitter_with_input reports a failed feeding command behind the error of the transmitter" {
  feed() {
    echo "video.ts: No such file or directory" >&2
    return 1
  }
  transmitter() {
    cat > /dev/null
    echo "[ERROR] transmitter: The input is empty!" >&2
    return 1
  }
  answer ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 1 --title "Error!" --msgbox -- \
    $'[ERROR] transmitter: The input is empty!\nvideo.ts: No such file or directory' 9 78
  assert_window_count 1
}

@test "ui_run_transmitter_with_input reports no feeding command that fails on the end of the transmitter" {
  transmitter() {
    wait_for_window 1
    echo "[ERROR] transmitter: The clock is lost!" >&2
    return 1
  }
  # The terminal takes its time: a feeding command that met a closed output would have failed by then
  stty() {
    sleep 0.2
  }
  answer wait ok

  run in_ui_script ui_run_transmitter_with_input feed_until_closed -- transmitter

  assert_window 2 --title "Error!" --msgbox -- "[ERROR] transmitter: The clock is lost!" 8 78
  assert_window_count 2
  assert_events "The feeding command met its closed output"
}

@test "ui_run_transmitter_with_input shows the warnings of the feeding command behind those of the transmitter" {
  feed() {
    echo "WARNING: Failed to set center freq." >&2
    echo "Tuned to 434000000 Hz." >&2
    idle
  }
  transmitter() {
    echo "[WARNING] transmitter: The input is clipped!" >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 2 --title "Warning!" --msgbox -- \
    $'[WARNING] transmitter: The input is clipped!\nWARNING: Failed to set center freq.' 9 78
  assert_window_count 2
}

@test "a transmission shows no warning of the feeding command of an earlier one" {
  feed() {
    echo "WARNING: Failed to set center freq." >&2
    idle
  }
  transmit_twice() {
    ui_run_transmitter_with_input feed -- transmitter
    ui_run_transmitter transmitter
  }
  answer stop ok stop

  run in_ui_script transmit_twice

  assert_success
  assert_output ""
  assert_window 2 --title "Warning!" --msgbox -- "WARNING: Failed to set center freq." 8 78
  assert_window 3 "${TRANSMISSION_WINDOW[@]}"
  assert_window_count 3
}

# The last ten warnings of a stopped command are shown, also with a byte that is no text in the locale of the
# session: check_shown_warnings <format of a warning> <function> [arguments...]
check_shown_warnings() {
  local warning_format=$1
  shift

  LC_ALL=C.UTF-8
  warn() {
    # shellcheck disable=SC2059 # The format is the parameter of the test
    printf "$warning_format" {1..12} >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script "$@"

  assert_output ""
  # shellcheck disable=SC2059
  assert_window 2 --title "Warning!" --msgbox -- "$(printf "$warning_format" {3..12})" 17 78
  assert_window_count 2
}

bats_test_function --description "ui_run_transmitter shows the last ten warnings of the stopped transmitter" \
  -- check_shown_warnings '[WARNING] transmitter: Underrun %d of caf\xe9.wav!\n' ui_run_transmitter warn
bats_test_function --description "ui_run_transmitter_with_input shows the last ten warnings of the feeding command" \
  -- check_shown_warnings 'WARNING: Lost %d samples of caf\xe9.iq!\n' ui_run_transmitter_with_input warn -- transmitter
bats_test_function --description "ui_run_command shows the last ten warnings of the stopped command" \
  -- check_shown_warnings 'WARNING: Lost %d samples of caf\xe9.iq!\n' ui_run_command "Record" "Recording" warn

# A command that fails at its start is reported at once, without a window that shows its run:
# check_failed_start <output of the command> <report> <height of the window> <function> [arguments...]
check_failed_start() {
  local command_output=$1
  local report=$2
  local height=$3
  shift 3

  failing_command() {
    printf '%s' "$command_output" >&2
    return 3
  }
  failing_pipe() {
    failing_command | cat
  }
  answer ok

  run in_ui_script "$@"

  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "$report" "$height" 78
  assert_window_count 1
  assert_equal "$(< terminal)" ""
}

# Add the tests of a function of the library with a command that fails at its start:
# add_failed_start_tests <function> [arguments...]
add_failed_start_tests() {
  bats_test_function --description "$1 reports the last ten lines of a command that fails at its start" \
    -- check_failed_start "$(printf '[ERROR] Problem %d\n' {1..12})" "$(printf '[ERROR] Problem %d\n' {3..12})" 17 "$@"
  bats_test_function --description "$1 reports the exit status of a command that fails at its start without a line" \
    -- check_failed_start "" "failing_command ended with status 3!" 8 "$@"
}

add_failed_start_tests ui_run_transmitter failing_command
add_failed_start_tests ui_run_transmitter_with_input failing_command -- receiving_transmitter
add_failed_start_tests ui_prepare "Preparing the picture" failing_command
add_failed_start_tests ui_run_command "Record" "Recording" failing_command
bats_test_function --description "ui_run_transmitter_with_input reports a feeding command whose first program fails" \
  -- check_failed_start "No supported devices found." "No supported devices found." 8 \
  ui_run_transmitter_with_input failing_pipe -- receiving_transmitter

@test "ui_prepare runs a quick command with its arguments, without a window" {
  prepare() {
    printf '%s\n' "$@" > arguments
    echo "Converted."
  }

  run in_ui_script ui_prepare "Preparing the picture" prepare "My picture.jpg" 320x256

  assert_success
  assert_output ""
  assert_window_count 0
  assert_equal "$(< terminal)" ""
  assert_equal "$(< arguments)" $'My picture.jpg\n320x256'
}

@test "ui_prepare shows a command that takes long until it has ended" {
  answer wait

  run in_ui_script ui_prepare "Preparing the picture" wait_for_window 1

  assert_success
  assert_output ""
  assert_window 1 --title "Transmit Test on 434.0 MHz" --ok-button "Stop" --msgbox "Preparing the picture" 8 78
  assert_window_count 1
}

# ui_prepare fails when its command fails or is stopped: check_failed_preparation <answer> <command>
check_failed_preparation() {
  answer "$1"

  run in_ui_script ui_prepare "Preparing the picture" "$2"

  assert_failure 1
  assert_output ""
  assert_window_count 1
}

bats_test_function --description "ui_prepare fails when the command fails" -- check_failed_preparation ok false
bats_test_function --description "ui_prepare fails without a report when the user stops the command" \
  -- check_failed_preparation stop run_until_stopped

@test "ui_run_command shows the command until the user stops it" {
  record() {
    printf '%s\n' "$@" > arguments
    echo "Tuned to 434000000 Hz."
    run_until_stopped
  }
  answer stop

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record "My recording.iq"

  assert_success
  assert_output ""
  assert_window 1 --title "Record on 434.0 MHz" --ok-button "Stop" --msgbox "Recording" 8 78
  assert_window_count 1
  assert_equal "$(< arguments)" "My recording.iq"
}

@test "ui_run_command reports a command that ends by itself, also without a failure" {
  answer wait ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" wait_for_window 1

  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- "wait_for_window ended with status 0!" 8 78
  assert_window_count 2
}
