# shellcheck shell=bash

# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 26.12.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# RF transmitter for Raspberry Pi with improved UI functionality, built with CMake.

# Shared library of the UI scripts: a UI script sources this file, which sources the parts of the library.
UI_LIBRARY_LOCATION=${BASH_SOURCE[0]%/*}

# shellcheck source=ui_dialogs.sh
source "$UI_LIBRARY_LOCATION/ui_dialogs.sh"
# shellcheck source=ui_files.sh
source "$UI_LIBRARY_LOCATION/ui_files.sh"
# shellcheck source=ui_settings.sh
source "$UI_LIBRARY_LOCATION/ui_settings.sh"
# shellcheck source=ui_transmitter.sh
source "$UI_LIBRARY_LOCATION/ui_transmitter.sh"
# shellcheck source=ui_script.sh
source "$UI_LIBRARY_LOCATION/ui_script.sh"
