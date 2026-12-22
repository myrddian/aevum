<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Compact V2 desktop performance · 15 December 2026

The default 560 × 352 shell moved at **56.6 visible positions/s** with shadows and
scrolled at **58.8 updates/s** with short lines or **29.8 updates/s** with
lines up to 64 characters wide. This uses the existing build 51 PP and
TRAM on the 16 MHz compact Mac emulator, at 1024 × 768 and 60 Hz.

## Results

The baseline is GitHub main `c84958c0021d6d07a0934568c88eb2abb5057f5a`.
Both builds boot the FRIENDLY desktop without input. Each uses its own
kernel and matching disk. The same [driver](../../tests/gui/compact_bench.py)
samples the displayed indexed raster independently of the GUI counter.

| Five seconds of input | Stock changes | PP changes | Stock/s | PP/s | Ratio |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pointer across wallpaper | 17 | 300 | 3.4 | 60.0 | 17.6× |
| Shell dragged by its title | 10 | 283 | 2.0 | 56.6 | 28.3× |
| Numbered lines | 10 | 294 | 2.0 | 58.8 | 29.4× |
| Dense lines | 9 | 149 | 1.8 | 29.8 | 16.6× |

| Input to first matching raster | Stock | PP |
| --- | ---: | ---: |
| Letter in the focused shell | 317 ms | 33 ms |
| `ls` listing and new prompt | 683 ms | 133 ms |
| First placement after a two-second title hold | 817 ms | 117 ms |
| Minimise | 700 ms | 100 ms |
| Restore | 700 ms | 117 ms |

Before adding shadows the PP desktop showed 57.8 positions/s and took
100 ms for the first move and restore. With shadows it lost six visible
positions in five seconds, and those two actions took one extra refresh
each. The scrolling, typing, listing, pointer and minimise results stayed
the same.

These are single deterministic replays in guest time. The latency tests
have one refresh of resolution and depend on input phase. The movement
test changes horizontal position each refresh, with a wrap every 40
refreshes. The scrolling tests print one line per refresh. The driver
counts changes in the first eight cells of the top row and verifies
that the console reaches line 600 and the prompt. Several lines may pass
between visible updates. Both scrolling workloads start with a number.
The dense case adds a 60-character suffix. Neither measures manual
scrollback speed or output throughput of an unpaced program.

Each run compares 300 consecutive refreshes against the preceding
sample, starting with the frame before the first input. A preliminary
probe started the scroll comparison on the first sampled refresh,
giving 9 instead of 10 changes on stock for short lines. The table uses
the same 300 intervals for every build and every workload.

The Mac executes more PP work per second with the new renderer. In a
separate unpaced M5 Max check with shadows enabled, the 300 steps
took 1.31 seconds for drag, 0.92 for numbers and 1.68 for dense output.
Stock took 0.11, 0.32 and 0.40 seconds respectively while displaying
far fewer changes. With shadows, the 99th-percentile step times were
7.87, 3.93 and 8.69 ms. All 900 steps finished within 16.67 ms.
This includes local MCP stepping and excludes SDL presentation and audio.
The emulator models memory timing. Physical MiSTer performance remains
unmeasured.

## Rendering

* The GUI retains the painted desktop and a clean composite in VRAM.
  Managed inputs feed TEX.LIN and OUT. BANDS and ENDB export the completed
  pixels in blocks through the existing 32 KiB output banks. Large
  wallpaper repairs use the same program. Small fragments retain COPY.
* The 32 KiB font atlas holds opaque and transparent variants. Each 8 × 16
  cell is two tile entries in a 24 KiB managed map. TILE and KEY test
  transparency before REMAP, keeping every palette index usable. Rows
  beyond the sixteen available style banks use software expansion with
  a per-row key. Workloads with many simultaneous colour pairs can cost
  more than the measured workloads.
