#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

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
  assert_equal "$(ls temporary)" ""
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

# bash also runs an EXIT trap in a process that a signal ends at its start
@test "ui_start sets no EXIT trap" {
  run in_ui_script trap -p EXIT

  assert_success
  assert_output ""
}

@test "ui_start ends a UI script that cannot make the directory of its temporary files" {
  export TMPDIR="$BATS_TEST_TMPDIR/missing"

  run start_ui_script

  assert_failure 1
}

@test "ui_finish shows the last window, removes the temporary files of the UI script and ends it" {
  finish_ui_script() {
    touch "$UI_TEMPORARY_DIRECTORY/file"
    ui_finish
    # shellcheck disable=SC2317 # Printed only by a UI script that ui_finish did not end
    echo "The UI script goes on"
  }
  answer ok

  run in_ui_script finish_ui_script

  assert_success
  assert_output ""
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

# Run a UI script in a process of its own, send it a signal once it has shown a number of windows, wait for its end
# and note that: end_by_signal <signal> <windows> <function> [arguments...]
end_by_signal() {
  local signal=$1
  local windows=$2
  local script_process status
  shift 2

  "$@" &
  script_process=$!
  # Read by a transmitter that sends the UI script a second signal
  echo "$script_process" > script-process
  wait_for_window "$windows"
  kill "-$signal" "$script_process"
  # Awaited by a transmitter that ends after the signal
  touch signal-sent
  wait "$script_process"
  status=$?
  echo "The UI script ended" >> events
  return "$status"
}

# Transmitter that sends the UI script a second signal while it ends: signalling_transmitter
signalling_transmitter() {
  report_start
  run_until_stopped
  kill -TERM "$(< script-process)"
  sleep 0.2
  echo "The transmitter ended" >> events
}

# Transmitter that loses the first stop signal, as sudo can at its start: inattentive_transmitter
inattentive_transmitter() {
  run_until_stopped
  slow_transmitter
}

# Transmission whose transmitter refuses the first stop signal, as sudo does for a moment of its start:
# transmit_with_refused_signal
transmit_with_refused_signal() {
  kill() {
    if [ "$1" = "-TERM" ] && [ ! -e refused ]; then
      touch refused
      return 1
    fi
    builtin kill "$@"
  }
  ui_run_transmitter slow_transmitter
}

# Transmission in a session with translated messages; the stand-in for kill gives none instead of a translated one:
# transmit_with_translated_messages
transmit_with_translated_messages() {
  LC_ALL=C.UTF-8
  kill() {
    if [ "$LC_ALL" = C ]; then
      builtin kill "$@"
    else
      builtin kill "$@" 2> /dev/null
    fi
  }
  ui_run_transmitter slow_transmitter
}

# A signal ends a transmitting UI script: the transmitter is stopped and waited for, the command that feeds it is
# ended, its window is closed and the temporary files are removed:
# check_transmission_ended_by <signal> <function> [arguments...]
check_transmission_ended_by() {
  answer wait

  run end_by_signal "$1" 1 in_ui_script "${@:2}"

  assert_failure 1
  assert_output ""
  assert_window_count 1
  assert_events "The transmitter ended" "The UI script ended"
  assert_restored_terminal
  assert_no_temporary_directory
}

for signal in INT TERM HUP; do
  bats_test_function --description "SIG$signal ends a UI script with its transmitter and its temporary files" \
    -- check_transmission_ended_by "$signal" ui_run_transmitter_with_input idle -- slow_transmitter
done
bats_test_function --description "a second signal does not interrupt the end of a UI script" \
  -- check_transmission_ended_by TERM ui_run_transmitter signalling_transmitter
bats_test_function --description "a signal ends a UI script with a transmitter that loses the first stop signal" \
  -- check_transmission_ended_by TERM ui_run_transmitter inattentive_transmitter
bats_test_function --description "a signal ends a UI script with a transmitter that refuses the first stop signal" \
  -- check_transmission_ended_by TERM transmit_with_refused_signal
bats_test_function --description "a signal ends a UI script in a session with translated messages" \
  -- check_transmission_ended_by TERM transmit_with_translated_messages
bats_test_function --description "a signal ends a UI script with the UI script that it runs and its transmitter" \
  -- check_transmission_ended_by TERM ui_run_script in_ui_script ui_run_transmitter slow_transmitter

# Feeding command whose program is a process of its own: feed_from_program
feed_from_program() {
  idle &
  wait "$!"
}

# Run a function of the library in which a signal arrives after the start of its first program, idle, ahead of the next
# command that matches a pattern: signal_at_start <pattern> <function> [arguments...]
signal_at_start() {
  local next_command=$1
  local last_process=$!
  shift

  set -o functrace
  trap '[[ "$!" = "$last_process" || "$BASH_COMMAND" != $next_command ]] || {
    trap - DEBUG
    wait_until pgrep -f "^$BATS_TEST_TMPDIR/idle" > /dev/null
    kill -TERM "$BASHPID"
  }' DEBUG
  "$@"
}

