# Real-Time Monitor

Real-Time Monitor records when each iteration of a real-time loop starts and ends, and shows
the result so that you can find the iterations that came late or ran too long. A loop that
meets its deadline 99.99 % of the time still misses it once every 10 000 iterations: the
viewer is built to show that one iteration, at any zoom level.

It has three parts:

```mermaid
flowchart LR
    subgraph app["Your process"]
        loop["Real-time loop"] --> probe["Probe<br/>C++ or Python"]
    end
    probe -->|local or TCP socket| recorder["rtm_recorder"]
    probe -.->|or write directly| file
    recorder --> file[".tick files"]
    file --> viewer["rtm_gui"]
```

- **Probe**: a small C++ library, with Python bindings, that you call twice per iteration. It
  stores a start and an end timestamp and sends them to a socket or a file.
- **Recorder**: `rtm_recorder` collects the probes of one or several processes and writes
  one `.tick` file per task. In blackbox mode it keeps the last minutes in memory and writes
  a snippet only when a period exceeds a threshold.
- **Viewer**: `rtm_gui` opens `.tick` files and plots, for each task, the time between two
  starts (**Period**) and the time from start to end (**Busy**). It ranks the largest
  samples and the deadline misses.

## Five-minute tour

1. Build the project, the viewer included: see [Installation](get-started/installation.md).
2. Write a synthetic recording with the generator, then open it:

    ```bash
    mkdir -p /tmp/rtm_demo
    ./build/tools/generator/rtm_generator -s 200000 -o /tmp/rtm_demo/demo.tick
    ./build/monitor/rtm_gui /tmp/rtm_demo
    ```

    The generated task declares a 1 ms period. Its iterations slow down to 7 ms after a
    third of the run and to 3 ms after two thirds, and one iteration is 30 ms late at 40 s.

3. In the viewer, the **Top spikes** table under the plot lists the largest samples. Press
   **J** to zoom on the first one, **J** again for the next one, and **Backspace** to return
   to the previous view. Press **?** for every shortcut.
4. Record a real loop. Start the recorder in a first terminal:

    ```bash
    ./build/tools/recorder/rtm_recorder /tmp/rtm_demo
    ```

    Run the Python example in a second terminal (it needs the
    [Python package](get-started/installation.md#python-package)), let it run a few seconds,
    then stop it with **Ctrl+C**:

    ```bash
    python py_bindings/examples/probe.py
    ```

5. Open the folder again. The new curve is named `python.my_task` followed by the start date
   of the Python process.

    ```bash
    ./build/monitor/rtm_gui /tmp/rtm_demo
    ```

## Where to go next

- [Instrument a loop](user-guide/probe.md): where to put the probe calls, and how to declare
  the period that the viewer uses for deadlines.
- [Record](user-guide/recorder.md): continuous and blackbox recording.
- [Analyze in the viewer](user-guide/viewer.md): find outliers, compare curves, edit their
  names.
- [File format](reference/file-format.md): the `.tick` layout, to read or write files with
  your own tools.
