# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Transmissions of the UI scripts: a transmitter runs as a process of its own until it ends or the user stops it,
# and what it reported is shown.

# Time that a job gets to refuse its start before its status window opens, in seconds
UI_START_CHECK_TIME=0.3
# Time that a stopped job gets to end before the wait for it is shown, in seconds
UI_STOP_WAIT_TIME=0.5
# Largest number of lines of a job that a window shows
UI_REPORT_LINES=10

# Processes of the running job, of the command that feeds it, of its status window and of the window that shows the
# wait for its end; empty without one
UI_JOB=""
UI_JOB_INPUT=""
UI_WINDOW=""
UI_WAIT_WINDOW=""

# Wait for the end of a process for at most the given time; status 1 when it still runs, else its exit status in
# UI_ENDED_STATUS: _ui_wait_for_end <process> <seconds>
_ui_wait_for_end() {
  local ended=""
  local timer

  sleep "$2" &
  timer=$!
  wait -n -p ended "$1" "$timer" 2> /dev/null
  UI_ENDED_STATUS=$?
  if [ "$ended" != "$1" ]; then
    return 1
  fi
  kill "$timer" 2> /dev/null
  wait "$timer" 2> /dev/null
  return 0
}

# Close the status window that the user has not closed: _ui_close_window
_ui_close_window() {
  # Only a window that still runs is waited for: bash loses the status of a process that ends as a signal arrives
  if kill "$UI_WINDOW" 2> /dev/null; then
    wait "$UI_WINDOW" 2> /dev/null
  fi
  UI_WINDOW=""
  # A window that is killed does not restore the terminal
  stty "$UI_TERMINAL_SETTINGS" 2> /dev/null
  tput sgr0 2> /dev/null
  tput cnorm 2> /dev/null
  tput rmcup 2> /dev/null
}

# Close the window that shows the wait for the end of the job: _ui_close_wait_window
_ui_close_wait_window() {
  # The window closes when its input does; only a window that still runs is waited for, as the status window
  exec {UI_WAIT_WINDOW_INPUT}>&-
  if kill -0 "$UI_WAIT_WINDOW" 2> /dev/null; then
    wait "$UI_WAIT_WINDOW" 2> /dev/null
  fi
  UI_WAIT_WINDOW=""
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
  UI_WAIT_WINDOW=$!
  wait "$UI_JOB"
  UI_ENDED_STATUS=$?
  _ui_close_wait_window
}

# Show the status window of the job until the job ends or the user stops it; UI_JOB_STATUS gets the exit status of
# the job, UI_JOB_STOPPED tells whether the user stopped it: _ui_supervise_job <title> <text>
_ui_supervise_job() {
  local ended=""

  UI_JOB_STOPPED=false
  # A job that refuses to start gets no status window
  if ! _ui_wait_for_end "$UI_JOB" "$UI_START_CHECK_TIME"; then
    UI_TERMINAL_SETTINGS=$(stty -g)
    whiptail --title "$1" --ok-button "Stop" --msgbox "$2" "$((UI_FRAME_ROWS + $(_ui_count_text_rows "$2")))" \
      "$UI_WINDOW_WIDTH" &
    UI_WINDOW=$!
    wait -n -p ended "$UI_JOB" "$UI_WINDOW" 2> /dev/null
    UI_ENDED_STATUS=$?
    if [ "$ended" = "$UI_JOB" ]; then
      _ui_close_window
    else
      UI_WINDOW=""
      _ui_stop_job "$1"
    fi
  fi
  UI_JOB_STATUS=$UI_ENDED_STATUS
  UI_JOB=""
}

# Stop the command that fed the job and wait for its end; UI_JOB_INPUT_STATUS gets its exit status when it failed
# by itself, else 0: _ui_end_job_input
_ui_end_job_input() {
  local running=false

  UI_JOB_INPUT_STATUS=0
  if [ -z "$UI_JOB_INPUT" ]; then
    return
  fi
  if kill -0 "$UI_JOB_INPUT" 2> /dev/null; then
    running=true
  fi
  # Open until this look: a command that has ended did so by itself, one that still runs loses its reader first
  exec {UI_JOB_INPUT_PIPE}<&-
  if [ "$running" = true ]; then
    # It ends with the processes it started, or by itself when it has none
    pkill -TERM -P "$UI_JOB_INPUT" || kill -TERM "$UI_JOB_INPUT" 2> /dev/null
    wait "$UI_JOB_INPUT" 2> /dev/null
  else
    wait "$UI_JOB_INPUT" 2> /dev/null
    UI_JOB_INPUT_STATUS=$?
  fi
  UI_JOB_INPUT=""
}

# End what a UI script leaves running when it ends: _ui_end_jobs
_ui_end_jobs() {
  if [ -n "$UI_WINDOW" ]; then
    _ui_close_window
  fi
  # Only what still runs is waited for, as for the window
  if [ -n "$UI_JOB" ] && kill -TERM "$UI_JOB" 2> /dev/null; then
    wait "$UI_JOB" 2> /dev/null
  fi
  # Shown until the job has ended; closed before the feeding command ends, whose output a window holds open too
  if [ -n "$UI_WAIT_WINDOW" ]; then
    _ui_close_wait_window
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
# reported: ui_run_transmitter <binary> [options...]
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
  local binary input report input_report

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
  # What an earlier run left in the log of the feeding command is no report of this one
  : > "$input_output"
  if [ "${#input_command[@]}" -gt 0 ]; then
    exec {input}< <(
      set -o pipefail
      "${input_command[@]}" < /dev/null 2> "$input_output"
    )
    # A second descriptor keeps the output of the command open until the look at the command
    exec {UI_JOB_INPUT_PIPE}<&"$input"
    UI_JOB_INPUT=$!
  else
    exec {input}< /dev/null
  fi
  # shellcheck disable=SC2024 # The output of the transmitter goes into a file of the user
  sudo -n "$binary" "${UI_TRANSMITTER_OPTIONS[@]}" "$@" <&"$input" > "$output" 2>&1 &
  UI_JOB=$!
  exec {input}<&-
  _ui_supervise_job "Transmit $UI_MODE on $RPITX_UI_FREQUENCY MHz" "Transmitting"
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
