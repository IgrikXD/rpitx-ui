#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# FT8 QSO sequencer: the chosen message of the standard QSO sequence is sent in every own period until another
# one or Stop is chosen; the messages of the partner are read on a separate FT8 receiver.

OUTPUT_FREQ=14.074
FT8_CALLSIGN="Q0CAL"
FT8_GRID="JN06"
FT8_SLOT="Even"
FT8_OFFSET=1500
FT8_TEXT="TNX 73 GL"
PARTNER_CALLSIGN=""
PARTNER_REPORT="-10"
CURRENT_MESSAGE=""
TX_PID=""
LAST_ITEM="CQ"

# Standard callsign with an optional /P or /R suffix, the callsigns the standard messages carry
CALLSIGN_PATTERN='^([A-Za-z][A-Za-z0-9]?|[0-9][A-Za-z])[0-9][A-Za-z]{1,3}(/[PpRr])?$'

# Show the error unless the argument is a callsign the standard messages carry: do_check_callsign <callsign>
do_check_callsign() {
  if printf '%s' "$1" | LC_ALL=C grep -Eq "$CALLSIGN_PATTERN"; then
    return 0
  fi
  whiptail --title "Error!" --msgbox "Callsign must be one or two letters or digits (at least one letter), a digit and one to three letters, optionally followed by /P or /R!" 8 78
  return 1
}

do_settings() {

  local value

  if value=$(whiptail --inputbox "Enter FT8 dial frequency (in MHz):" 8 78 "$OUTPUT_FREQ" --title "FT8 frequency" 3>&1 1>&2 2>&3); then
    if printf '%s' "$value" | LC_ALL=C grep -Eq '^[0-9]+(\.[0-9]{1,6})?$'; then
      OUTPUT_FREQ=$value
    else
      whiptail --title "Error!" --msgbox "Frequency must be a number of MHz with up to 6 decimals!" 8 78
    fi
  fi

  if value=$(whiptail --inputbox "Enter your callsign:" 8 78 "$FT8_CALLSIGN" --title "FT8 callsign" 3>&1 1>&2 2>&3); then
    if do_check_callsign "$value"; then
      FT8_CALLSIGN=${value^^}
    fi
  fi

  if value=$(whiptail --inputbox "Enter your grid locator (4 characters):" 8 78 "$FT8_GRID" --title "FT8 grid locator" 3>&1 1>&2 2>&3); then
    if printf '%s' "$value" | LC_ALL=C grep -Eq '^[A-Ra-r]{2}[0-9]{2}$'; then
      FT8_GRID=${value^^}
    else
      whiptail --title "Error!" --msgbox "Grid locator must be two letters A-R and two digits!" 8 78
    fi
  fi

  if value=$(whiptail --default-item "$FT8_SLOT" --title "FT8 time slot" --menu "Select FT8 time slot (15 s periods):" 15 78 2 \
    "Even" "From 0 and 30 s of every minute" \
    "Odd" "From 15 and 45 s of every minute" \
    3>&1 1>&2 2>&3); then
    FT8_SLOT=$value
  fi

  if value=$(whiptail --inputbox "Enter audio frequency of the signal (Hz, 200-3000):" 8 78 "$FT8_OFFSET" --title "FT8 audio frequency" 3>&1 1>&2 2>&3); then
    if printf '%s' "$value" | LC_ALL=C grep -Eq '^0*[1-9][0-9]{2,3}$' && [ "$value" -ge 200 ] && [ "$value" -le 3000 ]; then
      FT8_OFFSET=$value
    else
      whiptail --title "Error!" --msgbox "Audio frequency must be an integer in [200, 3000]!" 8 78
    fi
  fi

}

do_partner() {

  local value callsign

  if value=$(whiptail --inputbox "Enter callsign of the partner:" 8 78 "$PARTNER_CALLSIGN" --title "FT8 partner" 3>&1 1>&2 2>&3); then
    if do_check_callsign "$value"; then
      callsign=${value^^}
    else
      return 1
    fi
  else
    return 1
  fi

  # The start value may begin with "-": end the options before it
  if value=$(whiptail --title "FT8 report" --inputbox "Enter signal report for the partner (dB, e.g. -10):" 8 78 -- "$PARTNER_REPORT" 3>&1 1>&2 2>&3); then
    if printf '%s' "$value" | LC_ALL=C grep -Eq '^[+-][0-9]{2}$' && [ "${value#[+-]}" -le 50 ]; then
      PARTNER_CALLSIGN=$callsign
      # Receivers print a report of 0 dB as +00
      PARTNER_REPORT=${value/#-00/+00}
    else
      whiptail --title "Error!" --msgbox "Report must be a sign and two digits from -50 to +50 (e.g. -10)!" 8 78
      return 1
    fi
  else
    return 1
  fi
  return 0

}

do_stop() {
  sudo killall -q pift8
  while pgrep -x pift8 > /dev/null; do
    sleep 0.05
  done
  TX_PID=""
  CURRENT_MESSAGE=""
}

# Send a message in every own period (--loop) or once: do_send <message> [--loop]
do_send() {
  local message=$1
  local loop_flag=$2

  do_stop
  sudo pift8 --freq "$OUTPUT_FREQ""e6" --message "$message" --offset "$FT8_OFFSET" --slot "${FT8_SLOT,,}" ${loop_flag:+"$loop_flag"} > /dev/null 2> "$ERROR_FILE" &
  TX_PID=$!
  # pift8 checks the frequency and the message at once: show why it refused them
  sleep 1
  if [ ! -d "/proc/$TX_PID" ]; then
    TX_PID=""
    whiptail --title "Error!" --msgbox "$(grep '\[ERROR\]' "$ERROR_FILE")" 10 78
    return 1
  fi
  CURRENT_MESSAGE=$message
  return 0
}

# Send a message of the standard QSO sequence to the partner, asked for first when none is set:
# do_send_to_partner grid|report|r-report|RR73|73 [--loop]
do_send_to_partner() {
  local callsigns ending

  if [ -z "$PARTNER_CALLSIGN" ] && ! do_partner; then
    return 1
  fi
  # The report is read only now: do_partner may have just set it
  case "$1" in
    grid) ending=$FT8_GRID ;;
    report) ending=$PARTNER_REPORT ;;
    r-report) ending="R$PARTNER_REPORT" ;;
    *) ending=$1 ;;
  esac
  # A message carries either /P or /R behind its callsigns, not both
  callsigns="$PARTNER_CALLSIGN $FT8_CALLSIGN"
  if [[ "$callsigns" == */P* && "$callsigns" == */R* ]]; then
    whiptail --title "Error!" --msgbox "Callsigns with /P and with /R cannot be sent in one message!" 8 78
    return 1
  fi
  do_send "$PARTNER_CALLSIGN $FT8_CALLSIGN $ending" "$2"
}

