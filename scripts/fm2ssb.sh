#!/bin/sh

echo "FREQ_IN=value-in_MHz GAIN=value-0_to_45 FREQ_OUT=value-in_MHz fm2ssb"
rtl_fm -f "$FREQ_IN" -s 250k -r 48k -g "$GAIN" - | csdr convert_i16_f \
  | csdr fir_interpolate_cc 2 | csdr dsb_fc \
  | csdr bandpass_fir_fft_cc 0.002 0.06 0.01 | csdr fastagc_ff | buffer \
  | sudo pisendiq --freq "$FREQ_OUT" --stdin --format f32 --sample-rate 96000
# | sox -traw -r48k -es -b16 - -c1 -r 48k -traw -
