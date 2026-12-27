#!/bin/bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# UI script of the pidvb module: transmits a video file as digital television.

source "${RPITX_UI_LIBRARY_LOCATION:-/usr/lib/rpitx-ui}/ui.sh"

DEFAULT_DVB_MODE="DVB-S"
DEFAULT_DVB_SYMBOL_RATE="125000"
DEFAULT_DVB_FEC="1/2"

# Convert the video to an H.264 / AAC transport stream on the standard output, at the bit rate that the standard, the
# symbol rate and the code rate leave for it: encode_video <video> <playback> <standard> <symbol rate> <code rate>
encode_video() {
  local video=$1
  local playback=$2
  local standard=$3
  local symbol_rate=$4
  local fec=$5
  local bit_rate size frame_rate video_share video_rate gop_size frame_filter
  local audio_rate=0
  local preset=veryfast
  local loop_options=()
  local audio_options=(-an)
  local mux_options=(-muxdelay 1 -pat_period 0.5 -pcr_period 80)

  if [ "$playback" = "loop" ]; then
    loop_options=(-stream_loop -1)
  fi

  # Bit rate of the transport stream, rounded: QPSK carries two bits per symbol, the error correction takes its part
  if [ "$standard" = "DVB-S2" ]; then
    # Data field of a short frame in bits, sent in 8190 symbols
    local -A frame_bits=(
      ["1/4"]=2992 ["1/3"]=5152 ["2/5"]=6232 ["1/2"]=6952 ["3/5"]=9472
      ["2/3"]=10552 ["3/4"]=11632 ["4/5"]=12352 ["5/6"]=13072 ["8/9"]=14152
    )
    bit_rate=$(((symbol_rate * ${frame_bits[$fec]} + 4095) / 8190))
  else
    bit_rate=$(((symbol_rate * 2 * ${fec%/*} * 188 + ${fec#*/} * 102) / (${fec#*/} * 204)))
  fi

  # Picture size, frame rate and sound that the bit rate allows; the rest of it is overhead of the transport stream
  if [ "$bit_rate" -lt 35000 ]; then
    size=160x120 frame_rate=5 video_share=45
  elif [ "$bit_rate" -lt 45000 ]; then
    size=160x120 frame_rate=6 video_share=30 audio_rate=8000
  elif [ "$bit_rate" -lt 60000 ]; then
    size=160x120 frame_rate=6 video_share=42 audio_rate=8000
  elif [ "$bit_rate" -lt 100000 ]; then
    size=224x168 frame_rate=8 video_share=55 audio_rate=12000
  elif [ "$bit_rate" -lt 150000 ]; then
    size=320x240 frame_rate=12 video_share=58 audio_rate=16000
  else
    size=320x240 frame_rate=15 video_share=62 audio_rate=24000
  fi
  video_rate=$(((bit_rate - audio_rate) * video_share / 100))
  # AAC at one sample per bit, at most 16 kHz
  if [ "$audio_rate" -gt 0 ]; then
    audio_options=(-map '0:a:0?' -c:a aac -b:a "$audio_rate" -ar "$((audio_rate < 16000 ? audio_rate : 16000))" -ac 1)
  fi

  # A low bit rate: a slower preset, rarer key frames and tables save bits, and small sound packets keep the sound
  # in time
  gop_size=$((frame_rate * 2))
  if [ "$bit_rate" -lt 100000 ]; then
    preset=medium
    gop_size=$((frame_rate * 4))
    mux_options=(-muxdelay 1.5 -pat_period 1 -pcr_period 100 -pes_payload_size 538)
  fi

  # The picture gets square pixels and keeps its aspect ratio on a black background
  frame_filter="fps=${frame_rate},scale=iw*sar:ih"
  frame_filter+=",scale=${size/x/:}:force_original_aspect_ratio=decrease:force_divisible_by=2"
  frame_filter+=",pad=${size/x/:}:(ow-iw)/2:(oh-ih)/2,setsar=1,format=yuv420p"

  # A short lookahead starts the stream sooner, at the same quality
  ffmpeg -hide_banner -loglevel error -nostdin "${loop_options[@]}" -i "$video" \
    -map 0:v:0 -vf "$frame_filter" -c:v libx264 -preset "$preset" -rc-lookahead 10 -profile:v main \
    -b:v "$video_rate" -maxrate "$video_rate" -bufsize "$video_rate" -g "$gop_size" -sc_threshold 0 \
    "${audio_options[@]}" -metadata service_name=rpitx-ui \
    -f mpegts -muxrate "$bit_rate" "${mux_options[@]}" -sdt_period 2 -
}

# Ask for the video file, the standard, the symbol rate, the code rate and the playback mode, and transmit:
# do_transmit
do_transmit() {
  local video_file standard symbol_rate fec playback
  local code_rates=()

  video_file=$(ui_select_file "video (.avi, .mkv, .mov, .mp4, .mpeg, .mpg, .ts, .webm)" "$UI_RESOURCES_LOCATION" \
    '\.(avi|mkv|mov|mp4|mpeg|mpg|ts|webm)$') || return
  standard=$(ui_menu "DVB standard" "Select DVB standard:" "$DEFAULT_DVB_MODE" \
    "DVB-S" "Digital satellite television, first generation" \
    "DVB-S2" "Digital satellite television, second generation") || return
  # The bit rate of the video follows from the symbol rate and from the error correction
  symbol_rate=$(ui_menu "DVB symbol rate" "Select symbol rate (symbols per second):" "$DEFAULT_DVB_SYMBOL_RATE" \
    "125000" "Highest bit rate, best picture" \
    "66000" "Lower bit rate, tolerates a busier system" \
    "33000" "Lowest bit rate, no sound at 1/2, tolerates a busy GPU") || return

  if [ "$standard" = "DVB-S" ]; then
    code_rates=(
      "1/2" "Most robust, lowest bit rate"
      "2/3" "Robust"
      "3/4" "Balanced"
      "5/6" "High bit rate"
      "7/8" "Highest bit rate, least robust"
    )
  else
    code_rates=(
      "1/2" "Robust"
      "3/5" "Robust"
      "2/3" "Balanced"
      "3/4" "Balanced"
      "4/5" "High bit rate"
      "5/6" "High bit rate"
      "8/9" "Highest bit rate, least robust"
    )
    # At the lower symbol rates these leave less than 28 kbit/s, too little for a video
    if [ "$symbol_rate" != "33000" ]; then
      code_rates+=(
        "2/5" "For weak signals, small picture"
        "1/3" "For weak signals, small picture"
      )
    fi
    if [ "$symbol_rate" = "125000" ]; then
      code_rates+=("1/4" "For the weakest signals, smallest picture")
    fi
  fi
  fec=$(ui_menu "$standard error correction" "Select error correction (code rate):" "$DEFAULT_DVB_FEC" \
    "${code_rates[@]}") || return
  playback=$(ui_select_playback) || return

  ui_run_transmitter_with_input encode_video "$video_file" "$playback" "$standard" "$symbol_rate" "$fec" -- \
    pidvb --stdin --mode "${standard,,}" --fec "$fec" --symbol-rate "$symbol_rate"
}

ui_module_main "DVB" "Digital television (DVB-S / DVB-S2)" do_transmit "$@"
