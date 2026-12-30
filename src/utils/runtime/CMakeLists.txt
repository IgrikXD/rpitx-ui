# Author: Ihar Yatsevich <igor.nikolaevich.96@gmail.com>
# Date: 06.11.2026
# License: GPL-3.0
# Fork: https://github.com/IgrikXD/rpitx-ui
# Modular SDR transmitter toolkit for Raspberry Pi, built on a modern C++20 core.

# ----------------------------------------------------------
# Shared runtime utility library
# ----------------------------------------------------------
# Provides what the process of a transmitter needs while it runs. The
# transmitter lock gives the hardware to one transmitter at a time: one that is
# started while another one is active is refused before it touches the
# hardware. The flush-to-zero floating-point mode, which keeps decaying filter
# states out of slow subnormal arithmetic, and real-time scheduling, which runs
# the thread that feeds the DMA buffer ahead of every normally scheduled
# process, keep that thread in step with real time. The stop signal handler
# lets the transmitter stop the DMA engine and the clock generator before it
# exits on SIGTERM, SIGINT, SIGQUIT, SIGTSTP, SIGPIPE or SIGHUP, and ends its
# stdin input, so that a stop is not held up by a producer that delivers
# nothing. The report of the start is the line that a transmitter prints right
# before its signal starts. The guard process releases the hardware of a
# transmitter that ends without its destructors: one that is killed or crashes.
# ----------------------------------------------------------
set(LIBRARY_NAME rpitx_runtime_utils)

add_library(${LIBRARY_NAME} STATIC
    realtime_scheduling.cpp
    stop_signals.cpp
    transmission_report.cpp
    transmitter_guard.cpp
    transmitter_lock.cpp
)
target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(ENABLE_TESTING)
    add_subdirectory(tests)
endif()
