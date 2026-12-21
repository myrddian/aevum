<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Protected V2 batching and demo profiles

## Protected default results

The protected default kernel passes all four original limits in
[demo_rates.py](../../tests/integration/gui/demo_rates.py). These counts are emulator measurements.
The test uses the minimum V2 memory configuration and a 60 Hz display. The results here
include the compact upload lock checks and the sequencer completion fix. The profiles
below preserve the earlier intermediate measurements.

| Workload | Result | Required |
| --- | --- | --- |
| Maze 3D winner | 32 moves in 129 refreshes, second run 4 in 19 | 32 in 140 |
| Robo Maze, seed 217 | 264 flips and 76 decisions in 600 refreshes | 250 and 75 |
| Lisp AV workers | 1,401 flips in 1,800 refreshes | 1,350 |
| TUNNEL | 600 flips in 600 refreshes | 600 |

Protected driver calls batch uploads, ownership checks and polling as described below.
The disk driver rechecks the directory sector at a cached slot and invalidates hints after writes.
Robo Maze updates the changed HUD fields. The Lisp dispatcher batches up to 32 steps and keeps
collection safe points between steps. A long DOLIST validation yields every eight cells so
a ready peer advances within the existing time bound. Giving every interpreted operation
a shorter quantum reduced AV to 1,326 flips. The narrower change also passed the Lisp
runtime tests, including the collector peer with 24 frames and zero missed frames.

## Initial measurements before the remaining changes

Batching LIBGFX gates alone gave the AV workers 296 more flips in 30 seconds.
These intermediate runs establish where further work was needed.

| Workload | Refreshes | Before | Batched | Required |
| --- | ---: | ---: | ---: | ---: |
| Maze 3D winner | 140 | 27 moves | 27 moves | 32 moves |
| Robo Maze, seed 217 | 600 | 190 flips, 56 decisions | 198 flips, 58 decisions | 250 flips, 75 decisions |
| Lisp AV workers | 1,800 | 861 flips | 1,157 flips | 1,350 flips |
| TUNNEL control | 600 | 600 flips | 600 flips | 600 flips |

## What changed

[LIBGFX](../../system/libgfx/v2_commit.c) asks the [graphics driver](../../kernel/gfx_gates.c)
to retire started parts and prepare the next submission in one protected call.
[Kernel ABI v19](../../spec/abi/kernel-v19.md) defines GATES. The normal COMMIT and page tracker
still run. An active lease, a lease author or an armed part that has yet to start requires the
original gate operations. A declined request changes no register, slot or list word.

| Workload | GATES calls | Total system calls | Kernel entries per visible flip before | After |
| --- | ---: | ---: | ---: | ---: |
| Maze 3D | 0 | 3,601 | 178.5 | 178.5 |
| Robo Maze | 200 | 18,609 | 164.7 | 144.9 |
| AV workers | 1,157 | 83,749 | 153.7 | 100.4 |

Entries count native instruction address transitions into the kernel, including device faults,
system calls and interrupts. Calls to GATES are requests, including any that fall back.
Counts include background tasks. Normalizing by visible flips captures work that never presents.

## Where the clocks went

The display refreshes every 266,666 or 266,667 emulator clocks. A frame can publish only at
a blank after it becomes ready. Graphics work can overlap CPU work. Do not add the columns
of the next two tables together.

| Workload | Median clocks between starts | Median start to ready | Published at first blank | At second blank |
| --- | ---: | ---: | ---: | ---: |
| Maze 3D | 1,329,806 | 119,106 | 0 | 27 |
| Robo Maze | 301,598 | 126,143 | 48 | 150 |
| AV workers | 361,927 | 18,822 | 1,083 | 74 |

The last Maze frame was still running. One Robo Maze frame was ready but had yet to publish.
A start belongs to the current refresh. The first blank is the next display boundary.
Start-to-ready includes time waiting for an earlier page. It uses the actual ready transition,
since the command profiler's edge total excludes the frame base and shared memory term.

| Workload | CPU clocks | WAITIRQ | Active kernel | Collector helpers | Object and pair access |
| --- | ---: | ---: | ---: | ---: | ---: |
| Maze 3D | 37,333,334 | 20.1% | 18.5% | 17.9% | 13.8% |
| Robo Maze | 160,000,000 | 10.1% | 33.6% | 5.2% | 11.1% |
| AV workers | 480,000,000 | 1.1% | 32.1% | 11.6% | 12.8% |