* The CPU tracks changed spans and moves cached tile entries for wide
  scrolls. A blank bottom row can change at just one cell. Trimming it
  keeps the affected rectangle narrow. Consecutive changed rows share
  a map upload. Each output page tracks pending text and status separately.
* The drag snapshot excludes the pointer. Each page remembers the
  previous position of its own snapshot and pointer. The compositor
  repairs only exposed strips before drawing the next position.
  A failed submission invalidates the retained map. Publication advances
  the output page.
* The [shadow programs](../../system/gui/shadows.HC) darken only the
  exposed edges in the output band. At rest, DST and REMAP shade the
  previous result. During a move the PP samples two narrow strips from
  the clean composite and calculates the palette offset in its ALU.
  Reusing four stationary shade draws per move gave 29.2 positions/s.
  Combining the fetch and shading into two moving draws and skipping
  repairs under the new snapshot brought this back to 56.6.
* Title badges share the arrow's 16 × 19 pixel footprint. Each action
  selects a different source in the same indexed atlas. The task lights
  are part of the button artwork. Neither adds a draw or an idle repaint.
* The status counter measures successful active GUI updates over elapsed
  guest time. A status-only update does not feed back into the counter.
  A stationary desktop can show zero while the display scans at 60 Hz.

## Reproduction

Run these commands from the revised tree on macOS. The optional baseline
path points at a stock build directory containing `cons32-mcp`,
`cons32-disk`, `kernel.c32n` and `default.img`.

```sh
export PATH="/usr/bin:$PATH"
make bench-compact-gui
PYTHONPATH=tests/integration python3 -B tests/gui/compact_bench.py --build /path/to/stock/build
make test-compact-gui
```

The tests use volatile disks and install the extra load program in a
temporary copy. The [scrollback test](../../tests/gui/scrollback.py) reads
glyphs back from scanout, checks idle and moving FPS, active output during
scrollback, ring wrap, arrows, paging, thumb capture, wheel, typing and all
256 console attributes. The [desktop test](../../tests/gui/compact.py)
covers client snapshots, cancellation, task restore and zoom. The
[desktop effects tests](../../tests/gui/shadows.py) check pointer badges,
capture, task lights, the two shade levels,
clipping, cursor restoration, overlap, moving and dropping, six shells
and the disabled setting. In a separate stock comparison before adding
shadows, the indexed screen above the status row matched outside
the new scrollbar at boot, after listing files, after pointer movement,
after dropping the shell and after the 600-line workload.

## Music transport and full-screen handoff · 16 December 2026

The [compact GUI test](../../tests/gui/compact_handoff.py) opens Music
from the desktop and clicks Play on the two-bar starter score. Each
sample advances the mixer and reads the indexed raster at 60 Hz. The
baseline kernel and GUI are from `15c77b89`. The revision includes the
audio DSP update from `320f564d`. Times are guest time on the Mac
emulator. They exclude host window presentation and audio buffering.

| From Play | Previous GUI | With partial updates |
| --- | ---: | ---: |
| First non-silent audio | 1 refresh | 1 refresh |
| First playhead | 28 refreshes (467 ms) | 4 refreshes (67 ms) |
| LIVE button | 28 refreshes (467 ms) | 5 refreshes (83 ms) |
| Visible steps in four seconds | 13 | 32 |

The editor presents the old and new playhead columns together. The
compositor packs the rows of one small patch into a contiguous upload,
copies it to the retained image and repairs the affected area on both
output pages. A normal 52-pixel move touches at most 23,072 bytes after
word alignment. The previous full image took 290,848 bytes per update.
On the last step Music prepares the next clean score. The first bar
change still needs a full upload and showed a 19-refresh gap between
steps, compared with about 7 or 8 refreshes within a bar.

The same test starts eight full-screen programs with Pixel open behind
the shell. It checks ownership events, live frame publication, exit
status and restored artwork. See [the compact handoff](../adr/0062-compact-raster-handoff.md)
and [Afterglow's audio stream](../../examples/graphics/afterglow/README.md).

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
