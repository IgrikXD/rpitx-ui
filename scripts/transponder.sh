#!/bin/sh

#You need a rtl-sdr dongle in order to run this
echo "FREQ_IN=value-in_MHz GAIN=value-0_to_45 FREQ_OUT=value-in_MHz transponder"
rtl_sdr -s 250000 -g "$GAIN" -f "$FREQ_IN" - | buffer \
  | sudo pisendiq --freq "$FREQ_OUT" --stdin --format u8 --sample-rate 250000
