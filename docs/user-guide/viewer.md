# Analyze in the viewer

`rtm_gui` opens `.tick` files and shows, for each recorded loop, when it was released and how
long it worked. This page follows the usual path: open a recording, find the worst
iterations, compare them with their deadline, then name the curves for the next time.

## Open recordings

```bash
./build/monitor/rtm_gui /tmp/rtm_recordings
```

`rtm_gui` takes any number of files, folders and glob patterns, and opens the current
directory when given none:

```bash
rtm_gui                                    # every .tick file of the current directory
rtm_gui run1/ run2/                        # two folders
rtm_gui 'logs/*control_loop*.tick'         # a pattern, expanded by rtm_gui
rtm_gui --latest robot_logs/medulla        # the most recently modified subfolder
```

- A folder contributes the `.tick` files it contains directly. Subfolders are not searched.
- `--latest` opens the most recently modified subfolder of the given folder, or of the
  current directory without an argument. It ignores the other inputs.
- Files with fewer than 3 timestamps are skipped.
- Files of the same process, task and start time become one curve: this is how blackbox
  snippets are shown, see [Blackbox snippets](#blackbox-snippets).
- Files in the old v1 format open a **File Migration Required** dialog. **Migrate**
  converts them in place to v2, which cannot be undone. **Skip** leaves them unloaded.

Every file loaded, skipped or migrated is reported on the [Log page](#log-page-and-status-corner).

## The window

```text
+---------------------------------------------------------------------------------+
| Settings  Help                                                       (menu bar) |
| Analyze|Metadata|Log  Period|Busy|Both  ms|x period  [ ] Log Y  [ ] Envelope  Late >|
+----------------+-------------------------------------------------+--------------+
| Curve list     | Overview strip                                  | Inspector    |
|                | Plot                                            |              |
|                |                                                 |              |
|                | Top spikes                                      |              |
+----------------+-------------------------------------------------+--------------+
| 3 / 12 curves shown   Window 1.000 s - 9.000 s (8.000 s)   Raw samples   status |
+---------------------------------------------------------------------------------+
```

- **Menu bar**: **Settings** holds **Software anti-aliasing**, for GPUs without
  multisampling. **Help > Keyboard shortcuts** lists the keyboard shortcuts, and
  **Help > About** shows the licenses of the viewer and of what it bundles.
- **Top bar**: the page, the view, the units and the deadline multiples, then **Back** and
  **?** on the right.
- **Curve list** (left): which curves are shown and which one is focused. **Ctrl+B** hides or
  shows it.
- **Center**: on the Analyze page, the overview strip, the plot and the Top spikes table.
  Drag the bar between the plot and the table to resize them.
- **Inspector** (right): statistics and metadata of the focused curve.
- **Footer**: the number of curves shown, the visible time window, whether the plot shows
  raw or downsampled samples, and the status corner.

Drag the borders of the side panels to resize them.

## Period, Busy, Both

Each probe gives two curves, both in milliseconds:

| View | Key | Shows | Placed at |
|:-----|:----|:------|:----------|
| **Period** | **1** | Time from the previous start to this start (times diff) | Start of the iteration |
| **Busy** | **2** | Time from start to end of the iteration (times up) | Start of the iteration |
| **Both** | **3** | Period above Busy, on one time axis | |

A late Period with a normal Busy points at the release: the loop woke up late. A long Busy
points at the work, and usually delays the next start too.

The time axis counts seconds from the start time given to the probe. Curves from probes
with different start times, for example two processes, each count from their own start and
do not line up in absolute time.

## Navigate

| Action | Mouse | Keyboard |
|:-------|:------|:---------|
| Pan | Drag in the plot | |
| Zoom | Wheel | |
| Zoom to a range | Right-drag | |
| Fit the shown curves | Double-click | **Esc** or **F** |
| Focus a curve | Click one of its samples | **[** and **]** |
| Previous window, view and focus | **Back** | **Backspace** |

All plots share the time window. **Back** returns to the window, view and focused curve you
had before the last change, and steps further back each time you press it.

### Overview strip

The strip above the plot always shows the whole run of the current view (Period in the
Both view). Each column is the largest sample of the shown curves at that time, on a
logarithmic height, with a red mark at the bottom where one of them misses its deadline. The
box is the visible window:

- Drag the box to pan, drag one of its edges to resize it.
- Drag elsewhere to select a new window.
- Double-click to show the whole run.

## Choose the curves

The curve list shows one row per curve, grouped by process when a process has several:

- The checkbox shows or hides the curve (**M** for the focused one). A process row has its
  own checkbox for all its curves.
- Click a name to focus the curve, double-click it to solo it.
- The sparkline is the whole run of the current view, largest sample per slice.
- The value is the largest sample of the run, in red when it misses the deadline.
- The count is the number of late samples in the visible window: `-` when the curve declares
  no period, dimmed while it is recounted for a new window.
- **S** solos the curve: it hides all the others. Press it again, or **Restore previous**,
  to show the previous set. The **S** of a process row solos the process.

The sparkline and the late count give their room to the names when the panel is narrow.

**Sort** orders the curves by **Worst first** (largest sample of the run in the current view,
the default), **Display weight** or **Name**.

### Filter

Press **/** to type in the filter. It matches the display name, the original name, the
process and the file name, ignoring case. **Esc** in the field clears it.

- **Show all**, **Hide all** and **Invert** (**A**, **Shift+A**, **I**) act on the curves
  that match the filter.
- **Only** shows only the matching curves, updated as you type. Untick it to show the
  previous set again.

The Metadata page uses the same filter and sort.

### Focused curve

The focused curve is drawn with a thicker line and with its deadline, a dashed line of its
color. The inspector describes it, and **Focused curve** in the Top spikes table limits the
ranking to it. **[** and **]** move the focus to the previous or next shown curve.

## Find outliers

### Every spike is drawn

When a window holds more samples than the plot has pixels, the viewer summarizes each pixel
column. The highest and lowest sample of every column are always drawn, so a single late
iteration among millions stays visible at any zoom. Two displays exist; **Envelope** in the
top bar (**E**) switches between them:

- **Envelope** (the default): a shaded band from the lowest to the highest sample of each
  column, and a line through the column's mean. The mean line reads smoothly, and every spike
  is the edge of the band.
- **Exact**: the first, lowest, highest and last sample of each column joined by a line,
  which is what the raw samples look like at that resolution.

When a curve declares a period, each late peak gets a small red triangle just above it, and a
red tick along the top of the plot marks its time, in both displays and on raw samples.

The footer says **Downsampled: min/max per pixel, every peak drawn**, or **Raw samples** (in
green) when every sample is drawn; zoomed in that far, both displays draw the raw samples. See
[How the viewer downsamples](../reference/downsampling.md).

### Read a sample

Hover the plot: the tooltip snaps to the highest sample within 10 pixels of the cursor, so
it lands on the spike rather than on its neighbors. It shows the curve, the time, the value
and, when the curve declares a period, its deadline and the value as a multiple of the
period, marked **late** above the deadline. Click to focus the curve.

### Measure between two samples

To measure the time between two events, for example a small hiccup on one curve and the
overrun it causes on another, pin the first sample as a reference:

- Hover the first sample and **Shift+click**. A dashed vertical line marks its time, and a
  diamond marks the sample.
- Hover the second sample: the tooltip shows `From pin`, its time difference to the pinned
  sample, and `y - pin y`, the difference of their values.
- **Shift+click** on empty space removes the pin.

The pin stays when you pan or zoom, so the two samples do not need to fit in one window. In the
Both view, the pin is shared by the two plots: pin a Busy overrun on one curve and hover the
late Period it causes on another to read the delay between them.

The hover snaps to samples outside the visible Y range too: such a sample is shown as an arrow
on the top or bottom edge, and the tooltip says it is above or below the view.

### Top spikes

The table under the plot ranks the largest samples. Its controls choose what it ranks:

| Control | Choices |
|:--------|:--------|
| Scope | **Shown curves**, or **Focused curve** only |
| Range | **Whole run**, or **Window**: the visible time window |
| Ranking | **x median**: value divided by the curve's median. **Deadline misses**: value divided by the curve's deadline |

Each row is an event: peaks of several curves within 5 ms of each other are merged, and
**+N curves** lists the others. The columns give the time, the curve, the view (in Both),
the value, the ratio to the median and the ratio to the deadline, in red above 1.

- **J** selects the next event and zooms on it, **K** the previous one.
- Click a row to select it and focus its curve; double-click it, or press **Enter**, to zoom.
- Zooming centers the sample in a window of 50 declared periods on each side (50 ms without a
  period), fits the Y axis to it, and switches to the view of the sample.

The table lists up to 100 events. Each curve contributes at most one candidate per 1/256 of
its samples, so one burst does not fill the table. In **Window** range, stepping with **J**
and **K** keeps listing the window you started from.

**Deadline misses** compares each sample with its own curve's deadline, so loops of
different rates rank on one scale. Curves without a declared period are left out.

### Jump to the worst sample

In the inspector, the **worst** row has a **Jump** button for Period and for Busy: it zooms on
the largest sample of the focused curve in the statistics range.

## Deadlines

A deadline is a multiple of the period that the probe declared, set for each view in the top
bar:

| Field | Default | A sample above it is |
|:------|:--------|:---------------------|
| **Late >** | 1.50 x period | late (Period) |
| **Overrun >** | 1.00 x period | an overrun (Busy) |

Each curve gets its own deadline from its own period, and the deadline follows the period
when the probe changes it during the run. The viewer uses it in the tooltip, the curve list,
the Top spikes table, the overview strip, the inspector and the histogram. It draws it for the
focused curve only.

When no loaded curve declares a period, these fields are greyed out and their tooltip says
why. Declare the period in the probe: see [Declare the period](probe.md#declare-the-period).

### Units and Log Y

- **ms** / **x period** (**U**): **x period** divides each sample by its declared period, so
  a 1 kHz loop and a 100 Hz loop share one scale and their deadlines line up. Curves without
  a period draw nothing in this mode.
- **Log Y** (**L**): logarithmic Y axis. Each plot keeps its own setting; in the Both view,
  the checkbox and **L** set both plots.

## Inspect a curve

The inspector describes the focused curve: its name, its file (or the number of fused
snippets), its process and its declared period at the start of the window.

**Statistics** covers the visible **Window** or the **Whole run**, for Period and Busy:

| Row | Meaning |
|:----|:--------|
| samples | Number of samples in the range |
| min, mean, std dev, max | Over every sample in the range |
| p50, p99, p99.9, p99.99 | Exact percentiles, nearest rank over every sample in the range |
| worst | **Jump** zooms on the largest sample |
| late | Samples above the deadline, with their share |

The statistics are computed in the background: **computing** shows meanwhile, and values
from a previous range are dimmed until the new ones arrive.

**Distribution** is a histogram of Period or Busy on logarithmic axes, with lines at p50,
p99, the maximum and the deadline. Samples equal to 0 cannot be placed on a logarithmic axis;
their count is given above the histogram.

**File metadata** edits the display name, weight and default visibility of the focused curve,
as on the [Metadata page](#edit-curve-metadata).

## Blackbox snippets

The recorder writes one file per blackbox trigger. The viewer fuses the snippets of one
probe into one curve. A probe writes a random identifier (UUID) in every file it produces, and
the recorder keeps it in each snippet, so the snippets of one probe share it. Recordings made
before probes wrote a UUID are fused when they have the same process, task and process start
time.

- Its name ends with **[N snippets]**.
- Nothing is drawn between two snippets: a gap is time that was not recorded, not a slow
  iteration. The deadline is drawn only where there is data.
- The inspector shows **Fused from N snippets**, and the Metadata page **[N files]**.
- Metadata edits are saved into every file of the curve.
- A file that repeats another one (same start, end and sample count) is skipped, with a
  warning in the Log.

## Edit curve metadata

The Metadata page (**4**) edits what is stored in the footer of each file:

| Field | Effect |
|:------|:-------|
| Display name | Replaces the original name, `<process>.<task> (<start date>)`, everywhere. Empty restores it. |
| Weight | Integer. **Display weight** sorts by it, lowest first; heavier curves are drawn on top. |
| Shown by default | Whether the curve is shown when the file is opened. |

Edits show at once in the list and the plot; they reach the files only when you save.

- The table follows the filter and sort of the curve list. While you edit a field, rows keep
  their place.
- **Alt+Up** and **Alt+Down** move to the same field in the previous or next row.
- **Prefix display names** prepends the typed prefix, for example `robot/`, to the display
  name of every curve that matches the filter and does not start with it yet.
- **Revert all** restores every unsaved curve from its files.
- **Save** (**Ctrl+S**) writes the changed curves. The page tab shows **Metadata (N)** while N
  curves have unsaved changes, and quitting asks to save or discard them.

Some files need more before they accept metadata:

- A file without an end-of-stream marker, for example after a crash, opens a **File Repair
  Required** dialog. **Repair & Save** appends the marker, then saves.
- A file whose data stops on an unrecognized or truncated command cannot be saved. The error
  names the file.

Files in the v1 format have no metadata footer: the viewer offers to migrate them when it
opens them, see [Open recordings](#open-recordings).

## Log page and status corner

The Log page (**5**) collects the messages of loading and saving: a summary per file (format,
samples, duration), skipped and duplicate files, missing end markers, migrations, saves, and
background computations that failed.

- **All**, **Warnings** and **Errors** filter the list.
- **Copy** puts the listed messages on the clipboard; **Clear** empties the log.
- A message repeated in a row is counted (**xN**) instead of listed again.

The status corner, at the right of the footer, shows **No warning** or the latest warning or
error. Click it to open the Log.

## Keyboard shortcuts

**?**, the **?** button and **Help > Keyboard shortcuts** show this list in the viewer. Single-key
shortcuts are ignored while a text field has the keyboard or a dialog is open.

| Keys | Action |
|:-----|:-------|
| **1** **2** **3** | Period, Busy, Both view |
| **4** **5** | Metadata page, Log page |
| **/** | Filter the curve list (shows the list if hidden) |
| **Ctrl+B** | Show or hide the curve list |
| **S** | Solo the focused curve; again to restore |
| **M** | Show or hide the focused curve |
| **A** **Shift+A** **I** | Show, hide, invert the curves matching the filter |
| **[** **]** | Focus the previous / next shown curve |
| **J** **K** | Next / previous spike, zoomed |
| **Enter** | Zoom to the selected spike |
| **Shift+click** | Pin a sample: the tooltip shows the time to it, also across the Both view |
| **Shift+click** empty space | Remove the pin |
| **U** | Samples in ms or as a multiple of their period |
| **L** | Logarithmic Y axis |
| **E** | Envelope (min-max band and mean) or exact line |
| **Esc** **F** | Fit the shown curves |
| **Backspace** | Previous window, view and focus |
| **Ctrl+S** | Save metadata changes |
| **Alt+Up** **Alt+Down** | Same field in the previous / next row (Metadata page) |
| **?** | The shortcut list |

**[**, **]**, **J**, **K** and **Enter** act on the Analyze page. **A**, **Shift+A**, **I**,
**S** and **M** act on the Analyze page while the curve list is shown; **S** and **M** need a
focused curve that matches the filter. **U** needs a curve with a declared period.