# A signal that arrives as a UI script starts a program ends that program too, which teardown would find:
# check_end_at_start <pattern of the next command> <function> [arguments...]
check_end_at_start() {
  run in_ui_script signal_at_start "$@"

  assert_failure 1
  assert_output ""
  assert_window_count 0
  assert_no_temporary_directory
}

bats_test_function --description "a signal at the start of a transmitter ends the UI script with it" \
  -- check_end_at_start "*" ui_run_transmitter idle
bats_test_function --description "a signal at the start of a feeding command ends the UI script with it" \
  -- check_end_at_start "*" ui_run_transmitter_with_input idle -- transmitter
bats_test_function --description "a signal between a feeding command and its transmitter ends the command" \
  -- check_end_at_start "sudo -n *" ui_run_transmitter_with_input feed_from_program -- transmitter
bats_test_function --description "a signal at the start of a preparation ends the UI script with it" \
  -- check_end_at_start "*" ui_prepare "Preparing the picture" idle
bats_test_function --description "a signal at the start of a command of the module ends the UI script with it" \
  -- check_end_at_start "*" ui_run_command "Record on 434.0 MHz" "Recording" idle
bats_test_function --description "a signal at the start of another UI script ends the UI script with it" \
  -- check_end_at_start "*" ui_run_script idle

@test "a signal that arrives as the library opens a window closes the window" {
  # The signal arrives between the start of the window and the next command of the library
  transmit_with_signal() {
    local script_process=$BASHPID
    local last_command=""

    set -o functrace
    trap '[[ "$BASHPID $last_command" != "$script_process whiptail "* ]] || {
      trap - DEBUG
      wait_for_window 1
      kill -TERM "$BASHPID"
    }
    last_command=$BASH_COMMAND' DEBUG
    ui_run_transmitter transmitter
  }
  answer wait

  run in_ui_script transmit_with_signal

  assert_failure 1
  assert_output ""
  assert_restored_terminal
}

@test "a signal that arrives as a substitution begins ends a UI script" {
  substitute_after_signal() {
    local script_process=$BASHPID

    # bash handles the signal that the first substitution sends as the second one begins; only bash 5.2 loses it
    # without the bracket in the command of the trap
    : "$(kill -TERM "$script_process")$(true)"
    echo "The UI script goes on"
  }

  run in_ui_script substitute_after_signal

  assert_failure 1
  assert_output ""
  assert_no_temporary_directory
}

# A signal during the wait for a stopped transmitter ends the UI script after all that it started, in the order of the
# events: check_end_during_wait <events> <function> [arguments...]
check_end_during_wait() {
  local expected_events=$1
  shift

  late_transmitter() {
    run_until_stopped
    # Later than the signal: a wait window that the signal itself closed would have noted its end before
    wait_until [ -e signal-sent ]
    sleep 0.5
    echo "The transmitter ended" >> events
  }
  answer stop

  run end_by_signal TERM 2 in_ui_script "$@"

  assert_failure 1
  assert_output ""
  assert_events "$expected_events"
  assert_restored_terminal
  assert_no_temporary_directory
}

bats_test_function --description "a signal during the wait for a stopped transmitter does not cut the wait short" \
  -- check_end_during_wait $'The transmitter ended\nThe wait window closed\nThe UI script ended' \
  ui_run_transmitter late_transmitter
bats_test_function --description "a signal during the wait for a stopped transmitter ends the feeding command last" \
  -- check_end_during_wait \
  $'The transmitter ended\nThe wait window closed\nThe feeding command met its closed output\nThe UI script ended' \
  ui_run_transmitter_with_input feed_until_closed -- late_transmitter

