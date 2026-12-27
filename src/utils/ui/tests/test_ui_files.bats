#!/usr/bin/env bats

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 27.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# Unit tests of the files for transmission of the UI library: the selection of a file and of its playback mode.

source "$BATS_TEST_DIRNAME/test_helper.sh"

@test "ui_select_file offers the files whose names match the pattern in any letter case and prints the chosen path" {
  touch files/b.wav files/A.AIF files/c.Wav "files/My song.wav" "files/ space.wav" 'files/back\slash.wav' \
    files/-dash.wav files/notes.txt files/wav
  mkdir files/directory.wav
  answer "My song.wav"

  run --separate-stderr ui_select_file "audio" "files" '\.(aif|wav)$'

  assert_success
  assert_output "files/My song.wav"
  assert_equal "$stderr" ""
  assert_window 1 --title "Select a file to transmit" --cancel-button "Cancel" --default-item "" --menu -- \
    $'Choose audio file\nlocated in files:' 16 78 7 \
    " space.wav" "" "-dash.wav" "" "A.AIF" "" "My song.wav" "" "b.wav" "" 'back\slash.wav' "" "c.Wav" ""
  assert_window_count 1
}

@test "ui_select_file preselects the last file of the menu when asked to" {
  touch files/rpitx-ui-iq-record-20261226-204355.iq files/rpitx-ui-iq-record-20261227-101500.iq
  answer "rpitx-ui-iq-record-20261226-204355.iq"

  run ui_select_file "IQ (.iq)" "files" '\.iq$' last

  assert_success
  assert_output "files/rpitx-ui-iq-record-20261226-204355.iq"
  assert_window 1 --title "Select a file to transmit" --cancel-button "Cancel" \
    --default-item "rpitx-ui-iq-record-20261227-101500.iq" --menu -- \
    $'Choose IQ (.iq) file\nlocated in files:' 11 78 2 \
    "rpitx-ui-iq-record-20261226-204355.iq" "" "rpitx-ui-iq-record-20261227-101500.iq" ""
}

@test "ui_select_file prints the path of a file of a directory that is named with a slash at its end" {
  touch files/a.wav
  answer "a.wav"

  run ui_select_file "audio" "files/" '\.wav$'

  assert_success
  assert_output "files/a.wav"
}

@test "ui_select_file tells that a directory has no matching file" {
  touch files/notes.txt
  answer ok

  run ui_select_file "audio" "files" '\.(aif|wav)$'

  assert_failure 1
  assert_output ""
  assert_window 1 --title "No Files Found" --msgbox -- "No audio files were found in files" 8 78
  assert_window_count 1
}

@test "ui_select_file fails without a path when the user cancels" {
  touch files/a.wav
  answer cancel

  run ui_select_file "audio" "files" '\.wav$'

  assert_failure 1
  assert_output ""
  assert_window_count 1
}

@test "ui_select_file matches the names in the C locale, whatever the locale of the session" {
  # A Turkish session folds "I" to a letter that is no "i": TEST.AIF would be no .aif file there
  LC_ALL=C.UTF-8
  grep() {
    echo "The names were matched in the locale $LC_ALL" >> events
    command grep "$@"
  }
  touch files/TEST.AIF
  answer "TEST.AIF"

  run ui_select_file "audio" "files" '\.(aif|wav)$'

  assert_success
  assert_output "files/TEST.AIF"
  assert_events "The names were matched in the locale C"
}

@test "ui_select_audio_file offers the audio files of the directory of the files for transmission" {
  touch files/a.aif files/b.aiff files/c.caf files/d.flac files/e.mp3 files/f.wav files/g.jpg files/h.wav.txt \
    files/wav
  answer "d.flac"

  run ui_select_audio_file

  assert_success
  assert_output "files/d.flac"
  assert_window 1 --title "Select a file to transmit" --cancel-button "Cancel" --default-item "" --menu -- \
    $'Choose audio (.aif, .aiff, .caf, .flac, .mp3, .wav) file\nlocated in files:' 15 78 6 \
    "a.aif" "" "b.aiff" "" "c.caf" "" "d.flac" "" "e.mp3" "" "f.wav" ""
}

@test "ui_select_picture_file offers the .jpg files of the directory of the files for transmission" {
  touch files/a.jpg files/B.JPG files/c.jpeg files/d.png files/jpg
  answer "a.jpg"

  run ui_select_picture_file

  assert_success
  assert_output "files/a.jpg"
  assert_window 1 --title "Select a file to transmit" --cancel-button "Cancel" --default-item "" --menu -- \
    $'Choose .jpg file\nlocated in files:' 11 78 2 "B.JPG" "" "a.jpg" ""
}

@test "the files for transmission lie in /usr/share/rpitx-ui" {
  unset RPITX_RESOURCES_LOCATION

  run print_library_variable UI_RESOURCES_LOCATION

  assert_success
  assert_output "/usr/share/rpitx-ui"
}

@test "the files for transmission lie in the directory that RPITX_RESOURCES_LOCATION names" {
  export RPITX_RESOURCES_LOCATION="/home/user/My files"

  run print_library_variable UI_RESOURCES_LOCATION

  assert_success
  assert_output "/home/user/My files"
}

@test "ui_select_playback offers the loop mode first and prints the mode that the user chose" {
  answer "once"

  run ui_select_playback

  assert_success
  assert_output "once"
  assert_window 1 --title "Playback mode" --cancel-button "Cancel" --default-item "loop" --menu -- \
    "Select playback mode:" 10 78 2 \
    "loop" "Replay the file continuously" "once" "Play once and stop at end of file"
  assert_window_count 1
}

# ui_select_loop_option prints the option that a transmitter has for a playback mode:
# check_loop_option <playback mode> <option>
check_loop_option() {
  answer "$1"

  run --separate-stderr ui_select_loop_option

  assert_success
  assert_output "$2"
  assert_equal "$stderr" ""
}

bats_test_function --description "ui_select_loop_option prints --loop for the loop mode" \
  -- check_loop_option loop --loop
bats_test_function --description "ui_select_loop_option prints nothing for a single playback" \
  -- check_loop_option once ""

@test "ui_select_loop_option fails when the user cancels" {
  answer cancel

  run ui_select_loop_option

  assert_failure 1
  assert_output ""
}
