# Instrument a loop

A probe records two timestamps per iteration of a loop: one when the iteration starts and
one when its work is done. The viewer derives two curves from them:

- **Period**: the time from the start of the previous iteration to the start of this one.
  It shows how regularly the loop is released.
- **Busy**: the time from the start to the end of the same iteration. It shows how long the
  work takes.

Use one probe per loop. A probe is not thread-safe: two threads must not share one.

## Place the two calls

Log the start right after the loop wakes up, and the end right after the work, before the
loop waits again:

=== "C++"

    ```cpp
    #include <chrono>
    #include <cmath>
    #include <cstdio>
    #include <thread>

    #include <rtm/probe.h>
    #include <rtm/probe_factory.h>

    using namespace std::chrono;

    double compute(int i)
    {
        double x = 0;
        for (int k = 0; k < 20000; ++k)
        {
            x += std::sin(i + k);
        }
        return x;
    }

    int main()
    {
        constexpr nanoseconds PERIOD = 1ms;

        rtm::Probe probe;
        std::error_code rc = rtm::connect_probe(probe, "my_app", "control_loop",
                                                rtm::start_time(), PERIOD, 80);
        if (rc)
        {
            std::printf("No recorder (%s): the probe discards its samples.\n", rc.message().c_str());
        }

        double sum = 0;
        auto next = steady_clock::now();
        for (int i = 0; i < 5000; ++i)
        {
            next += PERIOD;
            std::this_thread::sleep_until(next);

            probe.log();        // start: the loop wakes up
            sum += compute(i);
            probe.log();        // end: the work is done
        }
        std::printf("%f\n", sum);
    }
    ```

=== "Python"

    ```python
    import time
    from real_time_monitor import Probe

    PERIOD = 0.001  # 1 ms

    p = Probe()
    if not p.init(process="my_app", task="control_loop", period_ms=1, priority=0):
        print("No recorder: the probe discards its samples.")

    next_wake = time.monotonic()
    for i in range(5000):
        next_wake += PERIOD
        time.sleep(max(0.0, next_wake - time.monotonic()))

        p.log_start()  # start: the loop wakes up
        x = sum(k * k for k in range(1000))
        p.log_end()    # end: the work is done

    del p
    ```

Two placements give curves that look valid but measure nothing:

- Start and end logged back to back, before or after the work: Busy is always close to
  zero. Period is still correct.
- End logged after the wait: Busy includes the sleep and stays close to the period, so an
  overrun no longer shows.

Every call to `log()` adds one timestamp, and the viewer pairs them in order: start, end,
start, end. Call it exactly twice per iteration, also on early `continue` paths, or every
later pair is shifted.

### Scope guard

A scope guard logs the start when it is created and the end when it goes out of scope, so
every exit path of the iteration logs its end. In the examples above, the loop becomes:

=== "C++"

    ```cpp
    for (int i = 0; i < 5000; ++i)
    {
        next += PERIOD;
        std::this_thread::sleep_until(next);

        rtm::ProbeGuard guard{probe};   // start now, end when the iteration ends
        sum += compute(i);
    }
    ```

=== "Python"

    ```python
    for i in range(5000):
        next_wake += PERIOD
        time.sleep(max(0.0, next_wake - time.monotonic()))

        with p:  # start now, end when the block exits
            x = sum(k * k for k in range(1000))
    ```

The complete Python example, `py_bindings/examples/probe.py`, uses the context manager:

```python
--8<-- "py_bindings/examples/probe.py"
```

## Initialize the probe

`init()` takes the names, the time origin, the period and the priority of the task, and
where to send the data.

