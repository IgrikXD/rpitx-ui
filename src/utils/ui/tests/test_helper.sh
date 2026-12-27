# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Shared part of the unit tests of the UI library: the library runs with stand-ins for whiptail, sudo, sleep, tput,
# stty and the transmitter, so a test needs no terminal, no root rights and no hardware. A test queues the answers
# of the user, calls the library through `run`, and checks the windows that the library showed, the commands that
# it ran with root rights and what it did to the terminal.
#
# A stand-in is a function of the name of its program: a program that the library starts to use needs one here, or
# the real program runs. A stand-in or a job of a test that goes on running does so through `idle` or
# `run_until_stopped`, the only processes that `teardown` finds and ends, or through `feed_until_closed`, which ends
# by itself. This file sets every test up and ends it; a test file that needs more defines its own `setup`, which
# calls `set_up_test` first.

bats_require_minimum_version 1.11.0
bats_load_library bats-support
bats_load_library bats-assert

# Time that a test gets, in seconds: a test that hangs fails
export BATS_TEST_TIMEOUT=20

source "$BATS_TEST_DIRNAME/../ui.sh"

# Prepare a test: the records of the stand-ins and the settings that keep the library off the machine: set_up_test
set_up_test() {
  # The texts of the tools and the order of the files of a menu do not depend on the locale of the session
  export LC_ALL=C
  # The temporary directory of a UI script lies in the directory of the test
  export TMPDIR=$BATS_TEST_TMPDIR
  # A file of the test has the same short path on every machine, for the texts that name it
  cd "$BATS_TEST_TMPDIR" || return
  unset RPITX_UI_FREQUENCY
  UI_CRYSTAL_ERROR_FILE="crystal-ppm"

  ANSWERS_FILE="$BATS_TEST_TMPDIR/answers"
  WINDOWS_FILE="$BATS_TEST_TMPDIR/windows"
  COMMANDS_FILE="$BATS_TEST_TMPDIR/commands"
  TERMINAL_FILE="$BATS_TEST_TMPDIR/terminal"
  : > "$ANSWERS_FILE"
  : > "$WINDOWS_FILE"
  : > "$COMMANDS_FILE"
  : > "$TERMINAL_FILE"
  TERMINAL_ROWS=24
}

# Set a test up: setup
setup() {
  set_up_test
}

