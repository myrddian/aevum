<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a
particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
-->

# GUI demo frame rates on 13 December 2026

Run `make test-gui-demo-rates` to measure the current build. The
[test](../../tests/integration/gui/demo_rates.py) boots the V2 desktop from a
volatile disk, types commands into its shell and checks the display at every
60 Hz refresh. It counts a raster or scene front-page change once per refresh.
Upload-only publications do not count. The machine has a 16 MHz guest clock
and 64 KiB of managed input TRAM. Rates describe guest time. Host speed can
limit how quickly the emulator displays those frames.

| Workload | Main at `3ead7400` | Optimised | Measurement |
| --- | ---: | ---: | --- |
| Maze 3D, every move | 1.16 fps | 17.94 fps | 32 moves in 1,661 vs 107 refreshes |
| Robo Maze, seed 217 | 22.2 fps | 28.3 fps | 222 vs 283 flips in 600 refreshes |
| TUNNEL | 49.6 fps | 60.0 fps | 496 vs 600 flips in 600 refreshes |
| Lisp AV workers | 40.3 fps | 49.7 fps | 1,210 vs 1,490 flips in 1,800 refreshes |

## What changed

- **Maze 3D.** In `run maze`, option 2 now shows every recorded move on V2.
  For the baseline, start `(mz3-winner 1)` at the listener. Time from Space
  to the final flip, excluding loading, waiting for input and the goal cue.
  One PP draw shades the camera using 48 bytes of column data and a persistent
  row table. CORE manages the raster pages. The test compares the opening
  and goal images to the original for both strides and exercises a second
  display loan in the same task. Each stride leaves its own trail on the map.
- **Robo Maze.** Start slot 1, enter seed 217 and run the supplied pilot.
  After one second of warmup, the displayed decision counter advanced by
  83 instead of 65 in ten seconds. The game presents intermediate positions
  while the next Lisp decision runs and drains motion before changing floors
  or entering the editor. Player code still determines every decision.
- **TUNNEL.** After five seconds of warmup the sample covers a full 512-frame
  scroll cycle. Patching two immediate operands reduces the PP program from
  seven instruction pairs to five. Full RGB captures at publications 40, 128
  and 295 matched the earlier build, including the negative part of the scroll.
- **AV workers.** Option 4 spends time dispatching device calls in both
  processes. Caching validated descriptors brought the rate to 46.6 fps.
  Checking the stop flag and waiting for audio directly inside the loops
  removed further calls. A 100 ms audio check returned 4,410 non-silent
  frames. `(av-stop)` joined both workers and restored the desktop.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