These are shares of the whole interval. Active kernel excludes the idle loop.
Collector helpers include shading, marking, tracing, sweeping and gray-set handling.
Object validation, header lookup, stores and pair access are separate. Function costs are
exclusive, so a collector calling an object helper does not also receive its clocks.
A program counter alone cannot distinguish tasks with overlapping user mappings. User
function groupings use the foreground program's ELF and are estimates. WAITIRQ comes from
the separate opcode profile. It includes time waiting for events such as frame publication.

### Maze 3D

The [native view](../../examples/lisp/maze-view.c) uses GFXCORE and LIBG2. It waits for
CORE_PUBLISHED after submitting. All 27 completed frames started five refreshes apart.
The median frame was ready **68,311 clocks after** the first eligible boundary. The smallest
miss was 22,877 and the largest was 104,177 clocks. The measured path bypassed LIBGFX gate batching entirely.

There were 28 graphics commits, 476 upload opens, 1,219 SESSION checks, 474 ProgramLock
and 474 ProgramUnlock calls. The 17 opens per commit and repeated session checks are the
first place to look. Measure coalescing adjacent uploads and validating one bounded span
under the same ownership check. Preserve the epoch check on every independently resumable span.
The median miss is about 4.27 ms at this clock. Reaching four refreshes consistently requires
bringing the long cases forward too.

### Robo Maze

The median start-to-ready time was 126,143 clocks. The median ready time fell 7,080 clocks
past the first blank. Of 198 intervals between starts, 126 were a single refresh apart.
The longest gap between visible flips ran from refresh 53 to 101. A second profile of the
45 interior refreshes found zero flips and 2,226 of 2,999 samples in the kernel (74.2%).
[Sector copy-out](../../kernel/scsi.c) took 417 samples. Directory name folding and comparison
took 201 and 166 respectively. The 90 collector samples account for 3.0% of that interval.

Investigate repeated file walks and sector copies during [music loading](../../examples/lisp/robo-maze/music.c).
The loader steps synchronously until a track is ready. The trace establishes filesystem work
during the stall but does not resolve the filename. Measure the load separately before changing
the disk driver. At the average rate outside that 48-refresh gap, the game would still
fall short of 250 flips. The regular decision and render path also needs attention.

### AV workers

The renderer charged 18,822 clocks per submission and 93.6% of visible frames published at the
first blank. The 1,157 recorded starts averaged 414,395 clocks between starts. The target requires
about 355,556 clocks per flip. The median interval was 361,927 clocks, with long gaps up to
1,571,288 clocks. The median alone hides the slower periods.

There were 19,242 TimeEdges calls, 15,858 KeyAvail polls, 16,195 SESSION checks and 6,936 FENCE
polls. The two kernel functions protected_fast_syscall and ProtectedExit together accounted
for 51.26 million clocks (10.7%). The first experiment should combine repeated clock and input
polling in the [listener](../../system/lisp/repl.c) and [worker wake scan](../../system/lisp/process_wait.c)
where they observe the same state. Keep wake deadlines and input latency tests unchanged.
Compare against combining redundant graphics status reads in a single guarded operation.
The slow 150-refresh windows also spend more time in collector helpers. This correlation alone
does not establish how much changing collection would save.

## Measurement and verification

The baseline was the protected working tree on feat/user-mode immediately before GATES.
Both builds used the [demo rate tests](../../tests/integration/gui/demo_rates.py), the default
disk in volatile mode, emulator_2, 64 KiB input TRAM and the emulator's 16 MHz time base.
These are emulator measurements. They do not predict a fitted MiSTer core's CPU frequency.

Run the winner, factory, workers and tunnel functions separately because the first failed
assertion stops the aggregate test. Use the same setup, seed and start key as each function.
Capture profile_start in sampled mode every 11,003 edges, resetting every 150 refreshes
(140 for winner), alongside gfx_profile. No samples were dropped. Repeat the windows in exact
opcode mode. All visible flip positions matched. The stall profile used 4,001 edges per sample.

Two temporary host observers counted native addresses and transitions, and recorded start,
ready and publication in the V2 frame simulator. Their per-window MCP reports matched the
uninstrumented runs byte for byte. The guest, repository emulator and RTL were unchanged by
these observers. The system-call counts agreed with the exact SYSCALL dispatch totals.

