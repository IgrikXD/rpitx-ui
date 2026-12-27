#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Unit tests of the run of a UI script of the UI library: its start, its end by itself and by a signal, the run of
# another UI script and the menu of the UI script of a module.

source "$BATS_TEST_DIRNAME/test_helper.sh"

# Usage of the UI script of the tests
USAGE=$'Usage: test-ui [-h | --help]\nUser interface of the Test mode\n  -h, --help  Print this help message and exit'
# Menu rows of the shared settings of a UI script that is started on its own
SETTINGS_ROWS=(
  "Set output frequency" "Modify output frequency (actual 434.0 MHz)"
  "Set crystal error" "Modify crystal error (actual 0 ppm)"
)

# Check that no UI script left the directory of its temporary files: assert_no_temporary_directory
assert_no_temporary_directory() {
  assert_equal "$(find "$BATS_TEST_TMPDIR" -mindepth 1 -maxdepth 1 -type d)" ""
}

# Start a UI script of the name test-ui and print the output frequency that it has and that it hands to the UI
# scripts it starts: start_ui_script [arguments...]
start_ui_script() {
  BASH_ARGV0="/usr/bin/test-ui"
  ui_start "Test" "User interface of the Test mode" "$@"
  echo "$RPITX_UI_FREQUENCY"
  printenv RPITX_UI_FREQUENCY
}

# ui_start prints the usage for a help option and ends the UI script: check_help_option <option>
check_help_option() {
  run start_ui_script "$1"

  assert_success
  assert_output "$USAGE"
  assert_no_temporary_directory
}

for option in -h --help; do
  bats_test_function --description "ui_start prints the usage of the UI script for '$option' and ends it" \
    -- check_help_option "$option"
done

@test "ui_start refuses an argument that is no help option" {
  run start_ui_script --frequency 145.5

  assert_failure 1
  assert_output "[ERROR] Unknown option: --frequency"$'\n'"$USAGE"
  assert_no_temporary_directory
}

@test "ui_start gives a UI script that is started on its own the output frequency 434.0 MHz" {
  run start_ui_script

  assert_success
  assert_output $'434.0\n434.0'
}

@test "ui_start takes the output frequency that the starting UI script handed over" {
  export RPITX_UI_FREQUENCY=145.5

  run start_ui_script

  assert_success
  assert_output $'145.5\n145.5'
}

# ui_start refuses a handed-over output frequency that is no frequency: check_refused_handed_over_frequency <frequency>
check_refused_handed_over_frequency() {
  export RPITX_UI_FREQUENCY=$1

  run start_ui_script

  assert_failure 1
  assert_output "[ERROR] RPITX_UI_FREQUENCY must be a number of MHz with up to 6 decimals: '$1'"
  assert_no_temporary_directory
}

for frequency in "" "abc" "434.1234567" "434.0 MHz"; do
  bats_test_function --description "ui_start refuses the handed-over output frequency '$frequency'" \
    -- check_refused_handed_over_frequency "$frequency"
done

@test "ui_start sets no EXIT trap, which bash also runs in a process that a signal ends at its start" {
  print_exit_trap() {
    ui_start "Test" "User interface of the Test mode"
    trap -p EXIT
  }

  run print_exit_trap

  assert_success
  assert_output ""
}

@test "ui_start ends a UI script that cannot make the directory of its temporary files" {
  export TMPDIR="$BATS_TEST_TMPDIR/missing"

  run start_ui_script

  assert_failure 1
  refute_line "434.0"
}

@test "ui_finish shows the last window, removes the temporary files of the UI script and ends it" {
  finish_ui_script() {
    ui_start "Test" "User interface of the Test mode"
    touch "$UI_TEMPORARY_DIRECTORY/file"
    echo "$UI_TEMPORARY_DIRECTORY"
    ui_finish
    # shellcheck disable=SC2317 # Printed only by a UI script that ui_finish did not end
    echo "The UI script goes on"
  }
  answer ok

  run finish_ui_script

  assert_success
  assert_equal "${#lines[@]}" 1
  assert_equal "${output%/*}" "$BATS_TEST_TMPDIR"
  assert_window 1 --title "Bye bye" --msgbox -- "Thanks for using rpitx-ui!" 8 78
  assert_window_count 1
  assert_no_temporary_directory
}

