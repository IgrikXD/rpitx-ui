# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# ----------------------------------------------------------
# Shared UI library
# ----------------------------------------------------------
# Provides what the UI scripts share: the whiptail windows and the check of
# an input, the selection of a file for transmission and of its playback
# mode, the shared settings that every UI script shows and that the main
# menu hands to the UI script of a mode, the run of a transmitter as a
# process of its own until it ends or the user stops it, and the start, the
# menu and the end of a UI script. The files are sourced by the UI scripts
# and are no programs themselves.
# ----------------------------------------------------------
install(FILES
    ui.sh
    ui_dialogs.sh
    ui_files.sh
    ui_script.sh
    ui_settings.sh
    ui_transmitter.sh
    DESTINATION lib/rpitx-ui
)