Protected model tests passed at 16 and 32 MiB. Kernel timing, LIBG2, LIBGFX V2, identity,
hold, both scene-lease tests and the compact GUI passed. The separately run disk adapter RTL
test replayed 1,122 reference trace lines and 13 host transfers. This was a peripheral test.
There was no FPGA fit, protected RTL rerun or board run for this change.

## Follow-up with protected row uploads and polling

The starting point for this comparison is the GATES build above. Both runs used
the same 16 MHz emulator, 64 KiB input TRAM, volatile disk and refresh windows.
The demo programs, collector and collection schedule were unchanged.

| Window | GATES | With row uploads and polls | Required |
| --- | ---: | ---: | ---: |
| Maze 3D, 140 refreshes | 27 moves | 32 moves by refresh 132 | 32 |
| Robo Maze, seed 217, 600 refreshes | 198 flips, 58 decisions | 200 flips, 58 decisions | 250 flips, 75 decisions |
| AV workers, 1,800 refreshes | 1,157 flips | 1,177 flips | 1,350 flips |
| TUNNEL control, 600 refreshes | 600 flips | 600 flips | 600 flips |

| Workload | System calls before | After | Kernel entries per visible flip before | After |
| --- | ---: | ---: | ---: | ---: |
| Maze 3D | 3,601 | 3,010 | 178.5 | 120.8 |
| Robo Maze | 18,609 | 18,078 | 144.9 | 143.4 |
| AV workers | 83,749 | 65,546 | 100.4 | 82.7 |

The exact call counter and the uninstrumented MCP run produced identical profile reports
in each window. All three visible-flip checks completed without new upload or commit refusals.

### Maze 3D

The 16 text rows per move come from [LIBTEXT](../../system/libtext/record.c).
The [GFXCORE deferred uploader](../../system/libgfxcore/upload.c) was splitting
each run into separate LIBG2 asset calls. Changing only the older LIBG2 atlas path
and adding the faster single-row call got 28 moves. Passing the complete run to
the driver lets it validate the allocation once and submit up to four rows per
protected entry. The camera upload remains separate. Each row still requires a
hardware OPEN and the usual VRAM locks.

The trace counted 168 PUSH calls and zero separate GraphicsUploadOpen calls,
compared with 476 GraphicsUploadOpen calls before. SESSION calls fell from 1,219
to 317. Of the 31 intervals between moves, 28 took four refreshes and three took
five. Both runs of the winner test passed their initial and final picture hashes.
The second run took 21 refreshes for four moves. After the first exit the desktop
was ready at its existing deadline. The cold Lisp prompt appeared on the fifth
quarter-second check after that deadline. Only that first prompt check allows
the extra quarter second.

### Robo Maze

The longest gap was 47 refreshes, between refreshes 52 and 99.
The earlier file-loading stall remains worth investigating. The measured
collector helpers accounted for 8.27 million of 160 million clocks (5.2%).
Even at zero cost for those helpers the workload would still need other savings.

### AV workers

The listener combines a check for idle input and a clock sample for one waiter
scan. The 19,242 TimeEdges and 15,858 KeyAvail calls became 4,785 TimeEdges,
746 KeyAvail and 16,778 combined requests. A possible key still takes the
ordinary input path. Graphics SESSION and FENCE calls fell from 23,131 to 11,777
with another 6,095 combined POLL requests. Hardware slot checks still account
for 9,633 protected entries.

The twelve 150-refresh windows yielded 112, 113, 71, 108, 115, 71, 101, 122,
71, 101, 122 and 70 visible flips. Every third window (7.5 seconds between
slow windows) spent 19.9 to 20.6 percent of samples in collector helpers.
The entire run averaged 39.23 flips per second against a target of 45.
Object access accounted for 61.12 million clocks, collector helpers for
56.82 million and protection for 73.25 million out of 480 million.
These exclusive categories follow the earlier attribution rules. The timing
correlation does not isolate the cause of the periodic slowdown.

Separate checks past the two failed rate assertions reproduced the same counts.
Robo Maze accepted pause. AV workers produced 4,410 non-silent audio frames in
1.6 million clocks, closed both devices and returned to the desktop.
