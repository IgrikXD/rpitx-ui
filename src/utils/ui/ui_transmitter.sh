# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# Transmissions of the UI scripts: a transmitter runs as a process of its own until it ends or the user stops it,
# and what it reported is shown.

# Time after which a job that has neither ended nor reported its start gets a status window, in seconds
UI_START_CHECK_TIME=0.3
# Time that a stopped job gets to end before the wait for it is shown, in seconds
UI_STOP_WAIT_TIME=0.5
# Largest number of lines of a job that a window shows
UI_REPORT_LINES=10
# Text of the window of a running transmission; a mode that is silent for minutes names its schedule instead
UI_TRANSMISSION_TEXT="Transmitting"

# Processes of the running job and of the command that feeds it, and the input of the window that shows the wait for
# its end; empty without one. While a process starts, its variable holds "starting after <the process started before
# it>": a signal may arrive before the process is known
UI_JOB=""
UI_JOB_INPUT=""
UI_WAIT_WINDOW_INPUT=""
# Whether a status window of the job is open, which is then the last process that was started
UI_WINDOW_OPEN=false

# Wait for the end of a process for at most the given time and, when given, no longer than until another process ends;
# status 1 unless it ended first: _ui_wait_for_end <process> <seconds> [process]
_ui_wait_for_end() {
  local ended=""
  local timer

  sleep "$2" &
  timer=$!
  wait -n -p ended "$1" "$timer" "${@:3}" 2> /dev/null
  if [ "$ended" != "$timer" ]; then
    kill "$timer" 2> /dev/null
    wait "$timer" 2> /dev/null
  fi
  [ "$ended" = "$1" ]
}

# Restore the terminal, which a window that is killed does not do: _ui_restore_terminal
_ui_restore_terminal() {
  stty "$UI_TERMINAL_SETTINGS" 2> /dev/null
  tput sgr0 2> /dev/null
  tput cnorm 2> /dev/null
  tput rmcup 2> /dev/null
}

# Close the status window that the user has not closed: _ui_close_window
_ui_close_window() {
  # Only a window that still runs is waited for: bash loses the status of a process that ends as a signal arrives
  if kill "$!" 2> /dev/null; then
    wait "$!" 2> /dev/null
  fi
  _ui_restore_terminal
  UI_WINDOW_OPEN=false
}

# Signal a process until it has ended: a program that is just starting, such as sudo or rtl_sdr, can refuse the signal
# or lose it: _ui_end_process <process>
_ui_end_process() {
  while [[ "$(LC_ALL=C kill -TERM "$1" 2>&1)" != *"No such process"* ]]; do
    sleep 0.1
  done
}

# Close the window that shows the wait for the end of the job: _ui_close_wait_window
_ui_close_wait_window() {
  # The window, the last process that was started, closes when its input does; it is waited for as the status window
  exec {UI_WAIT_WINDOW_INPUT}>&-
  if kill -0 "$!" 2> /dev/null; then
    wait "$!" 2> /dev/null
  fi
  UI_WAIT_WINDOW_INPUT=""
}

# Stop the job and wait until it has ended, in a window when it takes long: _ui_stop_job <title>
_ui_stop_job() {
  # A job that had ended before is not stopped by the user
  if kill -TERM "$UI_JOB" 2> /dev/null; then
    UI_JOB_STOPPED=true
  fi
  if _ui_wait_for_end "$UI_JOB" "$UI_STOP_WAIT_TIME"; then
    return
  fi
  exec {UI_WAIT_WINDOW_INPUT}> >(whiptail --title "$1" --gauge "Stopping..." 7 "$UI_WINDOW_WIDTH" 0)
  _ui_end_process "$UI_JOB"
  _ui_close_wait_window
}

# Show a status window of the job while a process runs, the job itself or the one that waits for its start, or until
# the user stops the job; no window when the process has ended: _ui_show_status <title> <text> <process>
_ui_show_status() {
  local ended=""

  if ! kill -0 "$3" 2> /dev/null; then
    return
  fi
  # Noted first: a signal may arrive while the window starts
  UI_WINDOW_OPEN=true
  whiptail --title "$1" --ok-button "Stop" --msgbox "$2" "$((UI_FRAME_ROWS + $(_ui_count_text_rows "$2")))" \
    "$UI_WINDOW_WIDTH" &
  wait -n -p ended "$!" "$3" 2> /dev/null
  if [ "$ended" = "$!" ]; then
    UI_WINDOW_OPEN=false
    _ui_stop_job "$1"
  else
    _ui_close_window
  fi
}

