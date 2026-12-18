# How the viewer downsamples

A one-hour recording of a 4 kHz loop holds about 14 million samples per curve, and a plot is
about 2000 pixels wide. The viewer must reduce the samples it draws, and the reduction must
never remove the one sample that matters: the late iteration.

## Min/max per pixel column

For each curve, the viewer builds a min/max pyramid when it loads the file: blocks of 16
samples, then blocks of 16 blocks, and so on, each storing its lowest and highest sample and
the sum of its samples. Finding the extremes of any range of samples then reads a few dozen blocks
instead of every sample.

At each frame, for each curve:

1. If the visible window holds at most 4 samples per pixel column, every sample is drawn.
   The footer says **Raw samples**.
2. Otherwise the window is cut into one slice per pixel column. The footer says
   **Downsampled: min/max per pixel, every peak drawn**, and the slice is drawn in one of two
   ways:
   - **Envelope** (default): a band from the lowest to the highest sample of the slice, and
     the mean of the slice as a line. The pyramid's sums give each mean without reading the
     samples.
   - **Exact**: 4 samples of the slice, the first, the lowest, the highest and the last, in
     time order (the M4 method), joined by a line.

Either way the highest sample of every column is drawn, so every spike shows at every zoom
level, with its exact value. The reduction is recomputed when the window or the plot width
changes.

In **x period** units, the samples are divided by the period in force at their time. A column
that spans a period change could then keep a sample that is not the highest ratio, so the
viewer reduces each stretch of constant period on its own, in both displays.

## Why not a shape-preserving method

Methods such as Largest-Triangle-Three-Buckets (which the viewer used before) keep one sample
per bucket, chosen for the overall shape of the curve. Two close spikes, or a spike next to a dip, fall in one bucket and
one of them is dropped. On real one-hour recordings this lost most of the spike columns. The
viewer is for finding outliers, so it keeps the extremes of every column instead.

## Other places that summarize samples

The same rule, keep the largest sample of each slice, applies wherever the viewer shows a
summary:

- **Hover**: the tooltip snaps to the highest sample within 10 pixels of the cursor, not to
  the nearest one.
- **Overview strip** and **sparklines**: each column or slice shows the largest sample in it.
- **Top spikes**: each curve contributes the largest sample of each 1/256 of its range.

Statistics and percentiles in the inspector use every sample of the range, not the drawn
ones.
