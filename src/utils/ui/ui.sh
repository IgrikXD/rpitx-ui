# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, derived from rpitx and built on a modern C++20 core,
# with a unified CLI, a TUI and reusable libraries for DSP and hardware control.

# Shared library of the UI scripts: a UI script sources this file, which sources the parts of the library. A UI
# script calls the functions ui_* and uses RPITX_UI_FREQUENCY, UI_RESOURCES_LOCATION, UI_SETTINGS_ROWS,
# UI_MODULE_ROWS and, from ui_start on, UI_TEMPORARY_DIRECTORY; the functions _ui_* and the other variables UI_*
# belong to the library.

# Directory of the library
UI_LIBRARY_LOCATION=${BASH_SOURCE[0]%/*}

source "$UI_LIBRARY_LOCATION/ui_dialogs.sh"
source "$UI_LIBRARY_LOCATION/ui_files.sh"
source "$UI_LIBRARY_LOCATION/ui_settings.sh"
source "$UI_LIBRARY_LOCATION/ui_transmitter.sh"
source "$UI_LIBRARY_LOCATION/ui_script.sh"