@test "a signal while the library closes a window does not leave the terminal to the window" {
  transmitter() {
    report_start
    wait_for_window 1
  }
  # The signal arrives as the library begins to restore the terminal
  stty() {
    if [ "$1" = "-g" ]; then
      echo "terminal-settings"
    elif [ ! -e signal-sent ]; then
      touch signal-sent
      kill -TERM "$BASHPID"
    else
      echo "stty $*" >> terminal
    fi
  }
  answer wait

  run in_ui_script ui_run_transmitter transmitter

  assert_failure 1
  assert_output ""
  assert_restored_terminal
}

# Transmission that the user stops and that takes long to stop, so every process of a transmission runs:
# stopped_transmission
stopped_transmission() {
  transmitter() {
    run_until_stopped
    wait_for_window 2
  }
  answer stop
  ui_run_transmitter_with_input idle -- transmitter
}

# Transmission that ends by itself: ended_transmission
ended_transmission() {
  transmitter() {
    report_start
    wait_for_window 1
  }
  answer wait
  ui_run_transmitter_with_input idle -- transmitter
}

# End a UI script after a job and note only the signals that it sends from then on:
# finish_after <function> [arguments...]
finish_after() {
  "$@"
  : > events
  kill() {
    echo "kill $*" >> events
    # As for a process that has ended
    echo "No such process" >&2
    return 1
  }
  answer ok
  ui_finish
}

# The end of a UI script signals no process of a job that has ended: the number of such a process may belong to
# another process by then: check_end_without_signals <function> [arguments...]
check_end_without_signals() {
  run in_ui_script finish_after "$@"

  assert_success
  assert_output ""
  assert_events
}

bats_test_function --description "the end of a UI script signals no process of a UI script that it ran" \
  -- check_end_without_signals ui_run_script true
bats_test_function --description "the end of a UI script signals no process of a transmission that the user stopped" \
  -- check_end_without_signals stopped_transmission
bats_test_function --description "the end of a UI script signals no process of a transmission that ended by itself" \
  -- check_end_without_signals ended_transmission

@test "ui_module_main shows the menu of a module that is started on its own until the user leaves it" {
  transmit() {
    echo "The module transmitted" >> events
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
  assert_events "The module transmitted"
  assert_no_temporary_directory
}

@test "ui_module_main transmits at once and ends when the starting UI script handed the shared settings over" {
  export RPITX_UI_FREQUENCY=145.5
  transmit() {
    echo "The module transmitted on $RPITX_UI_FREQUENCY MHz" >> events
  }

  run ui_module_main "Test" "Test mode" transmit

  assert_success
  assert_output ""
  assert_window_count 0
  assert_events "The module transmitted on 145.5 MHz"
  assert_no_temporary_directory
}

# The usage of the UI script of a module names its mode and its description:
# check_module_usage <function> [functions of the module...]
check_module_usage() {
  run "$1" "IQ" "IQ recordings" "${@:2}" --help

  assert_success
  assert_line --index 1 "User interface of the IQ mode of rpitx-ui: IQ recordings"
}

bats_test_function --description "ui_module_main names the mode and its description in the usage of the UI script" \
  -- check_module_usage ui_module_main true
bats_test_function --description "ui_module_menu names the mode and its description in the usage of the UI script" \
  -- check_module_usage ui_module_menu true true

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
    echo "The action got the entry $1" >> events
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
  assert_events "The action got the entry Play"
  assert_no_temporary_directory
}

@test "ui_module_menu shows only the rows of a module and no last window with the shared settings handed over" {
  export RPITX_UI_FREQUENCY=145.5
  set_rows() {
    UI_MODULE_ROWS=("Record" "Record the band" "Play" "Play a recording")
  }
  act() {
    echo "The action got the entry $1" >> events
  }
  answer "Record" cancel

  run ui_module_menu "IQ" "IQ recordings" set_rows act

  assert_success
  assert_output ""
  assert_window 1 --title "IQ on 145.5 MHz" --cancel-button "Back" --default-item "" --menu -- \
    "IQ recordings. Choose an action:" 10 78 2 "Record" "Record the band" "Play" "Play a recording"
  assert_window_count 2
  assert_events "The action got the entry Record"
  assert_no_temporary_directory
}
