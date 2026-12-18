# Record

`rtm_recorder` accepts probe connections and writes one `.tick` file per probe. Start it
before the instrumented program, and stop it with **Ctrl+C** after the program ends.

```bash
./build/tools/recorder/rtm_recorder /tmp/rtm_recordings
```

```text
[Recorder] Starting
[Recorder] Recording to /tmp/rtm_recordings
[Recorder] Blackbox window: 120s pre / 120s post
[Recorder] Listening on local socket /tmp/rtm_recorder
```

One recorder serves any number of probes, from any number of processes.

## Options

```text
rtm_recorder [output] [-l path]... [-t [host:]port]... [--pre-duration s] [--post-duration s]
```

| Option | Default | Meaning |
|:-------|:--------|:--------|
| `output` | `.` | Directory for the `.tick` files. Created if missing. |
| `-l`, `--local` | `/tmp/rtm_recorder` | Listen on a local (Unix) socket at this path. Repeatable. |
| `-t`, `--tcp` | none | Listen on TCP at `port` (every interface) or `host:port`. Repeatable. |
| `--pre-duration` | `120` | Blackbox: seconds kept before a trigger. |
| `--post-duration` | `120` | Blackbox: seconds recorded after a trigger. |

The recorder listens on `/tmp/rtm_recorder` only when you give neither `-l` nor `-t`. To
accept both local and TCP probes, give both:

```bash
./build/tools/recorder/rtm_recorder /tmp/rtm_recordings -l /tmp/rtm_recorder -t 9000
```

The recorder accepts any client that reaches its sockets and names files after what the
client sends. Listen on TCP only on a network you trust.

## Continuous recording

A probe without a threshold is recorded continuously, from its first timestamp until it
disconnects. The file is named:

```text
<start>_<process>_<task>.tick
```

`<start>` is the start time given to the probe's `init()`, in UTC, formatted as
`YYYYMMDDTHHMMSSZ`, for example `20261218T090622Z_my_app_control_loop.tick`.

When a probe disconnects, the recorder appends the end-of-stream marker to its file. Stop
the probes before the recorder: the file of a probe still connected when the recorder stops
has no end marker. The viewer opens it anyway, and repairs it when you save metadata into it.

## Blackbox recording

A probe that calls `set_threshold()` (see
[Arm the blackbox](probe.md#arm-the-blackbox)) is recorded in blackbox mode:

1. The recorder keeps the last `--pre-duration` seconds of the probe in memory and writes
   nothing.
2. When the time between two iteration starts (a Period sample) exceeds the threshold, it
   opens a snippet file and writes the buffered window into it.
3. It keeps writing until `--post-duration` seconds after the trigger. A new trigger in
   that time extends the snippet.
4. It closes the snippet and buffers again.

```text
[Recorder] Blackbox mode: my_app_control_loop (threshold: 5000000 ns)
[Recorder] Blackbox trigger 10111980ns @ 1s! Writing out/20261218T090643Z_my_app_control_loop_1s.tick
[Recorder] Blackbox recording complete (my_app_control_loop)
```

A snippet is named after the trigger time, in whole seconds since the probe's start time:

```text
<start>_<process>_<task>_<offset>s.tick
```

Inside the file, the task is named `<task>@<offset>s`. The viewer recognizes the suffix and
shows all the snippets of a probe as one curve: see
[Blackbox snippets](viewer.md#blackbox-snippets).

Durations are whole seconds; values below 2 are raised to 2. The buffer costs about
8 bytes per iteration: a 1 kHz loop with the default 120 s uses about 1 MB per probe. The
threshold compares Period samples only: a long Busy time triggers when it delays the next
start.

## Record from another machine

Run the recorder on the machine that keeps the files, and connect the probes over TCP:

```bash
./build/tools/recorder/rtm_recorder /tmp/rtm_recordings -t 9000
```

In C++, open the probe with `rtm::make_tcp_io("192.168.1.10", 9000)`; in Python, with
`p.init_tcp(process="my_app", task="control_loop", period_ms=1, priority=0, host="192.168.1.10", port=9000)`.
See [Destinations](probe.md#destinations).

To keep the network out of the loop's timing, run the recorder on the target instead, with
a local socket, and copy the files afterwards. `setup_build.sh` can
[cross-compile it for ARM64](../get-started/installation.md#cross-compile-for-arm64-linux).

## Embed the recorder in Python

The Python package exposes the recorder, to start it from a test or a launcher:

```python
import datetime
import time
from real_time_monitor import LocalListener, Recorder

listener = LocalListener("/tmp/rtm_recorder")
listener.listen()
recorder = Recorder("/tmp/rtm_recordings",
                    pre_duration=datetime.timedelta(seconds=30),
                    post_duration=datetime.timedelta(seconds=30))

while True:
    recorder.accept(listener)
    recorder.process()
    time.sleep(0.001)
```

`TcpListener("", 9000)` with `recorder.accept_tcp(listener)` accepts TCP probes.