# Show the status of the job until the job ends or the user stops it, and the wait for its start before that when a
# process is given that ends with the start; UI_JOB_STATUS gets the exit status of the job, UI_JOB_STOPPED tells
# whether the user stopped it: _ui_supervise_job <title> <text> [process]
_ui_supervise_job() {
  UI_JOB_STOPPED=false
  # A job that refuses to start gets no status window
  if ! _ui_wait_for_end "$UI_JOB" "$UI_START_CHECK_TIME" "${@:3}"; then
    UI_TERMINAL_SETTINGS=$(stty -g)
    _ui_show_status "$1" "Waiting for the start of the transmission" "$3"
    _ui_show_status "$1" "$2" "$UI_JOB"
  fi
  wait "$UI_JOB" 2> /dev/null
  UI_JOB_STATUS=$?
  UI_JOB=""
}

# Stop the command that fed the job and wait for its end; UI_JOB_INPUT_STATUS gets its exit status when it failed
# by itself, else 0: _ui_end_job_input
_ui_end_job_input() {
  UI_JOB_INPUT_STATUS=0
  # The output of the command is open until this look: a command that has ended did so by itself
  if [ -n "$UI_JOB_INPUT" ] && ! kill -0 "$UI_JOB_INPUT" 2> /dev/null; then
    wait "$UI_JOB_INPUT" 2> /dev/null
    UI_JOB_INPUT_STATUS=$?
    UI_JOB_INPUT=""
  fi
  exec {UI_JOB_INPUT_PIPE}<&-
  # A command that still runs has lost its reader. The processes it started, or itself without any, are signalled until
  # it has ended, as in _ui_end_process
  if [ -n "$UI_JOB_INPUT" ]; then
    while pkill -TERM -P "$UI_JOB_INPUT" || kill -TERM "$UI_JOB_INPUT" 2> /dev/null; do
      sleep 0.1
    done
    wait "$UI_JOB_INPUT" 2> /dev/null
    UI_JOB_INPUT=""
  fi
}

# End what a UI script leaves running when it ends: _ui_end_jobs
_ui_end_jobs() {
  if [ "$UI_WINDOW_OPEN" = true ]; then
    _ui_close_window
  fi
  # A process that was still starting is the last one that was started, if it was started at all
  case "$UI_JOB" in
    "starting after $!") UI_JOB="" ;;
    starting*) UI_JOB=$! ;;
  esac
  case "$UI_JOB_INPUT" in
    "starting after $!") UI_JOB_INPUT="" ;;
    starting*) UI_JOB_INPUT=$! ;;
  esac
  if [ -n "$UI_JOB" ]; then
    _ui_end_process "$UI_JOB"
  fi
  # Shown until the job has ended; closed before the feeding command ends, whose output a window holds open too
  if [ -n "$UI_WAIT_WINDOW_INPUT" ]; then
    _ui_close_wait_window
    # A signal to all processes of the terminal kills the window too
    _ui_restore_terminal
  fi
  if [ -n "$UI_JOB_INPUT" ] && kill -0 "$UI_JOB_INPUT" 2> /dev/null; then
    _ui_end_job_input
  fi
}

# Show the last lines that a failed command wrote, its exit status when it wrote none:
# _ui_report_failure <command> <status> <output file>
_ui_report_failure() {
  local report

  report=$(tail -n "$UI_REPORT_LINES" "$3")
  ui_error "${report:-"$1 ended with status $2!"}"
}

# Run a command that prepares a transmission, in a status window when it takes long, and show its last lines when it
# fails; status 1 when it failed or the user stopped it: ui_prepare <text> <command> [arguments...]
ui_prepare() {
  local text=$1
  local output="$UI_TEMPORARY_DIRECTORY/preparation.log"
  shift

  UI_JOB="starting after $!"
  "$@" < /dev/null > "$output" 2>&1 &
  UI_JOB=$!
  _ui_supervise_job "Transmit $UI_MODE on $RPITX_UI_FREQUENCY MHz" "$text"
  if [ "$UI_JOB_STOPPED" = true ]; then
    return 1
  fi
  if [ "$UI_JOB_STATUS" -ne 0 ]; then
    _ui_report_failure "$1" "$UI_JOB_STATUS" "$output"
    return 1
  fi
}

