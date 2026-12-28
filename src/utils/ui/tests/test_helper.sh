# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# Shared part of the unit tests of the UI library: the library runs with stand-ins for whiptail, sudo, sleep, tput,
# stty and the transmitter, so a test needs no terminal, no root rights and no hardware. A test queues the answers
# of the user, calls the library through `run`, and checks what the stand-ins recorded: the windows, the commands
# with root rights, the changes of the terminal and the events. The records are files of the directory of the test,
# in which every test runs.
#
# A stand-in is a function of the name of its program: a program that the library starts to use needs one here, or
# the real program runs. A stand-in or a job of a test that goes on running does so through `idle` or
# `run_until_stopped`, the only processes that `teardown` finds and ends, or through `wait_for_window` or
# `feed_until_closed`, which end by themselves.

bats_require_minimum_version 1.11.0
bats_load_library bats-support
bats_load_library bats-assert

# Time that a test gets, in seconds: a test that hangs fails
export BATS_TEST_TIMEOUT=20

source "$BATS_TEST_DIRNAME/../ui.sh"

# Set a test up: its directory with the empty records, and the settings that keep the library off the machine: setup
setup() {
  # The texts of the tools and the order of the files of a menu do not depend on the locale of the session
  export LC_ALL=C
  cd "$BATS_TEST_TMPDIR" || return
  touch answers windows commands terminal events
  # The files for transmission and the temporary files of a UI script
  mkdir files temporary
  export TMPDIR=$BATS_TEST_TMPDIR/temporary
  unset RPITX_UI_FREQUENCY
  UI_RESOURCES_LOCATION="files"
  UI_CRYSTAL_ERROR_FILE="crystal-ppm"
  TERMINAL_ROWS=24
  # The job of bats that keeps its time limit is no job of a UI script
  disown -a
  # Pipe into which nobody writes
  exec {SILENT_INPUT}<> <(:)
  # Stand-in for sleep: a wait of the shell itself. bats sets an EXIT trap, with which bash loses a SIGTERM to a
  # program that it has just started in the background: a timer of the library would run its whole time. Defined only
  # here, as bats uses sleep for its own time limit
  sleep() {
    # The time limit of bats does not end a UI script that ends its jobs, which ignores signals
    ((SECONDS <= BATS_TEST_TIMEOUT)) || exit 1
    read -r -t "$1" -u "$SILENT_INPUT" || true
  }
}

# End a test, which fails when an `idle` of it still runs or an answer is left in the queue; bats prints the records
# for a failed test: teardown
teardown() {
  local left_processes
  local failed=0

  echo "Output of the last call: $output"
  tail -n +1 answers windows commands terminal events
  mapfile -t left_processes < <(pgrep -f "^$BATS_TEST_TMPDIR/idle")
  if ((${#left_processes[@]} > 0)); then
    kill -KILL "${left_processes[@]}"
    echo "The test left ${#left_processes[@]} process(es) running!"
    failed=1
  fi
  if [ -s answers ]; then
    echo "No window took the answers that are left!"
    failed=1
  fi
  # bats goes on after a failed command of teardown: its status has to tell what was found
  return "$failed"
}

# Run a function in a UI script that has started: in_ui_script <function> [arguments...]
in_ui_script() {
  ui_start "Test" "Test mode"
  "$@"
}

# Print the value that a UI script finds in a variable of the library: print_library_variable <variable>
print_library_variable() {
  bash -c 'source "$1" && echo "${!2}"' bash "$BATS_TEST_DIRNAME/../ui.sh" "$1"
}

# Queue the answers of the user to the next windows, see whiptail: answer <answer>...
answer() {
  printf '%s\n' "$@" >> answers
}

# Check the command line of a window by its number in the order of the windows: assert_window <number> <argument>...
assert_window() {
  local number=$1
  shift

  assert_equal "$(sed -n "${number}p" windows)" "${*@Q}"
}

# Check the number of windows that the library showed: assert_window_count <number>
assert_window_count() {
  assert_equal "$(wc -l < windows)" "$1"
}

# Check the command line of a command that the library ran with root rights, by its number in their order:
# assert_command <number> <argument>...
assert_command() {
  local number=$1
  shift

  assert_equal "$(sed -n "${number}p" commands)" "${*@Q}"
}

# Check the number of commands that the library ran with root rights: assert_command_count <number>
assert_command_count() {
  assert_equal "$(wc -l < commands)" "$1"
}

# Check the events that the stand-ins and the test itself noted, in their order: assert_events <event>...
assert_events() {
  assert_equal "$(< events)" "$(printf '%s\n' "$@")"
}

# Check that the library restored the terminal once: assert_restored_terminal
assert_restored_terminal() {
  assert_equal "$(< terminal)" $'stty terminal-settings\ntput sgr0\ntput cnorm\ntput rmcup'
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
  # Ends with status 0 from here on, as a stopped transmitter does
  trap '' TERM
}

# Feed a transmitter as a program does that SIGTERM does not end while it writes: until nobody reads its output any
# more, ten seconds at most; it then notes that and fails: feed_until_closed
feed_until_closed() {
  local round

  trap '' TERM PIPE
  for ((round = 0; round < 200; round++)); do
    if ! echo "sample" 2> /dev/null; then
      echo "The feeding command met its closed output" >> events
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
  [ "$(wc -l < windows)" -ge "$1" ]
}

# Wait until the library has shown a number of windows: wait_for_window <number>
wait_for_window() {
  wait_until has_shown_windows "$1"
}

# Stand-in for whiptail: records its command line and answers as the next queued answer says: "cancel" - the user
# leaves the window with its Cancel button; "esc" - with Esc, as without an answer; "wait" - the user does not close
# the window, which is the window of a job that the library closes; any other text - the user presses the OK button,
# in a menu or an input box after choosing or entering the text. The wait window of a stopped job stays until its
# input ends, takes its time to leave the terminal and notes that.
whiptail() {
  local answer

  if [[ " $* " == *" --gauge "* ]]; then
    printf '%s\n' "${*@Q}" >> windows
    cat > /dev/null
    sleep 0.2
    echo "The wait window closed" >> events
    return
  fi
  # The answer leaves the queue first: a job may end once the window is recorded, and the library then ends this process
  IFS= read -r answer < answers || answer=esc
  sed -i 1d answers
  printf '%s\n' "${*@Q}" >> windows
  case "$answer" in
    cancel) return 1 ;;
    esc) return 255 ;;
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
  printf '%s\n' "${*@Q}" >> commands
  if [ "$1" = "-n" ]; then
    shift
  fi
  "$@"
}

# Stand-in for tput: a terminal of TERMINAL_ROWS rows; the other calls are recorded
tput() {
  if [ "$1" = "lines" ]; then
    echo "$TERMINAL_ROWS"
  else
    echo "tput $*" >> terminal
  fi
}

# Stand-in for stty: prints the settings of the terminal when asked for them; the other calls are recorded
stty() {
  if [ "$1" = "-g" ]; then
    echo "terminal-settings"
  else
    echo "stty $*" >> terminal
  fi
}

# Report the start of the transmission, as the transmitter does whose stand-in calls this: report_start
report_start() {
  echo "${FUNCNAME[1]}: transmission started."
}

# Stand-in for a transmitter, which transmits until it is stopped; a test with another transmitter defines the
# function anew
transmitter() {
  report_start
  run_until_stopped
}

# Stand-in for a transmitter that takes its time to end and notes its end
slow_transmitter() {
  report_start
  run_until_stopped
  sleep 0.2
  echo "The transmitter ended" >> events
}