| Argument | Meaning |
|:---------|:--------|
| process | Name of the process. The viewer groups curves by process. |
| task | Name of the loop. The curve is named `<process>.<task>`. |
| start time | Time origin of the curve, in nanoseconds since epoch. The viewer's time axis counts from it. |
| period | Declared period of the loop. See below. |
| priority | Scheduling priority. Stored in the file; the viewer does not show it. |
| destination | Socket or file that receives the data. See [Destinations](#destinations). |

In C++, pass `rtm::start_time()`, the time the library was loaded, so that all the probes of a
process share one time origin. The Python `init()` uses it by default (`start` argument).

The recorder names files after the process, the task and the start time. Give each probe of
a process its own task name: in continuous recording, a second probe with the same names
gets no file and the recorder prints a warning.

`init()` allocates its buffers and writes the file header: call it before the loop starts.

## Declare the period

The period is what the viewer compares samples with. With a declared period, it draws the
deadline of the focused curve, counts late samples, ranks deadline misses and can show
samples as a multiple of the period. A curve without a declared period has no deadline;
when no curve declares one, these controls are greyed out and say why.

- C++: pass the period to `init()` as a `std::chrono::nanoseconds`, and call
  `probe.update_period(2ms)` when the loop changes rate. Later samples are compared with
  the new period.
- Python: pass `period_ms`, an integer number of milliseconds, to `init()`. The Python probe
  cannot change it afterwards.
- A period of 0 means unknown: the samples that follow it have no deadline. Use it for an
  event-driven loop, or call `update_period(0ns)` while a loop is idle.

The priority follows the same pattern: `update_priority()` in C++.

## Arm the blackbox

A long run produces large files. To keep only the moments that matter, set a threshold: the
recorder then keeps the last minutes in memory and writes a snippet only when a Period
exceeds the threshold. See [Blackbox recording](recorder.md#blackbox-recording).

=== "C++"

    ```cpp
    probe.set_threshold(5ms);
    ```

=== "Python"

    ```python
    p.set_threshold(0.005)  # seconds, or a datetime.timedelta
    ```

Call it after `init()` and before the first `log()`: the recorder chooses between continuous
and blackbox recording when the first timestamp arrives. A threshold of 0 disables the
blackbox.

## Destinations

| Destination | C++ | Python |
|:------------|:----|:-------|
| Recorder, local socket | `rtm::connect_probe(probe, ...)` | `p.init(...)` |
| Recorder, TCP | `rtm::make_tcp_io(host, port)` | `p.init_tcp(..., host=..., port=...)` |
| File | `rtm::make_file_io(path)` | Not available |
| Nothing | `rtm::make_null_io()` | Not needed |

The local socket path defaults to `/tmp/rtm_recorder`, the recorder's default. Pass
another path as the last argument of `connect_probe()`, or as `listening_path` in Python.

When no recorder listens, `connect_probe()` returns the connection error and initializes the
probe on a sink that discards everything, and the Python `init()` returns `False`: logging
stays safe and needs no check. `init_tcp()` raises `RuntimeError` instead.

For the other destinations in C++, build the io with `rtm/io/factory.h`, open it, and pass it
to `init()`. The factory returns an unopened io:

```cpp
#include <chrono>
#include <thread>

#include <rtm/io/factory.h>
#include <rtm/probe.h>

using namespace std::chrono;

int main()
{
    auto io = rtm::make_file_io("control_loop.tick");
    if (io->open(rtm::access::Mode::WRITE_ONLY | rtm::access::Mode::TRUNCATE))
    {
        return 1;
    }

    rtm::Probe probe;
    probe.init("my_app", "control_loop", rtm::start_time(), 1ms, 80, std::move(io));

    auto next = steady_clock::now();
    for (int i = 0; i < 5000; ++i)
    {
        next += 1ms;
        std::this_thread::sleep_until(next);

        rtm::ProbeGuard guard{probe};
        std::this_thread::sleep_for(200us);  // the work
    }
}
```

Open a TCP socket with `rtm::access::Mode::READ_WRITE`. A file written this way is a
complete recording: open it in the viewer without a recorder.

`rtm::make_udp_io(host, port)` also exists, but `rtm_recorder` does not listen on UDP: use it
only with your own receiver, and expect lost datagrams to corrupt the stream.

## Real-time cautions

- `log()` reads the clock and appends a 32-bit value to a small buffer. Every 11 timestamps,
  and every 2.1 s to store a full reference timestamp, it writes to the io: `write()` system
  calls from your loop.
- Sockets are blocking. If the recorder stops reading, the socket buffer fills up and
  `log()` blocks your loop. Keep the recorder running, on a CPU that does not compete with
  the loop.
- A file io writes from your loop: the write can wait for the disk.
- `update_period()`, `update_priority()` and `set_threshold()` write at once. Call them
  outside the time-critical part of the iteration.
- `flush()` writes the buffered timestamps. The destructor flushes and writes the
  end-of-stream marker. A crash loses the last buffered timestamps; the viewer still opens
  the file.
- Timestamps come from the system clock (`std::chrono::system_clock`). A forward clock step
  shows as one long period. A backward step ends the readable part of the recording: the
  viewer reports an unrecognized command and loads the samples before it. Do not step the
  clock during a recording.
