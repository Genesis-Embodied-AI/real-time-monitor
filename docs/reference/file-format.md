# File format

A `.tick` file holds the timestamps of one probe. The probe writes the same bytes to a file or
to a socket; the recorder stores them as they come. This page summarizes the format version
2.1. The full specification, with byte diagrams, is
[`protocol.md`](https://github.com/Genesis-Embodied-AI/real-time-monitor/blob/main/protocol.md)
at the root of the repository.

All values are little-endian.

```text
+------------------------------+
| Header                       |
+------------------------------+
| Data (at data_offset)        |
+------------------------------+
| DATA_STREAM_END (0x80000010) |
+------------------------------+
| Metadata footer (optional)   |
+------------------------------+
```

## Header

| Offset | Size | Type | Field |
|:-------|:-----|:-----|:------|
| 0x00 | 2 | `u16` | `header_major` = 2 |
| 0x02 | 2 | `u16` | `header_minor` = 1 |
| 0x04 | 4 | | padding |
| 0x08 | 8 | `u64` | `data_offset`: offset of the data section, a multiple of 8 |
| 0x10 | 16 | `bytes[16]` | dataset UUID: version 7 (creation time, then random bits), one per probe, kept in every blackbox snippet; all zero in older files |
| 0x20 | 8 | `u64` | process start time, in ns since epoch |
| 0x28 | 2 | `u16` | process name length N1 |
| 0x2A | N1 | `char[N1]` | process name, no terminating zero |
| ... | 2 | `u16` | task name length N2 |
| ... | N2 | `char[N2]` | task name, no terminating zero |
| ... | 8 | `i64` | `metadata_footer_offset`, 0 when there is no footer |
| ... | | | padding up to `data_offset` |

Version 1.0 files have a single `u16` version followed by 6 bytes of padding, and no
`metadata_footer_offset`. The viewer migrates them to 2.0 in place, after asking.

## Data

The data section starts with a `u16` data version and 6 bytes of padding, followed by a
stream of `u32` words:

| Bit 31 | Bits 30-0 |
|:-------|:----------|
| 0 | Timestamp: nanoseconds since the last reference |
| 1 | Command: its type, followed by its payload |

| Command | Payload | Meaning |
|:--------|:--------|:--------|
| `0x80000001` | `u64` ns | Update the task period. 0 means unknown. |
| `0x80000002` | `u32` | Update the task priority |
| `0x80000004` | `u64` ns since epoch | Update the reference. Counts as a timestamp. |
| `0x80000008` | `u64` ns | Set the blackbox threshold, 0 disables it |
| `0x80000010` | none | End of the data stream |
| `0x80000020` | none | The probe dropped samples before the next timestamp, a start (2.1) |

The stream starts with a period, a priority and a reference command, in any order, and an
optional threshold, before the first timestamp. Timestamps alternate: start of an
iteration, end of the iteration. A 31-bit delta covers about 2.1 s, so the probe writes a new
reference at least that often.

A probe whose reader stalls drops samples in whole start/end pairs rather than wait. It
writes `SAMPLES_DROPPED` before the first start it keeps, so the interval from the last start
before the gap is not read as one iteration.

The stream ends at the first `DATA_STREAM_END`; later copies are ignored. A file without
one, after a crash for example, is read up to its end. A file must have the marker before
metadata can be written into it: the viewer appends it when you save.

## Metadata footer

The footer starts at `metadata_footer_offset`, after the end marker, with a `u32` entry
count. Each entry is a `u16` key, a `u32` payload size and the payload. Readers skip unknown
keys with the payload size.

| Key | Name | Payload |
|:----|:-----|:--------|
| 1 | `DISPLAY_NAME` | UTF-8 string, no terminating zero |
| 2 | `DEFAULT_VISIBILITY` | `u8`, 0 or 1 |
| 3 | `DISPLAY_WEIGHT` | `i32` |
| 0xFFFF | `USER_INFO` | Typed key and value, reserved for user metadata |

## Read a file from Python

`Parser` from the Python package loads a file and returns its timestamps, relative to the
process start time:

```python
from real_time_monitor import Parser

p = Parser("20261218T090622Z_my_app_control_loop.tick")
print(p.process, p.name, p.start_time)

t = [s.total_seconds() for s in p.samples()]  # start, end, start, end, ...
gaps = set(p.gaps())  # starts that follow dropped samples
busy = [(t[i + 1] - t[i]) * 1e3 for i in range(0, len(t) - 1, 2)]
period = [(t[i] - t[i - 2]) * 1e3 for i in range(2, len(t), 2) if i not in gaps]
print(f"worst period {max(period):.3f} ms, worst busy {max(busy):.3f} ms")
```
