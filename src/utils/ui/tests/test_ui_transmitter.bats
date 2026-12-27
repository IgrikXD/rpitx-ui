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

@test "ui_run_transmitter shows the transmission until the user stops it and waits for the end of the transmitter" {
  transmitter() {
    run_until_stopped
    sleep 0.2
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }
  answer stop

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
}

@test "ui_run_transmitter reports no failure of a transmitter that the stop signal ends" {
  transmitter() {
    idle
  }
  answer stop

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window_count 1
}

@test "ui_run_transmitter stops the transmitter when the user leaves the window with Esc" {
  transmitter() {
    run_until_stopped
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }

  run in_ui_script ui_run_transmitter transmitter

  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window_count 1
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
}

@test "ui_run_transmitter shows the wait for a transmitter that takes long to stop" {
  transmitter() {
    run_until_stopped
    wait_for_window 2
  }
  answer stop

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window 2 --title "Transmit Test on 434.0 MHz" --gauge "Stopping..." 7 78 0
  assert_window_count 2
}

@test "ui_run_transmitter goes on only when the wait for a stopped transmitter has left the terminal" {
  whiptail() {
    if [[ " $* " == *" --gauge "* ]]; then
      echo "Wait for the transmitter" >> "$WINDOWS_FILE"
      cat > /dev/null
      sleep 0.2
      echo "The wait window closed" >> "$BATS_TEST_TMPDIR/order"
    else
      echo "Transmission that the user stops at once" >> "$WINDOWS_FILE"
    fi
  }
  transmitter() {
    run_until_stopped
    wait_for_window 2
  }
  transmit() {
    ui_run_transmitter transmitter
    echo "The UI script went on" >> "$BATS_TEST_TMPDIR/order"
  }

  run in_ui_script transmit

  assert_success
  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/order")" $'The wait window closed\nThe UI script went on'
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
  assert_equal "$(< "$TERMINAL_FILE")" $'stty terminal-settings\ntput sgr0\ntput cnorm\ntput rmcup'
}