do_enter_text() {

  local value words

  # The start value may begin with "-": end the options before it
  if value=$(whiptail --title "FT8 free text" --inputbox "Enter free text (up to 13 letters, digits, spaces and + - . / ?):" 8 78 -- "$FT8_TEXT" 3>&1 1>&2 2>&3); then
    if printf '%s' "$value" | LC_ALL=C grep -q '[^A-Za-z0-9 +./?-]'; then
      whiptail --title "Error!" --msgbox "Message must contain only letters, digits, spaces and + - . / ?!" 8 78
      return 1
    fi
    # pift8 sends the words separated by single spaces
    read -ra words <<< "$value"
    value="${words[*]}"
    if [ -z "$value" ] || [ "${#value}" -gt 13 ]; then
      whiptail --title "Error!" --msgbox "Message must have 1-13 characters!" 8 78
      return 1
    fi
    FT8_TEXT=${value^^}
    return 0
  fi
  return 1

}

#********************************
# User interface initialization *
#********************************

# A transmitter left running would go on in every period: stop it however the menu ends
ERROR_FILE=$(mktemp)
trap 'do_stop; rm -f "$ERROR_FILE"' EXIT
trap 'exit 1' INT TERM HUP

do_settings

while true; do
  # pift8 runs until another message or Stop is chosen, or a message sent once has ended
  if [ -n "$TX_PID" ] && [ -d "/proc/$TX_PID" ]; then
    state="Transmitting: $CURRENT_MESSAGE"
  else
    state="Not transmitting"
  fi
  partner=${PARTNER_CALLSIGN:-PARTNER}

  if ! menuchoice=$(whiptail --default-item "$LAST_ITEM" --title "FT8 on $OUTPUT_FREQ MHz: $FT8_CALLSIGN $FT8_GRID, $FT8_SLOT periods, $FT8_OFFSET Hz" --menu "$state" 20 82 10 \
    "CQ" "CQ $FT8_CALLSIGN $FT8_GRID" \
    "Grid" "$partner $FT8_CALLSIGN $FT8_GRID" \
    "Report" "$partner $FT8_CALLSIGN $PARTNER_REPORT" \
    "R-Report" "$partner $FT8_CALLSIGN R$PARTNER_REPORT" \
    "RR73" "$partner $FT8_CALLSIGN RR73" \
    "73" "$partner $FT8_CALLSIGN 73 (sent once)" \
    "Text" "Free text: $FT8_TEXT" \
    "Partner" "Callsign and report of the partner" \
    "Settings" "Frequency, callsign, grid locator, slot, audio frequency" \
    "Stop" "Stop transmitting" \
    3>&1 1>&2 2>&3); then
    do_stop
    whiptail --title "Bye bye" --msgbox "Thanks for using rpitx-ui!" 8 78
    exit 0
  fi

  # Preselect the next message of the sequence once the chosen one is sent
  LAST_ITEM=$menuchoice
  case "$menuchoice" in
    CQ) do_send "CQ $FT8_CALLSIGN $FT8_GRID" --loop && LAST_ITEM="Partner" ;;
    Grid) do_send_to_partner grid --loop && LAST_ITEM="R-Report" ;;
    Report) do_send_to_partner report --loop && LAST_ITEM="RR73" ;;
    R-Report) do_send_to_partner r-report --loop && LAST_ITEM="73" ;;
    RR73) do_send_to_partner RR73 --loop && LAST_ITEM="CQ" ;;
    73) do_send_to_partner 73 && LAST_ITEM="CQ" ;;
    Text) do_enter_text && do_send "$FT8_TEXT" --loop && LAST_ITEM="CQ" ;;
    Partner)
      if do_partner; then
        # Calling CQ goes on with the report, answering a CQ with the grid
        if [ "$CURRENT_MESSAGE" = "CQ $FT8_CALLSIGN $FT8_GRID" ]; then
          LAST_ITEM="Report"
        else
          LAST_ITEM="Grid"
        fi
      fi
      ;;
    Settings)
      do_stop
      do_settings
      LAST_ITEM="CQ"
      ;;
    Stop)
      do_stop
      LAST_ITEM="CQ"
      ;;
  esac
done