# Run a command of the module, one that runs until the user stops it, in a status window, and show its last lines
# when it ended by itself, its warnings when the user stopped it: ui_run_command <title> <text> <command> [arguments...]
ui_run_command() {
  local title=$1
  local text=$2
  local output="$UI_TEMPORARY_DIRECTORY/command.log"
  local report
  shift 2

  UI_JOB="starting after $!"
  "$@" < /dev/null > "$output" 2>&1 &
  UI_JOB=$!
  _ui_supervise_job "$title" "$text"
  if [ "$UI_JOB_STOPPED" = false ]; then
    _ui_report_failure "$1" "$UI_JOB_STATUS" "$output"
    return
  fi
  report=$(LC_ALL=C grep '^WARNING' "$output" | tail -n "$UI_REPORT_LINES")
  if [ -n "$report" ]; then
    ui_message "Warning!" "$report"
  fi
}

# Run a transmitter with the shared settings until it ends or the user stops it, and show the errors and warnings it
# reported; it is shown as transmitting from its line "<binary>: transmission started." on:
# ui_run_transmitter <binary> [options...]
ui_run_transmitter() {
  ui_run_transmitter_with_input -- "$@"
}

# Run a transmitter in the same way, with the standard output of a command of the module as its standard input:
# ui_run_transmitter_with_input <command> [arguments...] -- <binary> [options...]
ui_run_transmitter_with_input() {
  local input_command=()
  local output="$UI_TEMPORARY_DIRECTORY/transmitter.log"
  local input_output="$UI_TEMPORARY_DIRECTORY/input.log"
  local title="Warning!"
  local binary report input_report

  while [ "$1" != "--" ]; do
    input_command+=("$1")
    shift
  done
  binary=$2
  shift 2

  # sudo asks for its password here, where the terminal is free for the prompt
  if ! sudo true; then
    ui_error "Root rights are needed to transmit!"
    return 1
  fi
  _ui_set_transmitter_options
  # What an earlier run left in the logs is no report of this one
  : > "$output"
  : > "$input_output"
  if [ "${#input_command[@]}" -gt 0 ]; then
    UI_JOB_INPUT="starting after $!"
    exec {UI_JOB_INPUT_PIPE}< <(
      set -o pipefail
      "${input_command[@]}" < /dev/null 2> "$input_output"
    )
    UI_JOB_INPUT=$!
  else
    exec {UI_JOB_INPUT_PIPE}< /dev/null
  fi
  UI_JOB="starting after $!"
  # shellcheck disable=SC2024 # The output of the transmitter goes into a file of the user
  sudo -n "$binary" "${UI_TRANSMITTER_OPTIONS[@]}" "$@" <&"$UI_JOB_INPUT_PIPE" >> "$output" 2>&1 &
  UI_JOB=$!
  # Ends with the line of the start, or right after the transmitter
  LC_ALL=C grep -qxF "$binary: transmission started." \
    < <(tail --pid="$UI_JOB" -s 0.1 -n +1 -f "$output" 2> /dev/null) &
  _ui_supervise_job "Transmit $UI_MODE on $RPITX_UI_FREQUENCY MHz" "$UI_TRANSMISSION_TEXT" "$!"
  _ui_end_job_input

  # Only the lines of the transmitter itself and of sudo: the libraries of the transmitter write to its output too
  report=$(LC_ALL=C grep -E '^(\[(ERROR|WARNING)\]|sudo:) ' "$output" | tail -n "$UI_REPORT_LINES")
  # The warnings of the command that fed the transmitter
  input_report=$(LC_ALL=C grep '^WARNING' "$input_output" | tail -n "$UI_REPORT_LINES")
  if [ "$UI_JOB_STOPPED" = false ]; then
    if [ "$UI_JOB_STATUS" -ne 0 ]; then
      title="Error!"
      report=${report:-"$binary ended with status $UI_JOB_STATUS!"}
    fi
    if [ "$UI_JOB_INPUT_STATUS" -ne 0 ]; then
      # The command that fed the transmitter failed: its last lines name the cause
      title="Error!"
      input_report=$(tail -n "$UI_REPORT_LINES" "$input_output")
      input_report=${input_report:-"${input_command[0]} ended with status $UI_JOB_INPUT_STATUS!"}
    fi
  fi
  report+=${report:+${input_report:+$'\n'}}$input_report
  if [[ "$report" == *"[ERROR] "* ]]; then
    title="Error!"
  fi
  if [ -n "$report" ]; then
    ui_message "$title" "$report"
  fi
}