@test "ui_run_script runs another UI script to its end, with the terminal as its input and the shared settings" {
  other_script() {
    cat
    printenv RPITX_UI_FREQUENCY
  }
  run_other_script() {
    ui_run_script other_script
    echo "The UI script goes on"
  }

  run in_ui_script run_other_script <<< "Typed by the user"

  assert_success
  assert_output $'Typed by the user\n434.0\nThe UI script goes on'
}

# Run a UI script in a process of its own, send it a signal once it has shown a number of windows and wait for its
# end: end_by_signal <signal> <windows> <function> [arguments...]
end_by_signal() {
  local signal=$1
  local windows=$2
  local script_process
  shift 2

  "$@" &
  script_process=$!
  wait_for_window "$windows"
  kill "-$signal" "$script_process"
  touch "$BATS_TEST_TMPDIR/signal-sent"
  wait "$script_process"
}

# A signal ends a transmitting UI script: the transmitter is stopped and waited for, the command that feeds it is
# ended, its window is closed and the temporary files are removed: check_transmission_ended_by <signal>
check_transmission_ended_by() {
  export RPITX_UI_FREQUENCY=434.0
  feed() {
    idle
  }
  transmitter() {
    run_until_stopped
    sleep 0.2
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }
  transmit() {
    ui_run_transmitter_with_input feed -- transmitter
  }
  answer wait

  run end_by_signal "$1" 1 ui_module_main "Test" "Test mode" transmit

  assert_failure 1
  assert_output ""
  assert_window_count 1
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
  assert_equal "$(< "$TERMINAL_FILE")" $'stty terminal-settings\ntput sgr0\ntput cnorm\ntput rmcup'
  assert_no_temporary_directory
}

for signal in INT TERM HUP; do
  bats_test_function --description "SIG$signal ends a UI script with its transmitter and its temporary files" \
    -- check_transmission_ended_by "$signal"
done

@test "a signal ends a UI script that waits for a stopped transmitter, once the transmitter has ended" {
  export RPITX_UI_FREQUENCY=434.0
  transmitter() {
    run_until_stopped
    # Ends only after the signal
    wait_until [ -e "$BATS_TEST_TMPDIR/signal-sent" ]
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }
  transmit() {
    ui_run_transmitter transmitter
  }
  answer stop

  run end_by_signal TERM 2 ui_module_main "Test" "Test mode" transmit

  assert_failure 1
  assert_output ""
  assert_window_count 2
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
  assert_no_temporary_directory
}

@test "a signal that ends a UI script waits for its stopped transmitter, closes the wait, ends the feeding command" {
  export RPITX_UI_FREQUENCY=434.0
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
  feed() {
    feed_until_closed "$BATS_TEST_TMPDIR/order"
  }
  transmitter() {
    run_until_stopped
    # Ends after the signal, later than a wait window would that the signal itself closed
    wait_until [ -e "$BATS_TEST_TMPDIR/signal-sent" ]
    sleep 0.5
    echo "The transmitter ended" >> "$BATS_TEST_TMPDIR/order"
  }
  transmit() {
    ui_run_transmitter_with_input feed -- transmitter
  }
  end_ui_script() {
    end_by_signal TERM 2 ui_module_main "Test" "Test mode" transmit
    echo "The UI script ended" >> "$BATS_TEST_TMPDIR/order"
  }

  run end_ui_script

  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/order")" "The transmitter ended
The wait window closed
The feeding command met its closed output
The UI script ended"
}

@test "a second signal does not interrupt the end of a UI script" {
  export RPITX_UI_FREQUENCY=434.0
  transmitter() {
    run_until_stopped
    touch "$BATS_TEST_TMPDIR/stopping"
    # Ends only after the second signal
    wait_until [ -e "$BATS_TEST_TMPDIR/second-signal" ]
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }
  transmit() {
    ui_run_transmitter transmitter
  }
  end_by_two_signals() {
    local script_process

    ui_module_main "Test" "Test mode" transmit &
    script_process=$!
    wait_for_window 1
    kill -TERM "$script_process"
    wait_until [ -e "$BATS_TEST_TMPDIR/stopping" ]
    kill -TERM "$script_process"
    touch "$BATS_TEST_TMPDIR/second-signal"
    wait "$script_process"
  }
  answer wait

  run end_by_two_signals

  assert_failure 1
  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
  assert_no_temporary_directory
}

