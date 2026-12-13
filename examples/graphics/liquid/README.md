<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIQUID

A glass sphere drifts through a sunset skyline at 640 × 480. Watch a tower
through the centre of the lens, then follow the same tower out to its rim.
The magnification varies across a single scanline.

```sh
PATH="/usr/bin:$PATH" make demo-liquid
```

| Key | Effect |
| --- | --- |
| Space | Pause or resume the animation |
| C | Toggle the Display Copper gradients, including while paused |
| G | Toggle the glass on the next rendered frame |
| Q | Return to the shell when launched from the shell |

Close the window to stop the boot demo. The kernel restarts a session
program when it exits. For a shell use `build/liquid.img` with the same
V2 options and enter `run /DEMO/LIQUID`.

## Rendering

- [The generator](art.py) builds an indexed panorama, two optical
  coordinate fields, a mask, a sine table, row offsets and colour ramps.
  It stores no animation frames. The guest uploads 519,168 bytes to
  VRAM once. The `CORE_MANAGED` texture and row views use the hardware
  cache. The demo, tests and benchmark run on the minimum V2 configuration
  with 64 KiB of input TRAM.
- [The guest](main.c) installs 960 Display Copper moves once. The same
  two palette entries produce the sky, sun and water colours across the
  scanlines. The background PP program uses ROWTAB to change horizontal
  scroll only below the shoreline.
- The lens program uses one packed scroll offset to align three wrapping
  TEX.LIN fields with the lens. It adds the moving origin to two of them,
  then uses TEX.REG to fetch the panorama
  at that pixel's refracted coordinates. The mask selects the rim or the
  sampled colour and suppresses writes outside the sphere. The glass samples
  the still panorama, so the moving ripples appear only outside the lens.
  V1 can change affine coefficients by row. Its fixed sampler cannot feed
  two per-pixel texture results back as the address of a third fetch.
- The two draws share one band group. CORE submits once and waits for
  STARTED so the following frame can queue before publication.

## Verification

```sh
PATH="/usr/bin:$PATH" make test-liquid bench-liquid
```

[The test](../../../tests/benchmarks/liquid.py) checks a paused RGB frame
against an independent calculation, toggles each effect and exits to the
shell. The benchmark checks a complete 512-frame cycle. A second pass
waits for publication before reading FRAME_COST so the measurement includes
managed cache fills. The live pass queues at STARTED to measure cadence.

On the minimum V2 simulator the live pass published 512 pictures in 512
refreshes. Recording and submission averaged 58,382 guest edges. Device work
averaged 246,261 edges and peaked at 247,383 against a 266,667-edge refresh
interval. CPU and device work overlap.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
