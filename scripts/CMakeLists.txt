# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 04.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# ----------------------------------------------------------
# Install helper scripts to /usr/bin
# ----------------------------------------------------------
install(PROGRAMS
    snap2spectrum.sh testam.sh testchirp.sh testdvb.sh testfmrds.sh testfoxhunt.sh testfsq.sh
    testft8.sh testmorse.sh testnfm.sh testook.sh testopera.sh testpocsag.sh testrfgen.sh
    testrtty.sh testspectrum.sh testssb.sh testsstv.sh testtune.sh transponder.sh
    DESTINATION bin
)