@test "ui_run_transmitter shows the warnings of the stopped transmitter" {
  transmitter() {
    echo "[WARNING] transmitter: The audio is clipped!" >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 2 --title "Warning!" --msgbox -- "[WARNING] transmitter: The audio is clipped!" 8 78
  assert_window_count 2
}

@test "ui_run_transmitter names the window of a report with an error Error!" {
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

@test "ui_run_transmitter shows only the lines of the transmitter itself and of sudo" {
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

@test "ui_run_transmitter shows the last ten lines of a longer report" {
  transmitter() {
    printf '[WARNING] transmitter: Underrun %d!\n' {1..12} >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter transmitter

  assert_window 2 --title "Warning!" --msgbox -- "$(printf '[WARNING] transmitter: Underrun %d!\n' {3..12})" 17 78
  assert_window_count 2
}

@test "ui_run_transmitter_with_input shows a report with bytes that are no text in the locale of the session" {
  require_locale C.UTF-8
  LC_ALL=C.UTF-8
  feed() {
    printf 'WARNING: The file caf\xe9.iq is damaged!\n' >&2
    idle
  }
  transmitter() {
    printf '[WARNING] transmitter: The file caf\xe9.wav is clipped!\n' >&2
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 2 --title "Warning!" --msgbox -- \
    $'[WARNING] transmitter: The file caf\xe9.wav is clipped!\nWARNING: The file caf\xe9.iq is damaged!' 9 78
  assert_window_count 2
}

@test "ui_run_transmitter shows the error of a transmitter that refuses to start, and no window of a transmission" {
  transmitter() {
    echo "[ERROR] transmitter: Another transmitter is active!" >&2
    return 1
  }
  answer ok

  run in_ui_script ui_run_transmitter transmitter

  assert_success
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "[ERROR] transmitter: Another transmitter is active!" 8 78
  assert_window_count 1
  # No window of a transmission was opened and closed again
  assert_equal "$(< "$TERMINAL_FILE")" ""
}

@test "ui_run_transmitter reports the exit status of a transmitter that fails without an error" {
  transmitter() {
    return 3
  }
  answer ok

  run in_ui_script ui_run_transmitter transmitter

  assert_window 1 --title "Error!" --msgbox -- "transmitter ended with status 3!" 8 78
  assert_window_count 1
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

@test "ui_run_transmitter starts no transmitter without root rights" {
  sudo() {
    echo "sudo $*" >> "$COMMANDS_FILE"
    return 1
  }
  answer ok

  run in_ui_script ui_run_transmitter transmitter

  assert_failure 1
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "Root rights are needed to transmit!" 8 78
  assert_window_count 1
  assert_equal "$(< "$COMMANDS_FILE")" "sudo true"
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

@test "ui_run_transmitter gives the transmitter no input of the terminal" {
  transmitter() {
    cat > "$BATS_TEST_TMPDIR/received"
  }

  run in_ui_script ui_run_transmitter transmitter <<< "Typed by the user"

  assert_success
  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/received")" ""
}

@test "ui_run_transmitter_with_input gives the feeding command no input of the terminal" {
  feed() {
    cat
  }
  transmitter() {
    cat > "$BATS_TEST_TMPDIR/received"
  }

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter <<< "Typed by the user"

  assert_success
  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/received")" ""
}

@test "ui_run_transmitter_with_input feeds the transmitter with the output of the command" {
  feed() {
    printf '%s\n' "$@"
  }
  transmitter() {
    cat > "$BATS_TEST_TMPDIR/received"
  }

  run in_ui_script ui_run_transmitter_with_input feed "first sample" second -- transmitter --mode test

  assert_success
  assert_output ""
  assert_window_count 0
  assert_command 2 -n transmitter --freq 434.0e6 --mode test
  assert_equal "$(< "$BATS_TEST_TMPDIR/received")" $'first sample\nsecond'
}

@test "ui_run_transmitter_with_input ends the feeding command with the transmission" {
  feed() {
    idle
  }
  answer stop

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_success
  assert_output ""
  assert_window 1 "${TRANSMISSION_WINDOW[@]}"
  assert_window_count 1
}

@test "ui_run_transmitter_with_input ends the programs of a feeding command with the transmission" {
  feed() {
    idle | idle
  }
  answer stop

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_success
  assert_output ""
  assert_window_count 1
}

@test "ui_run_transmitter_with_input shows the last ten warnings of the feeding command behind the transmitter's" {
  feed() {
    printf 'WARNING: Lost %d samples.\n' {1..12} >&2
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
    "[WARNING] transmitter: The input is clipped!"$'\n'"$(printf 'WARNING: Lost %d samples.\n' {3..12})" 18 78
  assert_window_count 2
}

@test "ui_run_transmitter_with_input reports the last ten lines of a feeding command that fails" {
  feed() {
    printf 'Stream %d of video.ts cannot be read\n' {1..12} >&2
    return 1
  }
  transmitter() {
    cat > /dev/null
  }
  answer ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 1 --title "Error!" --msgbox -- "$(printf 'Stream %d of video.ts cannot be read\n' {3..12})" 17 78
  assert_window_count 1
}

@test "ui_run_transmitter_with_input reports a feeding command whose first program fails" {
  receive() {
    echo "No supported devices found." >&2
    return 1
  }
  feed() {
    receive | cat
  }
  transmitter() {
    cat > /dev/null
  }
  answer ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 1 --title "Error!" --msgbox -- "No supported devices found." 8 78
  assert_window_count 1
}

@test "ui_run_transmitter_with_input reports the exit status of a feeding command that fails without a line" {
  feed() {
    return 4
  }
  transmitter() {
    cat > /dev/null
  }
  answer ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 1 --title "Error!" --msgbox -- "feed ended with status 4!" 8 78
  assert_window_count 1
}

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

@test "ui_run_transmitter_with_input reports no feeding command whose output the transmitter closed" {
  feed() {
    while echo "sample"; do
      :
    done
  }
  transmitter() {
    echo "[ERROR] transmitter: Another transmitter is active!" >&2
    return 1
  }
  answer ok

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 1 --title "Error!" --msgbox -- "[ERROR] transmitter: Another transmitter is active!" 8 78
  assert_window_count 1
}

@test "ui_run_transmitter_with_input reports no feeding command that fails on the end of the transmitter" {
  feed() {
    feed_until_closed "$BATS_TEST_TMPDIR/feed"
  }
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

  run in_ui_script ui_run_transmitter_with_input feed -- transmitter

  assert_window 2 --title "Error!" --msgbox -- "[ERROR] transmitter: The clock is lost!" 8 78
  assert_window_count 2
  assert_equal "$(< "$BATS_TEST_TMPDIR/feed")" "The feeding command met its closed output"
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

@test "ui_prepare runs a quick command with its arguments, without a window" {
  prepare() {
    printf '%s\n' "$@" > "$BATS_TEST_TMPDIR/arguments"
    echo "Converted."
  }

  run in_ui_script ui_prepare "Preparing the picture" prepare "My picture.jpg" 320x256

  assert_success
  assert_output ""
  assert_window_count 0
  assert_equal "$(< "$TERMINAL_FILE")" ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/arguments")" $'My picture.jpg\n320x256'
}

@test "ui_prepare shows a command that takes long until it has ended" {
  prepare() {
    wait_for_window 1
  }
  answer wait

  run in_ui_script ui_prepare "Preparing the picture" prepare

  assert_success
  assert_output ""
  assert_window 1 --title "Transmit Test on 434.0 MHz" --ok-button "Stop" --msgbox "Preparing the picture" 8 78
  assert_window_count 1
}

@test "ui_prepare fails without a report when the user stops the command" {
  prepare() {
    echo "Converting..."
    run_until_stopped
  }
  answer stop

  run in_ui_script ui_prepare "Preparing the picture" prepare

  assert_failure 1
  assert_output ""
  assert_window_count 1
}

@test "ui_prepare reports the last ten lines of a command that fails" {
  prepare() {
    printf 'convert: Problem %d\n' {1..12}
    return 1
  }
  answer ok

  run in_ui_script ui_prepare "Preparing the picture" prepare

  assert_failure 1
  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "$(printf 'convert: Problem %d\n' {3..12})" 17 78
  assert_window_count 1
}

@test "ui_prepare reports the exit status of a command that fails without a line" {
  prepare() {
    return 2
  }
  answer ok

  run in_ui_script ui_prepare "Preparing the picture" prepare

  assert_failure 1
  assert_window 1 --title "Error!" --msgbox -- "prepare ended with status 2!" 8 78
  assert_window_count 1
}

@test "ui_run_command shows the command until the user stops it" {
  record() {
    printf '%s\n' "$@" > "$BATS_TEST_TMPDIR/arguments"
    echo "Tuned to 434000000 Hz."
    run_until_stopped
  }
  answer stop

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record "My recording.iq"

  assert_success
  assert_output ""
  assert_window 1 --title "Record on 434.0 MHz" --ok-button "Stop" --msgbox "Recording" 8 78
  assert_window_count 1
  assert_equal "$(< "$BATS_TEST_TMPDIR/arguments")" "My recording.iq"
}

@test "ui_run_command shows the last ten warnings of the stopped command" {
  record() {
    printf 'WARNING: Lost %d samples.\n' {1..12}
    echo "Tuned to 434000000 Hz."
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record

  assert_success
  assert_output ""
  assert_window 2 --title "Warning!" --msgbox -- "$(printf 'WARNING: Lost %d samples.\n' {3..12})" 17 78
  assert_window_count 2
}

@test "ui_run_command shows a warning with bytes that are no text in the locale of the session" {
  require_locale C.UTF-8
  LC_ALL=C.UTF-8
  record() {
    printf 'WARNING: The file caf\xe9.iq is damaged!\n'
    run_until_stopped
  }
  answer stop ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record

  assert_window 2 --title "Warning!" --msgbox -- $'WARNING: The file caf\xe9.iq is damaged!' 8 78
  assert_window_count 2
}

@test "ui_run_command reports the last lines of a command that ends by itself" {
  record() {
    wait_for_window 1
    echo "Tuned to 434000000 Hz."
    echo "Short write, samples lost, exiting!"
  }
  answer wait ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record

  assert_output ""
  assert_window 2 --title "Error!" --msgbox -- $'Tuned to 434000000 Hz.\nShort write, samples lost, exiting!' 9 78
  assert_window_count 2
}

@test "ui_run_command reports the exit status of a command that ends by itself without a line" {
  record() {
    wait_for_window 1
  }
  answer wait ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record

  assert_window 2 --title "Error!" --msgbox -- "record ended with status 0!" 8 78
  assert_window_count 2
}

@test "ui_run_command reports a command that refuses to start, without its window" {
  record() {
    echo "No supported devices found."
    return 1
  }
  answer ok

  run in_ui_script ui_run_command "Record on 434.0 MHz" "Recording" record

  assert_output ""
  assert_window 1 --title "Error!" --msgbox -- "No supported devices found." 8 78
  assert_window_count 1
  assert_equal "$(< "$TERMINAL_FILE")" ""
}