# End a test, which fails when an `idle` of it still runs or an answer is left in the queue; bats prints the records
# for a failed test: teardown
teardown() {
  local left_processes
  local failed=0

  echo "Output of the last call: $output"
  echo "Windows:"
  cat "$WINDOWS_FILE"
  echo "Commands with root rights:"
  cat "$COMMANDS_FILE"
  mapfile -t left_processes < <(pgrep -f "^$BATS_TEST_TMPDIR/idle")
  if ((${#left_processes[@]} > 0)); then
    kill -KILL "${left_processes[@]}"
    echo "The test left ${#left_processes[@]} process(es) running!"
    failed=1
  fi
  if [ -s "$ANSWERS_FILE" ]; then
    echo "No window took the answer(s): $(tr '\n' ' ' < "$ANSWERS_FILE")"
    failed=1
  fi
  # bats goes on behind a failed command of teardown: its status has to tell what was found
  return "$failed"
}

# Run a function of the library in a UI script that has started: in_ui_script <function> [arguments...]
in_ui_script() {
  ui_start "Test" "Test mode"
  "$@"
}

# Print the value that a UI script finds in a variable of the library: print_library_variable <variable>
print_library_variable() {
  bash -c 'source "$1" && echo "${!2}"' bash "$BATS_TEST_DIRNAME/../ui.sh" "$1"
}

# Skip a test whose locale the machine does not have: require_locale <locale>
require_locale() {
  if [ "$(LC_ALL=$1 locale charmap 2> /dev/null)" != "UTF-8" ]; then
    skip "The locale $1 is not installed"
  fi
}

# Queue the answers of the user to the next windows, see whiptail: answer <answer>...
answer() {
  printf '%s\n' "$@" >> "$ANSWERS_FILE"
}

# Check the command line of a window by its number in the order of the windows: assert_window <number> <argument>...
assert_window() {
  local number=$1
  shift

  assert_equal "$(sed -n "${number}p" "$WINDOWS_FILE")" "${*@Q}"
}

# Check the number of windows that the library showed: assert_window_count <number>
assert_window_count() {
  assert_equal "$(wc -l < "$WINDOWS_FILE")" "$1"
}

# Check the command line of a command that the library ran with root rights, by its number in their order:
# assert_command <number> <argument>...
assert_command() {
  local number=$1
  shift

  assert_equal "$(sed -n "${number}p" "$COMMANDS_FILE")" "${*@Q}"
}

# Check the number of commands that the library ran with root rights: assert_command_count <number>
assert_command_count() {
  assert_equal "$(wc -l < "$COMMANDS_FILE")" "$1"
}

# Wait until a signal ends the process, a minute at most; the command line names the directory of the test, so that
# teardown finds a process that a test left running, and no output of the test stays open: idle
idle() {
  exec -a "$BATS_TEST_TMPDIR/idle" sleep 60 > /dev/null 2>&1 3>&-
}

# Run until SIGTERM arrives, as a transmitter does; a further SIGTERM does it no harm: run_until_stopped
run_until_stopped() {
  local idle_process

  trap 'kill "$idle_process"' TERM
  idle &
  idle_process=$!
  wait "$idle_process"
  trap '' TERM
}

# Feed a job as a program does that SIGTERM does not end while it writes: until nobody reads its output any more,
# five seconds at most. It then notes that in a file and fails with a line on its standard error:
# feed_until_closed <file of the note>
feed_until_closed() {
  local round

  trap '' TERM PIPE
  for ((round = 0; round < 100; round++)); do
    if ! echo "sample" 2> /dev/null; then
      echo "The feeding command met its closed output" >> "$1"
      echo "Error writing trailer: Broken pipe" >&2
      return 1
    fi
    sleep 0.05
  done
}

# Wait until a command succeeds, ten seconds at most: wait_until <command> [arguments...]
wait_until() {
  local checks=0

  until "$@"; do
    if ((++checks > 200)); then
      return 1
    fi
    sleep 0.05
  done
}

# Tell whether the library has shown a number of windows: has_shown_windows <number>
has_shown_windows() {
  [ "$(wc -l < "$WINDOWS_FILE")" -ge "$1" ]
}

# Wait until the library has shown a number of windows: wait_for_window <number>
wait_for_window() {
  wait_until has_shown_windows "$1"
}

# Stand-in for whiptail: records its command line and answers as the next queued answer says: "cancel" - the user
# leaves the window with its Cancel button; "wait" - the user does not close the window, which is the window of a job
# that the library closes; any other text - the user presses the OK button, in a menu or an input box after choosing
# or entering the text. Without an answer the user leaves the window with Esc. The wait window of a stopped job
# stays until its input ends.
whiptail() {
  local answer
  local answered=true

  if [[ " $* " == *" --gauge "* ]]; then
    printf '%s\n' "${*@Q}" >> "$WINDOWS_FILE"
    cat > /dev/null
    return 0
  fi
  # The answer leaves the queue before the window is recorded: a job that ends on the record gets its window closed
  IFS= read -r answer < "$ANSWERS_FILE" || answered=false
  sed -i 1d "$ANSWERS_FILE"
  printf '%s\n' "${*@Q}" >> "$WINDOWS_FILE"
  if [ "$answered" = false ]; then
    return 255
  fi
  case "$answer" in
    cancel) return 1 ;;
    wait) idle ;;
    *)
      # Only a menu and an input box print an answer
      if [[ " $* " == *" --menu "* || " $* " == *" --inputbox "* ]]; then
        printf '%s' "$answer" >&2
      fi
      ;;
  esac
}

# Stand-in for sudo: records its command line and runs the command as the user of the test
sudo() {
  printf '%s\n' "${*@Q}" >> "$COMMANDS_FILE"
  if [ "$1" = "-n" ]; then
    shift
  fi
  "$@"
}

# Stand-in for sleep: a wait of the shell itself. bats sets an EXIT trap, with which bash loses a SIGTERM to a
# program that it has just started in the background: a timer of the library would run its whole time
sleep() {
  read -r -t "$1" <> <(:) || true
}

# Stand-in for tput: a terminal of TERMINAL_ROWS rows; the other calls are recorded
tput() {
  if [ "$1" = "lines" ]; then
    echo "$TERMINAL_ROWS"
  else
    echo "tput $*" >> "$TERMINAL_FILE"
  fi
}

# Stand-in for stty: prints the settings of the terminal when asked for them; the other calls are recorded
stty() {
  if [ "$1" = "-g" ]; then
    echo "terminal-settings"
  else
    echo "stty $*" >> "$TERMINAL_FILE"
  fi
}

# Stand-in for a transmitter, which transmits until it is stopped; a test with another transmitter defines the
# function anew
transmitter() {
  run_until_stopped
}