@test "a signal that ends a UI script ends the UI script that it runs, with the transmitter of that one" {
  transmitter() {
    run_until_stopped
    sleep 0.2
    echo "ended" > "$BATS_TEST_TMPDIR/transmitter"
  }
  transmit() {
    ui_run_transmitter transmitter
  }
  module_script() {
    ui_module_main "Test" "Test mode" transmit
  }
  main_script() {
    ui_start "Main" "User interface of the main menu"
    ui_run_script module_script
    echo "The main menu goes on"
  }
  answer wait

  run end_by_signal TERM 1 main_script

  assert_failure 1
  assert_output ""
  assert_window_count 1
  assert_equal "$(< "$BATS_TEST_TMPDIR/transmitter")" "ended"
  assert_no_temporary_directory
}

# Jobs of a UI script that have ended when the script ends
other_ui_script() {
  ui_run_script true
}

stopped_transmission() {
  feed() {
    idle
  }
  answer stop
  ui_run_transmitter_with_input feed -- transmitter
}

slowly_stopped_transmission() {
  slow_transmitter() {
    run_until_stopped
    wait_for_window 2
  }
  answer stop
  ui_run_transmitter slow_transmitter
}

ended_transmission() {
  feed() {
    idle
  }
  beacon() {
    wait_for_window 1
  }
  answer wait
  ui_run_transmitter_with_input feed -- beacon
}

# Run a UI script that ends after a job and record the signals that it sends from then on: finish_after <job>
finish_after() {
  kill() {
    echo "kill $*" >> "$BATS_TEST_TMPDIR/signals"
    builtin kill "$@"
  }
  pkill() {
    echo "pkill $*" >> "$BATS_TEST_TMPDIR/signals"
    command pkill "$@"
  }

  ui_start "Test" "User interface of the Test mode"
  "$1"
  : > "$BATS_TEST_TMPDIR/signals"
  answer ok
  ui_finish
}

# The end of a UI script signals no process of a job that has ended: the number of such a process may belong to
# another process by then: check_end_without_signals <job>
check_end_without_signals() {
  run finish_after "$1"

  assert_success
  assert_output ""
  assert_equal "$(< "$BATS_TEST_TMPDIR/signals")" ""
}

bats_test_function --description "the end of a UI script signals no process of a UI script that it ran" \
  -- check_end_without_signals other_ui_script
bats_test_function --description "the end of a UI script signals no process of a transmission that the user stopped" \
  -- check_end_without_signals stopped_transmission
bats_test_function --description "the end of a UI script signals no process of a transmission that took long to stop" \
  -- check_end_without_signals slowly_stopped_transmission
bats_test_function --description "the end of a UI script signals no process of a transmission that ended by itself" \
  -- check_end_without_signals ended_transmission

@test "ui_module_main shows the menu of a module that is started on its own until the user leaves it" {
  transmit() {
    echo "transmission" >> "$BATS_TEST_TMPDIR/actions"
  }
  answer "Transmit" cancel ok

  run ui_module_main "Test" "Test mode" transmit

  assert_success
  assert_output ""
  assert_window 1 --title "Test on 434.0 MHz" --cancel-button "Exit" --default-item "" --menu -- \
    "Test mode. Choose an action:" 11 78 3 "Transmit" "Start the transmission" "${SETTINGS_ROWS[@]}"
  assert_window 2 --title "Test on 434.0 MHz" --cancel-button "Exit" --default-item "Transmit" --menu -- \
    "Test mode. Choose an action:" 11 78 3 "Transmit" "Start the transmission" "${SETTINGS_ROWS[@]}"
  assert_window 3 --title "Bye bye" --msgbox -- "Thanks for using rpitx-ui!" 8 78
  assert_window_count 3
  assert_equal "$(< "$BATS_TEST_TMPDIR/actions")" "transmission"
  assert_no_temporary_directory
}

