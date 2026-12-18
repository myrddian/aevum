<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 PP profiling implementation plan

**Goal** — Account for a frame on one four-lane PP and estimate independent DRAW overlap before choosing hardware.

**Architecture** — Use the existing C17 effect walk to collect bounded, optional observations.
Replay only the recorded work in the Odin host. Keep the frame timeline and every guest edge intact.

### Task 1 · Capture

- [x] Pass caller-owned storage through batch, watched and single-edge runs in
  `hardware/memory/machine_run.c` and both device tick paths. Never store a host pointer in guest state.
- [x] In `hardware/devices/gfx2_profile.c` record the actual walker deltas, band, clipped output
  interval and program issue counts. Observe successful texel, map and row-table reads in the PP.
  Separate logical reads from distinct locations and account for empty draws.
- [x] Compare monitor snapshots from identical runs with capture off and on, including the stepped path.
  Expect byte-identical files. Keep this check out of the default suites.

### Task 2 · Replay and inspect

- [x] Aggregate frame, band and draw records in `simulator/machine/gfx_profile.odin`.
  In a separate host scheduler, issue in order to one or two workers, respect output hazards,
  drain at transfers and band boundaries. Report waits separately from C.
- [x] Expose the same report via `--gfx-profile FILE` and paged MCP `gfx_profile`.
  Exercise capture, read and stop on V2 and explicit refusal on V1.

### Task 3 · Measure

- [x] Run `PATH="/usr/bin:$PATH" make bench-pp-v2` for identity scenes, streaming, Flux,
  Robo-Soccer, COPBLIT2 and LIBG2 text. Compare cold and warm samples and the minimum and oracle sizes.
- [x] Record methods, results and fit assumptions in `archive/research/perf-log.md`.
  Review ALM, memory port and burst constraints before recommending a hardware experiment.
- [x] Run `PATH="/usr/bin:$PATH" make test` before committing. No performance thresholds.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
