# runtime
Process-level services of a transmitter: the transmitter lock, the stop signal handlers, the report of the start of a transmission, real-time scheduling and the flush-to-zero floating-point mode.

## Purpose
For every transmitter. The transmitters share one DMA channel, the clock generators and GPIO 4, and each has to leave the hardware silent when it is stopped: the lock and the stop signal handlers serve all of them, and so does the report of the start. Real-time scheduling serves the ones that feed a DMA engine while they transmit, the flush-to-zero mode the ones that filter or resample their samples.

## Features
- **One transmitter at a time.** A transmitter takes the transmitter lock before it reads its input or touches the hardware. While another one is active, it ends with an error, and the transmission on the air goes on. The kernel releases the lock (_`/run/rpitx-ui.lock`_) when the process that holds it ends, also after a crash or `SIGKILL`.
- **Stop signals.** A transmitter stops cleanly on `SIGTERM` (_`kill` or a service manager_), `SIGINT` (_Ctrl+C_), `SIGQUIT` (_Ctrl+\\_), `SIGPIPE` (_a write to a closed output pipe_) and `SIGHUP` (_a closed terminal or SSH session_): its destructors stop the DMA engine and the clock generator, which the default action of these signals leaves running. Started under `nohup`, it keeps ignoring `SIGHUP`. A stop signal also ends a read of stdin that waits for its producer. While a transmitter waits for the start of its input, a signal that was ignored when it started (_`SIGINT` and `SIGQUIT` for a background job of a script_) stays ignored.
- **Start of a transmission.** Every transmitter prints the line `<module>: transmission started.` right before its signal starts, once in a run.
- **Real-time scheduling.** The thread that feeds the DMA engine runs with real-time scheduling, so the DMA buffer stays fed while other processes load the CPU. On single-core boards those processes run only in the CPU time the transmitter leaves unused. A transmitter started with a real-time policy of its own (_`chrt`, a systemd unit_) keeps it.
- **Flush-to-zero.** A transmitter that filters or resamples its samples runs its floating-point arithmetic in flush-to-zero mode, so digital silence does not slow the filters down with subnormal numbers.