@test "ui_module_main transmits at once and ends when the starting UI script handed the shared settings over" {
  export RPITX_UI_FREQUENCY=145.5
  transmit() {
    echo "transmission on $RPITX_UI_FREQUENCY MHz" >> "$BATS_TEST_TMPDIR/actions"
  }

  run ui_module_main "Test" "Test mode" transmit

  assert_success
  assert_output ""
  assert_window_count 0
  assert_equal "$(< "$BATS_TEST_TMPDIR/actions")" "transmission on 145.5 MHz"
  assert_no_temporary_directory
}

@test "ui_module_main names the mode and its description in the usage of the UI script" {
  describe_module() {
    BASH_ARGV0="/usr/bin/test-ui"
    ui_module_main "Test" "Test mode" true --help
  }

  run describe_module

  assert_success
  assert_line --index 1 "User interface of the Test mode of rpitx-ui: Test mode"
}

@test "ui_module_menu names the mode and its description in the usage of the UI script" {
  describe_module() {
    BASH_ARGV0="/usr/bin/test-ui"
    ui_module_menu "IQ" "IQ recordings" true true -h
  }

  run describe_module

  assert_success
  assert_line --index 1 "User interface of the IQ mode of rpitx-ui: IQ recordings"
}

@test "a shared setting that the user modified in the menu of a module applies to the next transmission" {
  transmit() {
    ui_run_transmitter transmitter
  }
  answer "Set output frequency" "145.5" "Transmit" stop cancel ok

  run ui_module_main "Test" "Test mode" transmit

  assert_success
  assert_output ""
  assert_window 3 --title "Test on 145.5 MHz" --cancel-button "Exit" --default-item "Set output frequency" --menu -- \
    "Test mode. Choose an action:" 11 78 3 "Transmit" "Start the transmission" \
    "Set output frequency" "Modify output frequency (actual 145.5 MHz)" \
    "Set crystal error" "Modify crystal error (actual 0 ppm)"
  assert_window 4 --title "Transmit Test on 145.5 MHz" --ok-button "Stop" --msgbox "Transmitting" 8 78
  assert_window_count 6
  assert_command 2 -n transmitter --freq 145.5e6
}

@test "ui_module_menu shows the rows of a module before the shared settings and hands the chosen entry to its action" {
  local played=0

  set_rows() {
    UI_MODULE_ROWS=("Record" "Record the band" "Play" "Play a recording (played $played times)")
  }
  act() {
    echo "$1" >> "$BATS_TEST_TMPDIR/actions"
    played=1
  }
  answer "Play" cancel ok

  run ui_module_menu "IQ" "IQ recordings" set_rows act

  assert_success
  assert_output ""
  assert_window 1 --title "IQ on 434.0 MHz" --cancel-button "Exit" --default-item "" --menu -- \
    "IQ recordings. Choose an action:" 12 78 4 \
    "Record" "Record the band" "Play" "Play a recording (played 0 times)" "${SETTINGS_ROWS[@]}"
  assert_window 2 --title "IQ on 434.0 MHz" --cancel-button "Exit" --default-item "Play" --menu -- \
    "IQ recordings. Choose an action:" 12 78 4 \
    "Record" "Record the band" "Play" "Play a recording (played 1 times)" "${SETTINGS_ROWS[@]}"
  assert_window 3 --title "Bye bye" --msgbox -- "Thanks for using rpitx-ui!" 8 78
  assert_window_count 3
  assert_equal "$(< "$BATS_TEST_TMPDIR/actions")" "Play"
  assert_no_temporary_directory
}

@test "ui_module_menu shows only the rows of a module and no last window with the shared settings handed over" {
  export RPITX_UI_FREQUENCY=145.5
  set_rows() {
    UI_MODULE_ROWS=("Record" "Record the band" "Play" "Play a recording")
  }
  act() {
    echo "$1" >> "$BATS_TEST_TMPDIR/actions"
  }
  answer "Record" cancel

  run ui_module_menu "IQ" "IQ recordings" set_rows act

  assert_success
  assert_output ""
  assert_window 1 --title "IQ on 145.5 MHz" --cancel-button "Back" --default-item "" --menu -- \
    "IQ recordings. Choose an action:" 10 78 2 "Record" "Record the band" "Play" "Play a recording"
  assert_window_count 2
  assert_equal "$(< "$BATS_TEST_TMPDIR/actions")" "Record"
  assert_no_temporary_directory
}
