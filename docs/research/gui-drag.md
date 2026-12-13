<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Floating desktop responsiveness · 2026-12-13

On the V2 desktop the default outline followed all twelve positions at 60 Hz.
The old GUI missed every same-frame position. With six windows and a scrolling
terminal the time from release to the final title and edge fell from 423 to
32.5 ms. The application keeps running during the drag. Cached pixel images
stay still until release, and the GUI continues accepting shared-page updates.

## Reproduction

From the repository root on macOS arm64, with the standard 16 MHz guest,
1024 × 768 at 60 Hz, 16 MiB VRAM and 64/16/32 KiB TRAM, run

```sh
export PATH="/usr/bin:$PATH"
make bench-gui-drag
make bench-gui-drag DRAG_ARGS="--live"
make bench-gui-drag DRAG_ARGS="--theme WORK"
make bench-gui-drag DRAG_ARGS="--theme WORK --live"
make test-gui-drag
make bench-gui-v2
```

The [driver](../../tests/gui/drag.py) boots a volatile copy. To compare a
saved image, pass `DRAG_ARGS="--image /path/to/gui.img"`. The baseline is
the GUI at `3ead7400` in the existing development worktree, saved before the
first GUI edit. P0 and P1 are intermediate builds. All four saved images
ran through the same final MCP executable, kernel and script. The worktree
also included concurrent BASIC, input and graphics initialisation work.
These are emulator measurements in guest time. They exclude SDL, display
scanout latency and physical memory contention.

The test presses the shell title or resize control, then injects twelve
8-pixel horizontal steps into the hardware input FIFO, one per refresh.
Input arrives 100,000 clocks before the next blank. Starting at a different
phase can change latency. The six-window case opens five more shells and
runs FLOOD at one line per frame on the first. The driver checks the outline
glyph or composed right edge, polling every 10,000 clocks until the first
response, then once per refresh. A match means the latest requested
position was visible at that sample. The release check requires the final
edge and close control. One refresh is about 266,667 clocks.

## Placement

Each entry is the time from button release in guest clocks. P0 adds a
reversible outline. P1 adds clipped repairs to both raster pages. The final
build submits the raster before repairing the map and waits for matching
layout pixels before replacing the old text.

| Friendly workload | Original | P0 | P1 | Final | Final ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Move one shell | 4,910,000 | 2,770,000 | 640,000 | 440,000 | 27.5 |
| Grow one shell | 2,770,000 | 3,040,000 | 640,000 | 400,000 | 25.0 |
| Move with six windows | 6,770,000 | 4,910,000 | 640,000 | 520,000 | 32.5 |

With P0 alone, resize applied all its work on release. P1 removed the
wallpaper pass. Both themes gave the same final outline latency and
placement times. In each case the first outline appeared in 120,000 to
150,000 clocks (7.5 to 9.4 ms) and holding the drag started zero raster
frames. Without an outline the first move appeared after 2,776,666 clocks.
The six-window baseline showed no new position during the 200 ms sample.

## Work and traffic

CPU counts use the exact native profile's attributed clocks less WAITIRQ
across the machine. Graphics counts sum [profiled](../../spec/abi/gfx-profile-v1.md)
frame costs and charged VRAM bytes by frame **start** in each interval.
A long frame can cross an interval boundary. CPU and graphics can overlap.
The profile excludes glyph-map traffic and host presentation. The settle
interval is the entire second beginning at release, including both repairs.

| Friendly workload | CPU during motion, before → after | Graphics clocks during motion | VRAM bytes during motion | Graphics clocks settling | VRAM bytes settling |
| --- | ---: | ---: | ---: | ---: | ---: |
| Move | 838,265 → 472,611 | 4,285,476 → 0 | 3,767,172 → 0 | 4,285,476 → 214,024 | 3,767,172 → 158,524 |
| Resize | 780,987 → 515,565 | 2,148,489 → 0 | 1,888,698 → 0 | 4,423,500 → 67,102 | 3,889,860 → 32,764 |
| Six windows | 743,535 → 873,434 | 4,123,569 → 0 | 3,618,476 → 0 | 8,247,138 → 70,506 | 7,236,952 → 31,804 |

The six-window case uses more CPU while keeping up with input and scrolling.
It also uses more CPU over the next second (2,823,245 → 3,583,256 clocks).
The improvement comes from reducing graphics work and waiting. The one-shell
move used 18.84 MB/s of charged VRAM traffic during motion before the change
and zero during outline motion afterward.

## Live mode and applications

With `DRAG=LIVE` and `RESIZE=LIVE`, both themes showed 11 distinct move
positions and six resize or six-window positions over 12 samples. That
corresponds to 55 and 30 visible updates/s in the short run. Live mode
lagged the latest input at every sample. The first response took 376,666
clocks. Use the default outline for the one-refresh feedback target.

The first hover over Swatches changes a 44 × 44 region. Time to the first
highlight fell from 1,240,000 to 700,000 clocks. The one-second sample
used 177,348 → 17,804 graphics clocks and 147,456 → 7,744 VRAM bytes.
Both versions published twice. The application now demonstrates
[`gui_present_rect`](../../spec/abi/libgui-v1.md) and keeps full swaps for
palette rotation.

The separate tiled benchmark uses its usual 512/64/32 KiB configuration.
Idle cost rose slightly from 4,592 to 4,694 CPU clocks/frame, populated
scrolling from 38,598 to 38,743 and full text repaint from 105,388 to
105,412. A 320 × 240 full upload still exceeds one refresh at 289,000
clocks/copy (previously 289,105). Incremental presents help small changes.

## Design and checks

- V2 supports XOR on the raster. It cannot cover opaque text on the higher
  glyph plane, and a second XOR would depend on the same underlying pixels
  and page. The existing glyph plane provides an overlay. Four saved runs
  restore the exact words before a move or underlying text change.
- The desktop uses VRAM copies for retained images and the icon strip.
  Independent glyph work can overlap a single raster submission. The GUI
  waits before reusing resources and before changing the text of a moved
  window. The single-buffered map cannot guarantee atomic changes with a
  raster flip.
- The regression gate requires all twelve outline positions, first response
  in one refresh, placement in three, two raster starts after release and
  less than 1.5 MB of charged VRAM traffic there. Live mode requires six
  visible positions. Hover requires two starts and under 10,000 VRAM bytes.
- [Damage checks](../../tests/gui/damage.py) compare all 720,896 composed
  desktop pixels against a forced repaint, check raw glyph restoration after
  Escape, exercise both themes, and verify that an active pixel producer
  stops causing submissions when covered and resumes after exposure.
  These checks catch stale pixels and persistent seams. They cannot rule
  out every transient artifact between samples.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
