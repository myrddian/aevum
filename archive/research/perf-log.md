<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Performance log

The owner asked on 2026-11-29 for benches to be run after each task while the block operations, glyph plane, Blitter v2 and Plan G1 are built. They are measurements, not tests: each was run on its own on the M1 Max reference host, with no other build or test running. Guest numbers are clock edges at 16 MHz, where a frame is 266,666 edges.

## 2026-11-29: block operations, after Task 4 (branch block-ops, 2dafb89)

**Line operations.** These are edges for each further unit inside a 32-unit chunk.

| Operation | Target | Before (Task 1) | Now | ADR target |
| --- | --- | ---: | ---: | ---: |
| MOVEW | RAM to RAM | 26 | 8 | ≤ 9 |
| MOVEW | draw page | 26 | 10 | ≤ 10 |
| FILLW | RAM | 21 | 5 | ≤ 5 |
| MOVEW, 1 unit | RAM | 118 | 46 | ≤ 70 |

**Rectangle operations.**

| Case | Edges | Edges per byte | Note |
| --- | ---: | ---: | --- |
| MOVER 320 × 240, RAM to draw page | 196,525 | 2.56 | Target ≤ 200,000. About 0.74 frame |
| MOVER 320 × 240, RAM to RAM | 177,311 | 2.31 | |
| FILLR 320 × 240, draw page | 137,110 | 1.79 | |
| MOVEK 320 × 240, draw page | 812,727 | 10.58 | Keyed, byte by byte, 10 per further byte |
| Longest span without an interrupt point | 820 | | Limit ≤ 937 |

**Lisp primitives.**

| Primitive | Edges per unit |
| --- | ---: |
| `copy-byte-vector-range` | 9.96, using MOVEB; the word path would be about 3, a follow-up |
| `fill-byte-vector-range` | 6.12 |
| `copy-byte-rect`, 64 × 48 | 2.95 |
| `copy-byte-rect-key` | 10.23 |
| `fill-byte-rect`, 64 × 48 | 1.93 |
| `copy-vector-range`, per element of a general vector | 224 |

**Console** (`make bench-console`). Unchanged from PR #30. The kernel still links the scalar `string.c`, and giving it the block path is a follow-up.

| Operation | Clocks |
| --- | ---: |
| `aevum_putc`, no scroll | 647 |
| Scroll, a newline at the bottom | 64,305 |
| `Print` of a line that scrolls | 85,274 |
| `ConClear` | 66,452 |
| Longest interrupts-off span | 8,295 |

**Emulator** (`make test-emulator-performance`). Baseline from Task 1: duel 38.85 and panel 39.92.

| Workload | Guest MHz | p99 frame work |
| --- | ---: | ---: |
| Robo-Soccer duel | 39.30 | 7.07 ms |
| 1024 × 768 panel | 40.12 | 6.86 ms |

## 2026-11-29: block operations, final fix wave (branch block-ops)

**Rectangle entry.** MOVER and MOVEK now also refuse a source that meets the descriptor (ruling R12). That adds 2 edges to every full entry of those two operations, and nothing to a continuation or to FILLR. The bench now also prints each whole rectangle's first chunk.

| Case | Edges | First chunk | Longest span |
| --- | ---: | ---: | ---: |
| MOVER 320 × 240, RAM to draw page | 196,527 | 190 | 334 |
| MOVEK 64 × 8 =, strides `0x10000` | 6,407 | 614 | 750 |
| MOVEK 8 × 200, draw page to draw page | 20,603 | 325 | 820 |

The longest measured first chunk is 614 edges, and the longest measured span is still 820, under the limit of 937. MOVER of one unit in RAM went from 90 to 92 edges.

**Lisp primitives.** The byte-vector copy and fill now call the profiled libc `memmove` and `memset`, so aligned ranges take MOVEW and FILLW.

| Primitive | Before | Now (edges per unit) |
| --- | ---: | ---: |
| `copy-byte-vector-range` | 9.96 | 3.09 |
| `fill-byte-vector-range` | 6.12 | 1.56 |

## 2026-11-29: glyph plane, after Task 1 (branch glyph-plane)

The glyph plane's memories, registers and composition (ADR 0030 §1–§3). The benches draw no glyphs, so the plane stays disabled and composition skips it. Each bench was run twice on its own. The "before" column was measured on this branch at 0449d36, just before the change.

**Emulator** (`make test-emulator-performance`). Last entry: duel 39.30 and panel 40.12.

| Workload | Before | Run 1 | Run 2 | p99 frame work, run 2 |
| --- | ---: | ---: | ---: | ---: |
| Robo-Soccer duel | 39.50 MHz | 38.89 MHz | 39.22 MHz | 7.12 ms |
| 1024 × 768 panel | 40.44 MHz | 39.96 MHz | 40.33 MHz | 6.82 ms |

**Video** (`make bench-video`), host nanoseconds.

| Case | Before | Run 1 | Run 2 |
| --- | ---: | ---: | ---: |
| `compose_ns` | 716,791 | 745,187 | 741,083 |
| `copper_compose_ns` | 742,271 | 771,000 | 770,813 |
| `render_ns`, code not changed | 2,915,833 | 3,026,000 | 3,014,624 |

Compose rose by about 3–4 %, but render, whose code this task did not touch, rose by as much, so most of that is host variance. Guest MHz stays inside the spread of the earlier entries.

## 2026-11-29: glyph plane, after Task 2 (branch glyph-plane)

The Blitter completion interrupt (source 7) and Blitter operand locks that wait instead of refusing (ADR 0030 §6). The lock comparison is the same one as before, now answering not ready, and retirement sets one more PENDING bit, so no change is expected. Each bench was run once on its own.

**Emulator** (`make test-emulator-performance`). Last entry: duel 39.22 and panel 40.33.

| Workload | Now | p99 frame work |
| --- | ---: | ---: |
| Robo-Soccer duel | 39.34 MHz | 7.16 ms |
| 1024 × 768 panel | 40.21 MHz | 6.85 ms |

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 740,687, `copper_compose_ns` 769,000, `render_ns` 3,016,291, `blit_ns` 212,667 for 1,579,040 edges. All are within the spread of the Task 1 runs.

## 2026-11-29: glyph plane, after Task 4 (branch glyph-plane)

The software side of ADR 0030: LIBGFX glyph calls, LIBGFX blits and fills banded to at most 32,768 edges that sleep in the kernel's new `BlitWait`, the kernel's source 7 handler and MCP `glyph_read`. The emulator and video code did not change, so no change is expected. Each bench was run once on its own.

**Emulator** (`make test-emulator-performance`). Last entry: duel 39.34 and panel 40.21.

| Workload | Now | p99 frame work |
| --- | ---: | ---: |
| Robo-Soccer duel | 39.43 MHz | 7.54 ms |
| 1024 × 768 panel | 40.22 MHz | 6.88 ms |

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 736,312, `copper_compose_ns` 760,416, `render_ns` 2,997,353, `blit_ns` 210,666 for 1,579,040 edges. All are within the spread of the Task 1 and Task 2 runs. The video bench drives the Blitter through raw registers, so banding does not apply to it.

## 2026-11-29: glyph plane enabled, final review (branch glyph-plane)

`make bench-video` gained a case that composes 1024 × 768 frames with the glyph plane off and then on, 128 × 48 opaque cells at 8 × 16, over the same scene. It reports host time only. Each run was the whole bench on its own, median of 60 frames.

| Run | `glyph_off_compose_ns` | `glyph_on_compose_ns` |
| ---: | ---: | ---: |
| 1 | 715,958 | 1,227,646 |
| 2 | 712,437 | 1,212,770 |
| 3 | 708,625 | 1,226,354 |

The enabled plane adds about 0.5 ms (0.51 to 0.52 ms) to each composed frame on this host, roughly 1.7 times the plane-off time with the scene included. The final review's standalone measurement, without the scene, was 0.82 ms on against 0.30–0.44 ms off.

## 2026-11-29: Blitter v2, after Task 1 (branch blitter-v2)

The register page and the destination logic stage (ADR 0031 §1–2). Each write now passes a 2-bit function in the blit's transfer loop, and a mode other than replace takes a separate row loop, so replace mode runs the v5 path. No change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`). Last entry: duel 39.43 and panel 40.22. The first run gave a duel of 36.37 MHz and a panel of 40.02, which is host variance; a rerun gave the figures below.

| Workload | Now | p99 frame work |
| --- | ---: | ---: |
| Robo-Soccer duel | 39.42 MHz | 7.38 ms |
| 1024 × 768 panel | 40.10 MHz | 7.01 ms |

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 747,333, `copper_compose_ns` 775,208, `render_ns` 3,024,291, `blit_ns` 214,125 for 1,579,040 edges, `glyph_off_compose_ns` 751,208 and `glyph_on_compose_ns` 1,352,312. All are within the spread of the earlier entries. The bench's blit is a replace-mode fill, so it does not exercise the logic modes yet.

## 2026-11-29: Blitter v2, after Task 2 (branch blitter-v2)

The expand operation (START 4, ADR 0031 §2). It adds a bit-select row loop in its own file and a case in the transfer loop. Copy, fill and key copy in replace mode keep their v5 path, so no change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`), one run: duel 39.43 MHz with p99 frame work 7.25 ms, panel 40.10 MHz with 6.91 ms. Both equal the Task 1 entry.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 745,417, `copper_compose_ns` 771,187, `render_ns` 3,024,896, `blit_ns` 214,875 for 1,579,040 edges, `glyph_off_compose_ns` 745,125 and `glyph_on_compose_ns` 1,361,854. All are within the spread of the Task 1 entry. The bench's blit is a replace-mode key copy, so it does not exercise expand. A full-page expand case is left to Task 6, which owns the bench cases.

## 2026-11-29: Blitter v2, after Task 3 (branch blitter-v2)

The line operation (START 5, ADR 0031 §2). It adds a Bresenham stepper in its own file and a branch at admission and in the cost. Copy, fill, key copy and expand keep their paths, so no change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`), one run: duel 39.80 MHz with p99 frame work 7.10 ms, panel 40.32 MHz with 7.11 ms. Both are within the spread of the Task 2 entry.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 747,875, `copper_compose_ns` 765,208, `render_ns` 3,024,312, `blit_ns` 214,083 for 1,579,040 edges, `glyph_off_compose_ns` 749,437 and `glyph_on_compose_ns` 1,282,750. All are within the spread of the earlier entries. The bench has no line case yet. The 1,000-line case is left to Task 6, which owns the bench cases.

After the Task 3 fix round (rulings B-R8 and B-R9: every Bresenham step walked, and raw line destinations), each bench was run on its own. **Emulator:** duel 39.63 MHz with p99 7.30 ms, panel 40.63 MHz with 6.78 ms. **Video:** `compose_ns` 770,083, `copper_compose_ns` 775,395, `render_ns` 3,109,354, `blit_ns` 215,250 for 1,579,040 edges, `glyph_off_compose_ns` 736,270 and `glyph_on_compose_ns` 1,276,291. All are within host spread. The bench still has no line case.

## 2026-11-29: Blitter v2, after Task 4 (branch blitter-v2)

The descriptor queue and its vertical-blank start (ADR 0031 §3). Each video tick now makes one status-word test before the Blitter countdown, and the vertical blank one more. Single STARTs keep their path, so no change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`). The first run gave a duel of 37.84 MHz (p99 7.54 ms) and a panel of 38.96 MHz (7.17 ms). A rerun gave a duel of 39.05 MHz with p99 frame work 7.29 ms and a panel of 39.54 MHz with 7.27 ms. Both runs are within host spread of the Task 3 entries (39.4–39.8 and 40.1–40.6), at the low end.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 762,812, `copper_compose_ns` 778,187, `render_ns` 3,075,458, `blit_ns` 215,417 for 1,579,040 edges, `glyph_off_compose_ns` 752,583 and `glyph_on_compose_ns` 1,281,917. All are within the spread of the earlier entries. The bench has no queue case yet. The 200-icon queue case is left to Task 6, which owns the bench cases.

After the Task 4 fix round (ruling B-R2': the descriptor is fetched half by half over 48 edges, and the machine's quiet-edge window now stops at every fetch edge of a running queue), each bench was run on its own. **Video:** `compose_ns` 775,479, `copper_compose_ns` 785,645, `render_ns` 3,121,124, `blit_ns` 217,854 for 1,579,040 edges, `glyph_off_compose_ns` 759,313 and `glyph_on_compose_ns` 1,306,104. **Emulator:** the duel ran at 36.3–37.2 MHz (p99 7.57–8.51 ms) and the panel at 37.2–38.4 MHz (7.32–7.43 ms) over four runs. The host was slower during this session. The previous commit, 378142a, measured back to back gave a duel of 37.22 MHz and a panel of 38.16 MHz, the same within spread, so the change costs nothing measurable when no queue runs.

## 2026-11-29: Blitter v2, after Task 5 (branch blitter-v2)

Raster regions and the display Copper targets for the glyph plane and the regions (ADR 0031 §4). Each composed row now makes two flag tests for Copper moves and one call that returns the framebuffer row unchanged while every enabled region shows its pixels in place, as region 0 does at reset. A remapped row is built with two copies per covering region. Each run was on its own, with the 362258e binaries ("before") and this commit's ("after") run back to back, alternating.

**Emulator** (`make test-emulator-performance`):

| Run | Duel | Panel |
| --- | ---: | ---: |
| Before 1 | 36.85 MHz (p99 8.26 ms) | 38.56 MHz (8.24 ms) |
| After 1 | 37.70 MHz (7.55 ms) | 39.51 MHz (7.06 ms) |
| Before 2 | 38.58 MHz (7.51 ms) | 39.42 MHz (7.06 ms) |
| After 2 | 39.32 MHz (7.27 ms) | 39.84 MHz (7.04 ms) |

**Video** (`make bench-video`), host nanoseconds, before then after: `compose_ns` 750,687–752,145 and 754,646–754,688, `copper_compose_ns` 771,812–773,791 and 772,979–773,542, `glyph_off_compose_ns` 752,833–753,916 and 755,458–757,146, `glyph_on_compose_ns` 1,281,896–1,289,270 and 1,287,708–1,289,812. `render_ns` and `blit_ns` are unchanged. The identity path costs about 0.4 % of a compose, within host spread. The bench has no remapped-region case yet; Task 6 owns the bench cases.

## 2026-11-29: Blitter v2, after Task 6 (branch blitter-v2)

Snapshot v15 with ABI 18, the LIBGFX Blitter v2 calls, the kernel's task-end region reset, and the bench cases of ADR 0031 §7. The emulator's hot paths are unchanged, so no change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`), two runs: duel 39.35 and 39.30 MHz (p99 7.26 and 7.14 ms), panel 40.15 and 39.54 MHz (6.94 and 7.35 ms). Both are within the spread of the Task 5 entry.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 731,896, `copper_compose_ns` 760,437, `render_ns` 2,975,812, `blit_ns` 210,145 for 1,579,040 edges, `glyph_off_compose_ns` 740,417 and `glyph_on_compose_ns` 1,272,833, all within spread. The new cases:

| Case | Blitter edges | CPU edges issuing | Host ns |
| --- | ---: | ---: | ---: |
| Full-page expand, 1024 × 768 from a 128-byte-stride 1-bit page | 890,912 | 132 | 5,739,250 |
| 1,000 lines up to 50 pixels each way, one queue | 149,334 | 138,425 | 845,250 |
| 200 icon copies, 32 × 32, one queue | 476,800 | 27,725 | 2,385,584 |
| Compose with four remapped regions (identity 735,145) | — | — | 767,333 |

The CPU edges are a hand-packed native program from load to HALT: ten register stores for the expand, and for a queue one MOVEW of the descriptors from RAM into scratch plus the BLIT_QUEUE store, about 11.5 edges per descriptor word, so 138 per entry. LIBGFX's `gfx_queue_add` costs more per entry, because it clips and stores each word; this bench does not measure it. The host column ticks the devices once per edge with nothing sampled in between, so it is mostly the per-edge tick cost, about 5 ns, not the Blitter's own work, and the machine's quiet-edge window skips most of these edges in a real run. Four remapped panes cost about 32 µs, 4 %, over the identity compose.

## 2026-11-29: Blitter v2, after the final fix wave (branch blitter-v2)

The final review's fixes: LIBGFX applies its logic mode on the CPU paths too (ruling B-R18), BLIT_QUEUE_CONTROL bit 0 is one-shot (ruling B-R19), and the tests and texts the review asked for. The emulator gains one register write when a queue starts waiting. LIBGFX's replace-mode spans keep their path behind one mode test. No change is expected. Each bench was run on its own.

**Emulator** (`make test-emulator-performance`), one run: duel 39.50 MHz with p99 frame work 7.55 ms, panel 40.28 MHz with 6.89 ms. Both are within the spread of the Task 6 entry.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 743,833, `copper_compose_ns` 779,604, `render_ns` 3,019,250, `blit_ns` 214,062 for 1,579,040 edges, `glyph_off_compose_ns` 754,541 and `glyph_on_compose_ns` 1,285,979, all within spread. The Blitter v2 cases are unchanged in edges: the expand 890,912 Blitter edges and 132 CPU edges (5,728,292 ns), 1,000 lines 149,334 and 138,425 (831,625 ns), 200 icons 476,800 and 27,725 (2,462,000 ns). Four remapped regions composed in 787,374 ns against 754,021 for the identity table, about 4 % more, as before.

## 2026-11-29: bus-idle counters (branch bus-idle)

Host-only counters of the edges the CPU leaves the main bus free (ABI v18, ruling I-R1), and their report from the benches. Findings are in [bus-idle-2026-11-29.md](bus-idle-2026-11-29.md). Each bench was run on its own.

**Emulator cost** (`make test-emulator-performance`), four runs each, alternating a build of 1640765 with this branch: duel 39.16, 38.67, 39.07 and 38.88 MHz before, 38.87, 38.48, 38.98 and 39.02 after; panel 39.68, 39.48, 39.58 and 39.73 before, 39.48, 39.39, 39.76 and 39.20 after. The means differ by 0.3 % and 0.4 %, within host spread. A first, branching version of the count cost about 2 %; the committed one is two branch-free adds on every edge.

**Free edges.** Idle edges present no transaction and latch none for the MIR. The prefetch share latches a prefetch on them, and the empty share nothing.

| Workload | Bench | Idle | Prefetch | Empty | Edges in idle runs ≥ 3 |
| --- | --- | ---: | ---: | ---: | ---: |
| Robo-Soccer duel | `test-emulator-performance` | 25.07 % | 7.78 % | 17.30 % | 13.28 % |
| 1024 × 768 panel | `test-emulator-performance` | 24.39 % | 8.00 % | 16.39 % | 11.63 % |
| Lisp REPL path, one `dotimes` form (mostly fixed REPL cost) | `bench-blocks` | 21.56 % | 7.25 % | 14.30 % | 9.57 % |
| Native ALU loop, cached stack | `bench-blocks` | 15.63 % | 15.62 % | 0.00 % | 0.00 % |
| MOVEW 4,096, RAM | `bench-blocks` | 34.26 % | 0.34 % | 33.93 % | 13.35 % |
| MOVEW 4,096, draw page | `bench-blocks` | 46.37 % | 0.28 % | 46.09 % | 12.25 % |
| MOVER 320 × 240, RAM | `bench-blocks` | 27.92 % | 0.34 % | 27.58 % | 5.73 % |
| MOVER 320 × 240, draw page | `bench-blocks` | 34.97 % | 0.31 % | 34.66 % | 5.60 % |

The run column for the duel and panel comes from `make bench-bus-idle`, which traces 30 more frames of each edge by edge. The other block-bench rows are unchanged by this branch.

## 2026-11-29: GUI G1, after Task 1 (branch gui-g1)

`ConResize`, `ConCursor`, `DiskFree` and the console events of kernel ABI v6. The console's write paths are unchanged. `ConPush` and the FIFO's delivery share a new enqueue routine. Each bench was run on its own.

**Console** (`make bench-console`), clocks per operation, before (a8cf7af) then after. Two runs after gave identical figures.

| Operation | Before | After | Masked max before | Masked max after |
| --- | ---: | ---: | ---: | ---: |
| `aevum_putc`, no scroll | 653 | 659 | 1,545 | 2,278 |
| `aevum_puts` of 40 chars | 9,433 | 9,642 | 7,797 | 7,964 |
| Scroll (newline at bottom) | 64,375 | 64,420 | 5,619 | 5,636 |
| `Print` line, scrolls | 85,623 | 85,858 | 7,760 | 7,927 |
| `ConPutAt` | 934 | 933 | 1,554 | 1,553 |
| `ConClear` | 66,481 | 66,646 | 7,600 | 7,600 |

Everything is within 2.3 %. No source on these paths changed, so the drift is most likely code layout in the larger kernel image. The `aevum_putc` masked maximum rose by 733 clocks, which is still short of the 7,964-clock masked span of `aevum_puts`. Its cause was not investigated. No bench resizes a console yet. A resize's longest masked span is its swap, which recopies at most 64 rows of 128 cells when the console was written during the copy.

**Emulator** (`make test-emulator-performance`), two runs each on the same host session: before (a8cf7af) duel 36.53 and 36.14 MHz, panel 37.30 and 36.97 MHz; after duel 36.70 and 36.19 MHz, panel 37.30 and 37.26 MHz. These are the same within spread. The host ran about 7 % slower than in the bus-idle entry for both builds.

## 2026-11-29: GUI G1, Task 1 fix round 1 (branch gui-g1)

The resize no longer copies in bulk with interrupts off. Its passes over the rows retry, its writers pause after 4 of them, and the input's queue moves 32 words at a time. `ConCells` detects a resize by a resize counter, and `vcon_row` stays inside the grid for any row. `ConClear` restarts after a resize and homes the cursor in a step of its own. `bench-console` gains two resize phases, 20 resizes each between 128 × 64 and 80 × 30. It also gains a `masked at` column: the NPC 3,000 clocks into the phase's longest masked span, or 0 for a shorter one. These are measurements only, and nothing asserts them. The bench was run on its own.

| Operation | Clocks/op, a8cf7af | Clocks/op, now | Masked max | Longest span is in |
| --- | ---: | ---: | ---: | --- |
| `aevum_putc`, no scroll | 653 | 674 | 1,560 | — |
| `aevum_puts` of 40 chars | 9,433 | 9,434 | 7,887 | `vcon_write` |
| Scroll (newline at bottom) | 64,375 | 67,447 | 5,802 | the repaint |
| `Print` line, scrolls | 85,623 | 88,427 | 7,848 | `vcon_write` |
| `ConPutAt` | 934 | 961 | 1,568 | — |
| `ConClear` | 66,481 | 68,553 | 7,817 | `clear_row` |
| `ConResize`, quiet console | — | 220,847 | 12,401 | `next_page`, the pool scan of `PagesAlloc` |
| `ConResize`, printer running | — | 480,151 | 11,383 | `next_page`, the pool scan of `PagesAlloc` |

- **The resize's own spans.** The longest span in both resize phases is the pool allocator's scan for the new run. `ConCreate` makes the same `PagesAlloc` call with interrupts off. A one-off run excluded spans sampled inside the pool routines. The resize's own longest span was then 4,320 clocks quiet and 5,163 with the printer, both in `memcpy` of a row or a queue chunk. The printer phase's clocks per operation include the printer's own time.
- **The write paths.**
  - `aevum_putc` and `ConPutAt` gain about 21–27 clocks a call for the writers' pause check (`vcon_write_target`).
  - Scroll and `Print` are 3–5 % slower. The safe `vcon_row` measured about 730 clocks a scroll in its first form. The committed form keeps the in-range path to its one test.
  - The idle phase is a spin loop whose code did not change, yet it is 2.5 % slower: 848,450 clocks against 827,363. Layout of the larger image accounts for at least that much.
- **The `ConClear` span is back under the limit:** 7,817 clocks, where the first form of the restart had 8,523.

## 2026-11-29: GUI G1, Task 1 fix round 2 (branch gui-g1)

The resize gives up with -6 after 8 failed passes. The input events posted during a resize are copied 32 words per lock before each try at the swap, and the swap takes at most 32 of them. The ConClear loop is split into a step function. `bench-console` gains a third resize phase: 128 × 64 to 128 × 63 and back with the printer running, the longest pass over the widest rows. The bench was run on its own.

| Operation | Clocks/op | Masked max | Longest span is in |
| --- | ---: | ---: | --- |
| `aevum_putc`, no scroll | 678 | 1,561 | — |
| `aevum_puts` of 40 chars | 9,433 | 7,888 | `vcon_write` |
| Scroll (newline at bottom) | 64,604 | 5,639 | the repaint |
| `Print` line, scrolls | 85,863 | 7,849 | `vcon_write` |
| `ConPutAt` | 959 | 1,569 | — |
| `ConClear` | 69,823 | 7,824 | `clear_row` |
| `ConResize`, quiet console | 224,277 | 12,524 | `next_page`, `PagesAlloc`'s pool scan |
| `ConResize`, printer running | 480,134 | 11,383 | `next_page`, `PagesAlloc`'s pool scan |
| `ConResize` 128 × 64 ↔ 128 × 63, printer | 1,767,487 | 16,754 | `next_page`, `PagesAlloc`'s pool scan |

- **The resize's own spans.** A one-off run excluded spans sampled in the pool routines (`pool_take_high` through `take`). The resize's own longest span was then:
  - 4,365 clocks quiet;
  - 5,160 with the printer;
  - 6,721 for the 128-column rows.

  All three are in `memcpy`, and the last is one 256-byte row under one lock. The pool scan belongs to Task 8 under ruling G1-R3.
- **The write paths.**
  - Scroll and `Print` are back within 0.4 % of a8cf7af: 64,604 against 64,375, and 85,863 against 85,623. The idle spin is back at 827,314 clocks.
  - This confirms that the earlier 3–5 % was image layout.
  - `aevum_putc` is 678 clocks against 653, for the writers' pause check.

## 2026-11-29: GUI G1, after Task 2 (branch gui-g1)

The console record of kernel ABI v6 and the MCP console tools. The write paths are unchanged. The timer tick gains `con_record_tick`: a check of the host's request slot, and a compare of up to 8 live consoles' change counters with their record entries, copying the cursor, ring top and counter of at most one that moved. Each bench was run on its own. "No tick work" is the same tree with the `con_record_tick` call removed, which keeps the image layout close.

| Operation | Clocks/op, c84e592 | Clocks/op, now | Masked max, c84e592 | Masked max, no tick work | Masked max, now |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle (handlers only) | 827,314 | 850,748 | — | 1,140 | 1,674 |
| `aevum_putc`, no scroll | 678 | 676 | 1,561 | 1,561 | 2,094 |
| `aevum_puts` of 40 chars | 9,433 | 9,480 | 7,888 | 7,181 | 8,346 |
| Scroll (newline at bottom) | 64,604 | 67,655 | 5,639 | 5,715 | 6,321 |
| `Print` line, scrolls | 85,863 | 88,707 | 7,849 | 7,776 | 8,378 |
| `ConPutAt` | 959 | 964 | 1,569 | 1,569 | 2,102 |
| `ConClear` | 69,823 | 69,727 | 7,824 | 7,786 | 8,326 |
| `ConResize`, quiet console | 224,277 | 223,090 | 12,524 | 11,339 | 12,992 |
| `ConResize`, printer running | 480,134 | 479,944 | 11,383 | 11,339 | 11,345 |
| `ConResize` 128 × 64 ↔ 128 × 63, printer | 1,767,487 | 1,767,488 | 16,754 | 13,857 | 17,079 |

- **The tick's cost.** The handler alone (the idle phase) rose from 1,140 to 1,674 masked clocks, about 530 a tick with nothing to copy. With a copy it is about 1,150, which shows in the masked spans that a tick ends: `aevum_puts`, `Print` and `ConClear` are now 8,326–8,378, just past the 8,295 of the block-operations baseline. The first form, which copied every field of each entry and scanned a bitmap, cost about 1,500. The scroll and `Print` clocks per operation moved by 2–5 % in both directions across the builds of this task, which is the image-layout drift seen in Task 1.
- **Emulator** (`make test-emulator-performance`), two runs: duel 37.42 and 36.36 MHz, panel 35.19 and 37.87 MHz. These are within the host's spread of the Task 1 figures (36.1–37.3 MHz).

## 2026-11-29: GUI G1, Task 2 fix round 1 (branch gui-g1)

Ruling G1-R5: the timer tick no longer copies record entries. An entry gives the addresses of its console's top, cursor and change counter, and the tick only compares the request slot's sequence with done. The bench was run on its own.

| Operation | Clocks/op | Masked max, no tick work | Masked max, first form | Masked max, now |
| --- | ---: | ---: | ---: | ---: |
| Idle (handlers only) | 849,431 | 1,140 | 1,674 | 1,219 |
| `aevum_putc`, no scroll | 675 | 1,561 | 2,094 | 1,639 |
| `aevum_puts` of 40 chars | 9,457 | 7,181 | 8,346 | 7,891 |
| Scroll (newline at bottom) | 67,464 | 5,715 | 6,321 | 5,793 |
| `Print` line, scrolls | 88,462 | 7,776 | 8,378 | 7,850 |
| `ConPutAt` | 961 | 1,569 | 2,102 | 1,647 |
| `ConClear` | 69,718 | 7,786 | 8,326 | 7,871 |
| `ConResize`, quiet console | 222,354 | 11,339 | 12,992 | 12,564 |
| `ConResize`, printer running | 480,011 | 11,339 | 11,345 | 11,879 |
| `ConResize` 128 × 64 ↔ 128 × 63, printer | 1,767,439 | 13,857 | 17,079 | 13,937 |

The tick's part is now about 80 clocks. The spans that end in a tick are back under 8,295: 7,850–7,891. The resize spans over that are `PagesAlloc`'s pool scan (ruling G1-R3, Task 8).

**Emulator** (`make test-emulator-performance`), two runs: duel 37.29 and 36.71 MHz, panel 38.02 and 37.40 MHz, within the host's spread.

## 2026-11-29: GUI G1, Task 2 fix round 2 (branch gui-g1)

The resize swap and the free open the record entry before their first field write. The request slot carries the console's serial, and the tick pushes at most 4 of a request's events. The bench was run on its own: idle 1,221 masked, `aevum_puts` 6,675, `Print` 7,857, `ConClear` 7,867, and `ConResize` 12,558, 11,337 and 13,936 (the `PagesAlloc` scan, G1-R3). Clocks per operation: putc 677, puts 9,452, scroll 67,529, Print 88,529, ConPutAt 963, ConClear 69,459.

**A tick that carries a request** was measured once, by a temporary change to `console_bench.c` that was not committed. The `Print` phase kept a 16-event request pending for a console whose task reads every event, so every tick pushed and woke it.

| Pushes a tick | `Print` masked max |
| ---: | ---: |
| 0 (no request) | 7,857 |
| 16 (the first form) | 22,422 |
| 4 (now) | 13,042 |

Each push with its wake costs about 1,300 clocks with interrupts off. This happens only while the host sends through `console_send`, and a request of 16 now takes 4 ticks.

## 2026-11-29: GUI G1, after Task 3 (branch gui-g1)

Pixel consoles, damage and `PaletteSet`. The console write paths are unchanged. `ConCreate` now goes through `vcon_create`, shared with `ConCreatePixels`, and `ConFree` marks the holders of a pixel console's surface in the task loop it already makes. `bench-console` gains phase 11: a 1024 × 768 pixel console made and freed, 4 times. The bench was run on its own, before (981340e) and after.

| Operation | Clocks/op, 981340e | Clocks/op, now | Masked max, 981340e | Masked max, now | Longest span is in |
| --- | ---: | ---: | ---: | ---: | --- |
| Idle (handlers only) | 848,952 | 827,679 | 1,221 | 1,214 | — |
| `aevum_putc`, no scroll | 677 | 684 | 1,642 | 1,640 | — |
| `aevum_puts` of 40 chars | 9,452 | 9,668 | 6,675 | 8,055 | `vcon_write` |
| Scroll (newline at bottom) | 67,529 | 64,645 | 5,796 | 5,727 | the repaint |
| `Print` line, scrolls | 88,529 | 85,834 | 7,857 | 8,089 | `vcon_write` |
| `ConPutAt` | 963 | 960 | 1,650 | 1,643 | — |
| `ConClear` | 69,459 | 69,799 | 7,867 | 7,970 | `clear_row` |
| `ConResize`, quiet console | 222,664 | 223,665 | 12,558 | 12,383 | `next_page`, `PagesAlloc`'s pool scan |
| `ConResize`, printer running | 480,094 | 479,902 | 11,337 | 11,291 | `next_page` |
| `ConResize` 128 × 64 ↔ 128 × 63, printer | 1,767,346 | 1,767,539 | 13,936 | 15,098 | `next_page` |
| `ConCreatePixels` 1024 × 768 and `ConFree` | — | 11,782,325 | — | 16,654 | `vcon_free`'s task loop |

- **The write paths.** No source on them changed. Scroll and `Print` moved 3–4 % down, the idle spin 2.5 % down and `aevum_puts` 2.3 % up: the image-layout drift seen in Tasks 1 and 2. The `aevum_puts` and `Print` masked maxima are spans that a tick ends inside `vcon_write`. They were 7,887 and 7,848 in a build of this task with a different layout, so their 8,055 and 8,089 are layout too, and both stay under 8,295.
- **Making a 1024 × 768 pixel console** costs about 11.8 million clocks, 0.74 s at 16 MHz, almost all of it zeroing the 768 KiB surface with the kernel's scalar `memset`, about 13 clocks a byte. A 320 × 240 pane is about 1.1 million, 70 ms. The zeroing runs 256 bytes per lock. Measured alone, by a temporary phase write around the zeroing that was not committed, its longest masked span was 4,909 clocks with 256-byte steps, 7,917 with 512 and 13,933 with 1,024. A word-wise or block-operation zero would cut the time by 4× or more, like the block path the kernel's `string.c` still lacks.
- **The spans over 8,295 in phase 11.**
  - `ConCreatePixels` takes its grid's run and its surface's run in two lock spans, each `PagesAlloc`'s pool scan: 13,147 at most, measured alone, in `next_page` (ruling G1-R3, Task 8).
  - `ConFree` of the pixel console is 16,654. `ConFree` of an 80 × 30 text console, measured the same way, is 12,562 in the same loop: the free's pass over the 64 tasks, which predates this task. The pixel free adds about 4,000, not isolated further; the likely part is `PagesFree` of the 192-page surface, which checks and marks it a word at a time with two helper calls a word. A first form that marked the surface's holders in a second pass over the tasks cost 22,438. Both spans belong with Task 8's console-path spans.
- **Boot.** Boot to the bench's first phase went from 32,154,895 to 33,624,042 clocks, 4.6 % more. The kernel object grew by about 6 KB, to 108,380 bytes for `kernel.o`, and the boot stage costs about 300 clocks per byte of object over the whole boot. The timing tests' boot bound of 8,192 runs of 4,096 clocks, 33.5 million, no longer covered the timing kernel's boot. `tests/timing/kernel_test.odin` now allows 16,384 runs. It is a bound for a hung boot, not a timing check.
- **Emulator** (`make test-emulator-performance`), two runs: duel 34.03 and 32.19 MHz, panel 34.60 and 34.10 MHz. These are below the Task 2 figures (36.4–38.0 MHz), but the host was not quiet. Other sessions' `aevum-mcp` processes held five cores at 100 %, with a load average near 8. The emulator's code did not change in this task.

## 2026-11-29: GUI G1, after Task 4 (branch gui-g1)

The LIBGFX pane backend ([libgfx v2](../../spec/abi/libgfx-v2.md)). It adds CPU drawing into a pixel console's surface. No host or emulator code changed, and the kernel's only change is that `ConSurface`, `ConDamage` and `ConDamageTake` take id 0 for the caller's own console, one compare.

**Pane drawing, guest edges** (`TimeEdges` around each call, from a thread on a 320 × 240 pixel console, one run with a scratch program that is not committed; interrupts on, so ticks are included):

| Call | Edges | Per pixel |
| --- | ---: | ---: |
| `gfx_fill` 320 × 240, replace (one `FILLR`) | 121,753 | 1.6 |
| `gfx_fill` 320 × 240, XOR (read-modify-write, `gfx_span_logic`) | 2,774,407 | 36 |
| `gfx_blit` of a 320 × 240 heap bitmap (one `MOVER`) | 184,766 | 2.4 |
| `gfx_blit_key` of the same (one `MOVEK`) | 748,600 | 9.7 |
| `gfx_line` (0, 0) to (319, 239) | 181,299 | 567 a point |
| `gfx_rect` outline 320 × 240 | 129,948 | — |
| `gfx_text` of 40 glyphs, opaque | 458,355 | 11,459 a glyph |
| `gfx_pixel` | 2,773 | — |
| `gfx_present` (one `ConDamage`) | 2,554 | — |

- A full replace fill or copy of a 320 × 240 pane takes 122,000 to 185,000 edges, under 0.7 of a frame of 266,666. The GUI's own copy of the presented pane to the screen (ADR 0028 A7) is not in this task.
- **Text is the slow path.** A glyph costs about 11,500 edges, written a pixel at a time with `gfx_plot` from Font RAM rows, so an 80-glyph line is about 3.4 frames. A version that stored bytes directly in replace was slower (499,598 for the 40 glyphs), so the per-pixel loop's compiled code, not the logic check, is the cost. A faster form would expand each glyph row once into a word pair and store it with masks.
- **Logic modes on the CPU** are about 22 times the replace fill. `gfx_span_logic`, shared with direct sessions, calls `gfx_logic` for every word.

**Video** (`make bench-video`), host nanoseconds, two runs: `compose_ns` 753,959 and 754,375, `copper_compose_ns` 777,083 and 772,729, `render_ns` 3,041,208 and 3,039,875, `blit_ns` 215,437 and 214,750 for 1,579,040 edges, `glyph_off_compose_ns` 754,062, `glyph_on_compose_ns` 1,290,770, regions 755,521 identity and 800,166 remapped. The expand, line and icon cases are unchanged in edges. All within spread of Task 3; no video code changed.

**Emulator** (`make test-emulator-performance`), two runs on a host with a load average near 3.5: duel 39.34 and 39.35 MHz, panel 38.67 and 39.01 MHz.

## 2026-11-29: GUI G1, Task 4 fix round 1 (branch gui-g1)

Pane text, scrolls and CPU logic modes after the Task 4 review. The same scratch program as above, on a 320 × 240 pane, `TimeEdges` around each call, one run; an empty `gfx_text` call costs 1,745 edges, which the per-glyph figures leave out.

| Case | Before (5fe2560) | Now |
| --- | ---: | ---: |
| 40 opaque glyphs, colours already in an atlas | 458,355 (11,459 a glyph) | 60,639 (1,472 a glyph) |
| 1 and 8 opaque glyphs | — | 5,103 and 16,244 (1,592 a glyph between them) |
| 40 opaque glyphs, first use of the colours (atlas expansion included) | — | 150,724 |
| 40 transparent glyphs, atlas warm (`MOVEK`) | — | 88,203 (2,161 a glyph) |
| 39 opaque glyphs at an odd column (`MOVER` on its byte path) | — | 91,991 (2,314 a glyph) |
| 40 opaque glyphs in XOR (word masks) | — | 326,570 (8,120 a glyph) |
| Scroll up 16 rows, 320 × 224 | pixel loop | 185,513 |
| Scroll down 16 rows, 320 × 224 | pixel loop | 183,787 |
| Scroll right 8 columns, 312 × 240 | pixel loop | 320,872 |
| `gfx_fill` 320 × 240 in XOR | 2,774,407 (36 a pixel) | 674,664 (8.8 a pixel) |
| Plain `MOVER` copy of 320 × 240, for scale | 184,766 | 184,408 |

- **Text.** The review's design was a 16-entry nibble table writing two masked words a row. Measured, it gave 3,272 edges a glyph with a Font RAM copy in the heap and 3,330 with a 512-entry table and a pointer loop: the compiled loop costs about 45 edges for each simple statement, about 200 a glyph row. A replace glyph is now one `MOVER` (opaque) or `MOVEK` (transparent) of its clipped part from a heap atlas of 32 KiB per colour pair, two pairs kept as v1's scratch atlases are, which meets the 1,500-edge target. The nibble path remains for logic modes and for a heap without room for an atlas.
- **Scrolls** are now bands of `|dy|` rows, one `MOVER` each, and cost what a plain copy does. A horizontal scroll is columns of `|dx|`, one `MOVER` each over all rows: 39 operations of 8 bytes a row here.
- **CPU logic modes** choose the mode once per span and unroll the word loop eight times: 8.8 edges a pixel, from 36. The review's target of 4 is not met; each `pixels[i] ^= word` is about 35 edges in compiled code, and no native operation combines a word with memory. Direct sessions share this code.

**Video** (`make bench-video`), host nanoseconds: `compose_ns` 744,875, `copper_compose_ns` 777,938, `render_ns` about 3.04 M, `blit_ns` 215,708 for 1,579,040 edges, `glyph_off_compose_ns` 753,896, `glyph_on_compose_ns` 1,287,708, regions 753,229 identity and 785,937 remapped; expand, line and icon edges unchanged. All within spread; no video code changed.

**Emulator** (`make test-emulator-performance`): panel 37.94 and 39.57 MHz. The duel workload's check fails: it published 57 scenes in 120 vblanks, and the check wants more than 60 (61 at 5fe2560). A hardware-session text call is within 0.5 % of 5fe2560 (435,886 against 433,973 edges for 40 transparent glyphs on a buffered 640 page, and the fills are equal), and 5fe2560 with only this round's `logic.c`, which the duel never runs, already publishes 59. The count sits on a cliff that code layout moves; see the fix report.

## 2026-11-30: GUI G1, Task 4 duel scenes (ruling G1-R12, branch gui-g1)

The duel's count fell from 61 scenes to 57 in `test-emulator-performance`'s window, which starts at vblank 360 and is 120 vblanks long. The cause is that the program loads more slowly. Its frames are not slower.

- **When the first scene appears.** Counting published scenes vblank by vblank from boot, 5fe2560 publishes its first scene at vblank 405 and fdeee99 at vblank 412. After that, both add one scene a vblank, with the same pauses.
- **Where the window starts.** Windows that start later give equal counts: from vblank 600 both give 64, and over 1,200 vblanks both give 1,019. From vblank 900 both give 94, and over 1,200 vblanks both give 1,135. A window that starts at 340–380 lands on the start ramp: 5fe2560 gives 56 to 81 scenes and fdeee99 49 to 74, about 7 vblanks behind.
- **The sampled profile from boot to vblank 412.** Every 97 edges, with the main branch's MCP and each address mapped to `kernel.o` and the DUEL ELF symbols, gives 15,907 more kernel samples (+3.0 %), about 1.54 M edges:
  - `elf_text_decode` +5,357;
  - `short_operand` +2,425;
  - `elf_text_scan` +2,211;
  - `has_operand` +1,917;
  - `memcpy` +1,518;
  - `elf_text_transfer` +1,193;
  - `bit` +1,087.

  All of it is the kernel's program loader decoding the program's native text. The DUEL's `.text` grew by 3,972 bytes (95,716 to 99,688), at about 390 load edges a byte.
- **A no-op check.** 5fe2560 with 5,400 bytes of never-called functions added to LIBGFX, in a file linked last so that no other code moves, also falls from 61 to 56.
- **Frame cost.**
  - In the measured window the duel's own code takes 217,335 samples against 219,222. The rest is the wait for the next scene: `gfx_scene_poll` falls by 10,497 and unplaced wait samples rise by 16,907.
  - A hardware-session `gfx_text` of 40 transparent glyphs on a buffered 640 page costs 433,971 edges on 5fe2560. It cost 437,400 on fdeee99, where each text step checked the job kind once more, and costs 434,688 now (+0.17 %). The step is now a function pointer that each session sets when it opens.
  - Fills are equal: 20,926 against 20,926.
- **Size.**
  - The logic-mode word loop now unrolls XOR four times, and AND and OR keep a plain loop: `logic.o` is 588 bytes, from 1,392.
  - The DUEL's text is now +3,168 bytes over 5fe2560, and the duel gives 56 scenes in the old window.
  - An XOR fill of 320 × 240 is now 783,206 edges (10.2 a pixel; 8.8 with the eight-way unroll of fix round 1).
- **The check.** `tools/emulatorbench` now checks only that the duel keeps publishing, at least 10 scenes in the window, and still prints the count.

## 2026-11-30: GUI G1, after Task 5 (branch gui-g1)

Screen lending, the hold key and `GraphicsResume` (ADR 0028 §3 and A3). Every bench was run on its own, after (this task) and before (abd5288, the merge of main, in a worktree). The console and emulator figures are emulated clocks, except MHz.

**Lending** (`make bench-lend`, new), emulated edges, measured and never checked:

| Case | Save (key to held event) | `GraphicsResume` |
| --- | ---: | ---: |
| Buffered borrower, both private 1024 × 768 pages, 2.2 MiB | 7,311,946 and 7,311,453 (0.46 s) | 7,328,831 and 7,328,872 (0.46 s) |
| Direct-mode borrower, one page, 1.4 MiB | 4,779,836 (0.30 s) | 4,672,064 (0.29 s) |

Against ADR 0028 A3's estimate of about 6.3 M edges for 2.4 MiB, the buffered save is about 15 % slower: it also waits for the Blitter, a vertical blank, the buffered mode's activation and two flips, about 4 frames.

**Console** (`make bench-console`), clocks per operation, before then after:

| Operation | Before | After | Masked max before | after |
| --- | ---: | ---: | ---: | ---: |
| idle (handlers only) | 831,544 | 853,003 | 1,878 | 1,887 |
| `aevum_putc`, no scroll | 749 | 749 | 2,336 | 2,354 |
| `aevum_puts` of 40 chars | 9,613 | 9,823 | 8,604 | 8,774 |
| scroll (newline at bottom) | 41,530 | 41,498 | 5,654 | 5,658 |
| Print line, scrolls | 62,672 | 63,098 | 8,561 | 8,731 |
| `ConPutAt` | 985 | 984 | 2,327 | 2,334 |
| `ConClear` | 70,919 | 71,111 | 8,623 | 8,662 |
| `ConResize`, quiet console | 225,718 | 226,613 | 13,950 | 13,900 |
| `ConResize`, printer running | 479,997 | 480,007 | 12,072 | 12,013 |
| `ConResize` 128x64/63, printer | 1,767,550 | 1,863,838 | 17,875 | 15,319 |
| `ConCreatePixels` 1024x768+free | 11,866,044 | 12,243,761 | 16,864 | 16,019 |

Boot to the first phase is 44,314,200 clocks against 41,858,008: the kernel ELF grew by 9,684 bytes (137,440 to 147,124), about 254 boot edges a byte. No console write path changed; the only scheduler change on these paths is one compare in `sched_ready`. The phases differ by −0.1 % to +5.4 % and the masked spans by −2,556 to +170 clocks, in both directions, which points to code layout and phase alignment rather than work; it was not profiled. The 8,561–8,623-clock `puts`, `Print` and `ConClear` spans are G1-R16's, for Task 8.

**Emulator** (`make test-emulator-performance`): duel 52.52 MHz (50.74 before), panel 49.84 MHz (49.13). The duel publishes 38 scenes in its window against 47: the larger kernel boots about 2.46 M clocks, 9.2 vblanks, later, so the window starts earlier in the duel's start ramp (as G1-R12 found for program size). The check is behavioural since G1-R12 and passes.

## 2026-11-30: GUI G1, Task 5 fix round 1 (branch gui-g1)

The review's fixes: guards on the borrow and the resume, the hold key readying a `HOLD` task that `GraphicsLend` made, each copy step and each pool take under its own lock, and lost words reported. Each bench was run on its own.

**`make bench-console`** gains two phases: the hold key pushed through the input routing, as the interrupt does, and the save of a one-page borrower that follows.

| Phase | Clocks | Masked max | Masked in |
| --- | ---: | ---: | --- |
| hold key, making HOLD in the key (first version) | 26,774 | 26,686 | `task_owner_of`, in `task_prepare` |
| hold key, readying HOLD (now) | 7,809 | 7,717 | `memset` of the hold record |
| hold save, all pool takes in one lock (first version) | 5,092,362 | 127,107 | `next_page`, 11 pool scans |
| hold save, a lock per take, the group walk in two task-table passes | — | 31,608 | `in_group` |
| hold save (now: one fs-owner check, the borrower alone without a walk) | 4,953,534 | 15,888 | `next_page`, one pool scan (G1-R3) |

The other phases move by −2.6 % (idle, 853,005 to 831,116) to +0.4 % against the Task 5 run, in both directions, with no change to their paths; `puts`, `Print` and `ConClear` spans are 8,621, 8,651 and 8,677 (G1-R16, for Task 8).

**`make bench-lend`**, emulated edges, measured and never checked: buffered save 7,654,873 and restore 7,705,514 (0.48 s each); direct save 4,955,598 and restore 4,880,134 (0.31 s each). The lock per 512-word step adds about 5 % against the first version.

**`make test-emulator-performance`**: duel 52.06 MHz, panel 49.79 MHz; the duel publishes 36 scenes in its window (38 after Task 5, 47 before it), as the kernel grew again and boots later (44,822,727 clocks to the first console phase).

## 2026-11-30: GUI G1, Task 5 fix round 2 (branch gui-g1)

The re-review's fixes: `HOLD` is readied only while it is parked, the hold's tasks are held and let go four task-table entries at a step, a hold that ends frees its runs a step at a time, the copy step is 256 words, and the hold key no longer clears the hold record. Each bench was run on its own. Before is fix round 1 (feb4c2b).

**`make bench-console`** gains six lending phases (`tests/kernel/console_bench_hold.c`). The bench kernel loads no programs, and each of its tasks owns itself, so the borrower of the one-page phases already is a program apart from the lender's and its hold walks the whole task table; the 8-thread phases add a borrower with seven threads, half of them sleeping.

| Phase | Clocks | Masked max | Masked in |
| --- | ---: | ---: | --- |
| hold key, before | 7,809 | 7,717 | `memset` of the hold record |
| hold key, now | 4,906 | 4,813 | the input routing |
| `GraphicsLend(1)`, which makes HOLD (new phase) | 20,394 | 20,220 | `task_owner_of`, in `task_prepare` |
| hold save, 1 page, before | 4,953,534 | 15,888 | a `PagesAlloc` scan (G1-R3) |
| hold save, 1 page, now | 5,435,869 | 13,460 to 16,377 | a `PagesAlloc` scan (G1-R3) |
| hold save, 8-thread program (new) | 5,521,456 | 14,890 to 15,879 | a `PagesAlloc` scan (G1-R3) |
| `GraphicsResume`, 1 page (new) | 5,145,778 | 5,006 | a copy step |
| `GraphicsResume`, 8 threads (new) | 5,309,205 | 5,006 | a copy step |
| `TaskKill` of the held 8-thread borrower (new) | 65,716 | 65,522 | task end, with the hold's drop |
| `TaskKill` of a task that is not held (new) | 36,784 | 36,588 | task end |

The spans under the pool scan, from a run of the bench tool that printed every span over 2,500 clocks in the lending phases (not kept in the tool):

| Span | Before | Now |
| --- | ---: | ---: |
| The hold's walk of the task table, one lock | 10,518 | — |
| A step of that walk, four entries, with up to four tasks to hold | — | 2,750 to 5,037 |
| A copy step of the save | 5,1xx as a rule, 6,509 to 9,986 with an interrupt served at its end (512 words) | 3,077 as a rule, 3,591 to 5,996 (256 words) |
| A copy step of the restore | not measured | 3,109 as a rule, 3,623 to 5,006 |
| The end of `GraphicsResume`: registers, owner, the hold's drop | 32,015 (one lock; round 1's code under the new phase) | 3,495; then steps of at most 4,796 |

A copy step that ends with an interrupt pending is measured together with that interrupt's handler, since interrupts never read as on in between: that adds about 2,900 clocks and once added 3,915. With 512 words such steps reached 9,986 clocks, over the 8,295-clock limit, and with 384 words 8,452; 256 words keeps the worst measured at 5,996.

What is left over the limit in lending is not this task's code alone: the pool scan of `PagesAlloc` (G1-R3), `task_prepare` under the lock in `GraphicsLend(1)`, as in `TaskSpawn`, and task end, which is 36,588 clocks for any task and 65,522 for a held borrower of eight threads, whose hold is dropped inside it (a 64-entry walk and eleven `PagesFree`). All three are with Task 8.

The other phases, before then now: idle 831,116 and 831,117; `aevum_putc` 750 and 755; `aevum_puts` 9,614 and 9,826 (masked 8,621 and 8,783); scroll 41,535 and 41,556; Print line 62,944 and 62,890 (masked 8,651 and 8,740); `ConPutAt` 986 and 984; `ConClear` 70,755 and 71,069 (masked 8,677 and 8,671); `ConResize` quiet 227,546 and 225,031, with the printer 479,981 and 480,072, 128x64/63 1,799,689 and 1,767,549; `ConCreatePixels` 12,269,373 and 11,845,089. No console path changed; the differences go both ways, as in the rounds before, and were not profiled. Boot to the first phase is 45,494,396 clocks against 44,822,727: the kernel grew again.

**`make bench-lend`**, emulated edges, measured and never checked: buffered save 8,088,235 and restore 8,149,879 (0.51 s each); direct save 5,277,470 and restore 5,214,232 (0.33 s each). That is 5.7 % to 6.8 % more than fix round 1 (7,654,873, 7,705,514, 4,955,598 and 4,880,134): twice as many copy steps, each with its lock.

**`make test-emulator-performance`**: duel 51.87 MHz, panel 49.18 MHz; the duel publishes 34 scenes in its window (36 after fix round 1), as the kernel grew again and boots later.

## 2026-11-30: GUI G1, after Task 6 (branch gui-g1)

Text consoles and the graphics console: Ctrl+Alt+F1 to F9 keep a graphics owner's MODE, RASTER and theme entries, set raster 0 text mode and show a console, and Ctrl+Alt+F12 writes them back. Each bench was run on its own. Before is Task 5's last commit (26d0da8), on the same host.

**`make bench-console`** gains two phases (`tests/kernel/console_bench_switch.c`), run while the bench task owns graphics in raster 1. Like the hold key phase, each pushes Ctrl, Alt, the key and their releases through the input routing under one lock, as one input interrupt that drains them all does.

| Phase | Clocks | Masked max |
| --- | ---: | ---: |
| Ctrl+Alt+F1 over graphics (new) | 7,785 | 7,697 |
| Ctrl+Alt+F12, display back (new) | 5,328 | 5,240 |
| hold key, before | 4,906 | 4,813 |
| hold key, now | 5,347 | 5,257 |

A first build of the F1 key measured 9,803 clocks masked. Two changes brought it under the 8,295-clock limit: the 16 theme entries are copied with one MOVEW each way instead of a loop of device-path stores (and so is the text palette's load), about 1,250 clocks, and a console shown again, as F1 over its own owner shows console 1, updates its record entry once instead of twice, about 860. The flagged write of RASTER (`DeviceFaultStrict` around it) costs about 450 of what is left; the six events themselves about 4,700, as in the hold key phase. The hold key phase is 441 clocks longer because Ctrl+Alt+F12 now goes through the graphics console's checks before it holds.

The other phases, before then now: idle 831,117 and 853,001; `aevum_putc` 755 and 763; `aevum_puts` 9,826 and 9,630 (masked 8,783 and 8,621); scroll 41,556 and 41,963; Print line 62,890 and 63,380 (masked 8,740 and 8,650); `ConPutAt` 984 and 1,000; `ConClear` 71,069 and 70,875; `ConResize` quiet 225,031 and 227,592, with the printer 480,072 and 480,093, 128x64/63 1,767,549 and 1,863,871 (masked 15,274 and 18,173, the `PagesAlloc` scan of G1-R3); `ConCreatePixels` 11,845,089 and 12,269,120; the hold saves 5,435,869 and 5,433,715, 5,521,456 and 5,364,066; `GraphicsResume` 5,145,778 and 5,283,984, 5,309,205 and 5,174,597. The print paths gained a subtraction for the bottom-left view in `vcon_aim` and the CURSOR word (`aevum_putc` +1 %, Print line +0.8 %). The 128x64/63 resize moves between about 1.77 M and 1.86 M with the kernel's layout from build to build (Task 5 measured 1,863,838 once); it and `ConCreatePixels` were not profiled. Boot to the first phase is 46,147,964 clocks against 45,494,396: the kernel grew again.

`GraphicsResume, 1 page` now shows a masked span of 8,787 clocks against 5,006 before, at the end of a copy step. With a `vcon_settle()` added before the phase it is 4,995 again, so it is a step that ended as the timer tick painted a row of the repaint that the hold's console show had asked for: a coincidence of where the step falls, which moves with the layout, and a hazard of Task 5's steps that was already there. For Task 8.

**`make test-emulator-performance`**: duel 51.49 MHz, panel 49.37 MHz (51.87 and 49.18 before, host spread); the duel publishes 33 scenes in its window (34 before), as the kernel boots later.

**Run-length budgets.** The test kernel's run grows from about 945 M to about 990 M clocks of its 1,200 M cap. The no-disk boot of `tests/integration/kernel.sh` now ends at about 45.2 M clocks, so its 45 M budget became 50 M.

## 2026-11-30: GUI G1, Task 6 fix round 1 (branch gui-g1)

The review found that the bench measured only the cheap case (the owner's console was console 1 and already shown), and ruling G1-R20 asks the rescue key to end the owner's graphics sequencer jobs first. The key now only ends the jobs; the timer tick enters text mode once they have drained, and the tick after shows the console. Ctrl+Alt+F12 writes the display back in the key, and the next tick shows the owner's console. The bench's switching phases (`tests/kernel/console_bench_switch.c`) now put the owner on a console of its own, as a GUI's is, and add a borrower on a third console. Each phase but the last lasts 40 ms, so its clocks are mostly sleep and its masked maximum covers the ticks that follow the key. Each bench was run on its own; before is 29b8a0d.

| Phase | Masked max, all in the key (first build of this round) | Masked max, in steps (now) |
| --- | ---: | ---: |
| Ctrl+Alt+F1, owner on its own console, shown | 10,563 | 5,386 |
| Ctrl+Alt+F12 back to that console | 7,443 | 5,412 |
| Ctrl+Alt+F1 while a borrower has the screen | 10,945 | 6,114 |
| Ctrl+Alt+F12 over that borrower, which readies HOLD (the key alone; the save is phase 13) | 8,778 | 6,359 |

So 29b8a0d's 7,697 held only for a console shown again. With a different console shown, the two record updates and the old console's aim took the key over the 8,295-clock limit.

The other phases, against 29b8a0d: idle 853,001 and 853,393; `aevum_putc` 763 and 763; `aevum_puts` 9,630 and 9,647; Print line 63,380 and 63,130; `ConPutAt` 1,000 and 1,000; `ConClear` 70,875 and 71,086; `ConResize` 128x64/63 1,863,871 and 1,767,378 (the layout-dependent value again); `ConCreatePixels` 12,269,120 and 11,869,010; the hold key 5,347 and 5,531 (masked 5,257 and 5,441); `GraphicsResume, 1 page` masked 8,787 and 5,060, the step-and-tick coincidence of the last entry gone with this layout. The idle phase's +2.6 % in the last entry (831,117 to 853,001) is the same kind of build-to-build move: it runs the handlers only, none of which this task changed, and was not profiled.

`make bench-lend`, measured: a buffered save of 8,085,141 edges and a restore of 7,876,625 (`make test-lend`'s line).


**Fix round 2.** Two more phases: Ctrl+Alt+F2 from one text console to another while text is shown over the owner, and Ctrl+Alt+F1 with no graphics owner (the rescue key of a text-only session, run before the bench takes graphics). The text-to-text key showed its console in the key: 6,849 clocks masked. It now asks the next tick, as the other keys over graphics do: 4,438. The key without an owner still shows at once, as it always did: 6,839. The other switching phases: 5,316, 5,353, 6,080 and 6,306.
**Run-length budgets.** The test kernel's run is now about 1,028 M of its 1,200 M clock cap (one more test). The boot budget of `tests/integration/kernel/symbols.sh` went from 45 M to 50 M clocks, as `kernel.sh`'s did: the kernel image grew past it.

## 2026-11-30: GUI G1, after Task 7 (branch gui-g1)

The scene lease: `SceneLease`, `SceneReturn` and `SceneLessee`, and LIBGFX's scene session, whose scene calls check the lease with `SceneLessee` inside their spans with interrupts off. Each bench was run on its own. Before is Task 6's last commit (3740f07), built in a worktree on the same host.

**`make bench-console`** gains two phases (`tests/kernel/console_bench_scene.c`), run while the bench task owns graphics:

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| SceneLease + SceneReturn, 50 each, with the yields that hand over the turn (new) | 5,159 | 5,254 |
| TaskKill, a lessee whose end returns the lease (new) | 37,423 | 37,232 |
| TaskKill, a task not held, before then now | 36,825 and 37,008 | 36,629 and 36,812 |

The lease calls themselves are a few compares and stores under the lock; the 5,254-clock span in their phase was not attributed and is no longer than the idle handlers' worst with a tick (it is under the 8,295-clock limit either way). A lessee's end costs about the same as any task end, whose 36,800-clock span is Task 8's (G1-R3 and the Task 5 carry).

The other phases, before then now: idle 831,415 and 831,440; `aevum_putc` 773 and 767; `aevum_puts` 9,905 and 9,646 (masked 8,856 and 8,686); scroll 42,017 and 41,980; Print line 63,636 and 63,133 (masked 8,813 and 8,643); `ConPutAt` 997 and 998; `ConClear` 71,563 and 71,085; `ConResize` quiet 226,632 and 225,915 (masked 11,960 and 13,925), with the printer 480,011 and 479,998, 128x64/63 1,767,756 and 1,767,486; `ConCreatePixels` 12,251,476 and 11,869,010; the hold key 5,455 and 5,519; the hold saves 5,593,622 and 5,433,549, 5,519,596 and 5,523,931; `GraphicsLend(1)` 20,512 and 19,943; `GraphicsResume` 5,315,321 and 5,316,738 (masked 7,052 and 5,060), 5,316,518 and 5,317,957; the switching keys masked 5,316/5,382, 5,353/5,421, 6,080/6,110, 6,306/6,371, 4,438/4,510 and 6,839/6,932. The quiet resize's masked span moves with the layout, as the 128x64/63 resize's did before (the `PagesAlloc` scan, G1-R3). Boot to the first phase is 47,020,057 clocks against 46,554,607: the kernel grew.

**`make test-emulator-performance`**, two rounds alternating before and now: duel 42.15 and 43.28 MHz before, 41.09 and 42.17 now; panel 40.32 and 42.03 before, 42.43 and 41.64 now (host spread; this session's host ran about 15 % slower than Task 6's). The duel publishes 28 scenes in its window against 32 before. It is load time, not the lease checks: the old DUEL program on the new kernel publishes 30, so the kernel's growth (boot 466 K clocks later) costs about two; and a DUEL built with the hardware session's `SceneLessee` call stubbed out still publishes 28, so the other two come from the LIBGFX code the scene session adds to every program (DUEL grew by about 1 KiB, at about 390 edges a byte of ELF text decode, the G1-R12 finding).

**Run-length budgets.** `make test-scene-lease` runs SCENEPANE three times within a 150 M-clock budget; the test kernel gains three tests, within its 1,200 M cap.

## 2026-11-30: GUI G1, Task 8a (branch gui-g1)

The console's block path (ADR 0028 Amendment 1 §A5) and the kernel's memory calls on it (ruling G1-R8). The presenter copies each repainted row into text RAM with one MOVEW and blanks with FILLW, through `kernel/block.h` and `kernel/vcon_block.c`, and finishes any words a refusal leaves with its loop. `vcon_write` writes a run of characters to the grid only and copies the run to text RAM with one MOVEW before the cursor moves, instead of two device stores a character. A clear and a scroll blank rows with FILLW. The kernel links the C library's profile build of `string.h`, so its `memcpy`, `memmove` and `memset` take MOVEW, MOVEB and FILLW for long RAM ranges, and a pixel surface is zeroed in steps of 1,024 bytes instead of 256. Each bench was run on its own. Before is d8cd36a on the same host.

**`make bench-console`**, before then now:

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| `aevum_puts` of 40 characters | 9,646 and 8,820 | 8,686 and 7,707 |
| Print line, scrolls | 63,133 and 62,231 | 8,643 and 7,664 |
| `ConClear` | 71,085 and 48,556 | 8,705 and 6,483 |
| scroll (newline at bottom) | 41,980 and 41,629 | 5,777 and 5,285 |
| `ConResize`, quiet console | 225,915 and 116,034 | 13,925 and 13,777 |
| `ConResize`, printer running | 479,998 and 160,072 | 11,973 and 12,489 |
| `ConResize` 128x64/63, printer | 1,767,486 and 479,914 | 18,130 and 11,933 |
| `ConCreatePixels` 1024x768 + free | 11,869,010 and 2,030,285 | 15,045 and 17,251 |

The puts, Print and `ConClear` spans (ruling G1-R16) are back under the 8,295-clock limit. Taking the 64 text RAM stores out of a 32-character run saved about 1,700 clocks of the puts span (measured with the stores removed); the run's one MOVEW costs back about 700. A first build that went through `static inline` wrappers and a call per word operation made a scroll 52,312 clocks: the kernel's objects are compiled one at a time, so nothing was inlined. The arch layer's operations are macros now, and each console routine does its own block operation. The scroll row is 41,629, against the 64,305 the brief started from and 41,980 at d8cd36a, which already had a MOVEW per row; what is left is about 950 clocks a row of lock, presenter and call overhead around the row's MOVEW of about 450.

The pixel surface's zero step was measured at 16 KiB (27,983 clocks masked) and 32 KiB (53,071): about 1.53 clocks a byte and about 2,900 of call, lock and tick. A step of 1,024 bytes is so about 4,470 clocks with a tick, within the 5,000 its comment allows. Making and freeing a 1,024 x 768 console now takes 0.13 s instead of 0.74 s. The phase's masked maximum is `vcon_free`'s span (Task 8b), which moves between 15,045 and 17,251 with where the tick falls; it is not the zeroing.

The other phases, before then now: idle 831,440 and 851,441 (handlers only, untouched; the layout moved); `aevum_putc` 767 and 773; `ConPutAt` 998 and 997; the hold key 5,519 and 5,533; the hold saves 5,433,549 and 5,593,529, 5,523,931 and 5,381,262; `GraphicsLend(1)` 19,943 and 17,463; `GraphicsResume` 5,316,738 and 5,076,642, 5,317,957 and 5,135,245 (masked 5,060 both); `TaskKill` held 65,351 and 63,628, not held 37,008 and 36,795, a lessee 37,423 and 37,208; the switching keys masked 5,382/5,372, 5,421/5,411, 6,110/6,100, 6,371/6,361, 4,510/4,500 and 6,932/6,903. Boot to the first phase is 46,803,845 clocks against 47,020,057.

**`make test-emulator-performance`**, after only: duel 44.08 MHz, panel 44.01 MHz (Task 7 measured 41.09–43.28 and 41.64–42.43 on a slower host session). The duel publishes 49 scenes in its window against 28 after Task 7. That is load time, most likely: loading copies sectors and sections with `memcpy`, which now takes MOVEW; it was not profiled.

## 2026-11-30: GUI G1, Task 8b (branch gui-g1)

The remaining spans with interrupts off (ruling G1-R22). The page pool keeps two summary bitmaps, a bit per map word that is all used or all free, so a scan skips 32 words at a time and finds a word's lowest bit in five tests. A task's end, a task's making, `vcon_free` and a hold's drop keep the lock throughout but open a window between their steps (`kernel_window`, spec/abi/kernel-v6.md#interrupt-windows): interrupts are on for one instruction and no task switch happens, and an ending task is marked so a wake in a window is dropped. The walks of the task table, the consoles and a task's runs no longer make a call each, a task's run row is walked only up to its highest slot used, and a task end looks at the orphan slots only while one is kept. Phase 28, a kill that frees an orphan 1,024 x 768 surface, is new; its before was measured at b9c8fe3 with the new bench files. Each bench was run on its own. Before is b9c8fe3 on the same host.

**`make bench-console`**, before then now:

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| `ConResize`, quiet console | 116,034 and 107,948 | 13,777 and 6,123 |
| `ConResize`, printer running | 160,072 and 160,006 | 12,489 and 5,085 |
| `ConResize` 128x64/63, printer | 479,914 and 480,005 | 11,933 and 5,085 |
| `ConCreatePixels` 1024x768 + free | 2,030,285 and 2,026,916 | 17,251 and 7,424 |
| hold save, 1 page | 5,593,529 and 5,433,505 | 14,748 and 6,150 |
| hold save, 8-thread program | 5,381,262 and 5,326,794 | 13,060 and 7,166 |
| `GraphicsLend(1)`, makes HOLD | 17,463 and 11,608 | 17,295 and 4,796 |
| `GraphicsResume`, 1 page | 5,076,642 and 5,197,343 | 5,060 and 5,154 |
| `GraphicsResume`, 8 threads | 5,135,245 and 5,146,905 | 5,060 and 5,154 |
| `TaskKill`, held 8 threads | 63,628 and 57,936 | 63,436 and 5,230 |
| `TaskKill`, a task not held | 36,795 and 25,843 | 36,599 and 4,327 |
| `TaskKill`, a lessee | 37,208 and 26,250 | 37,017 and 4,327 |
| `TaskKill`, frees orphan surface | 40,982 and 30,991 | 40,790 and 5,372 |

Every phase's longest span is now under the 8,295-clock limit; the longest are `aevum_puts` at 7,716 and Print at 7,673, both untouched. The other phases moved by layout only: idle 851,441 and 851,801 (masked 1,952 and 2,014), `aevum_putc` 773 and 771, `ConPutAt` 997 and 1,003, `ConClear` 48,556 and 48,591, the hold key 5,533 and 5,545, the switching keys masked 5,372/5,393, 5,411/5,425, 6,100/6,121, 6,361/6,397, 4,500/4,509 and 6,903/6,929, the scene lease 5,152 and 5,412. Boot to the first phase is 47,491,018 clocks against 46,803,845; boot spawns its tasks with the windows' extra steps.

The `GraphicsResume` carry of Task 6 (8,787, a copy step with a tick's repaint row) measured 5,060 at b9c8fe3 and 5,154 now; it was not changed. The spans that remain over the limit are in the bench's setup, between phases, and are chains: a step that ends with `kernel_unlock`, a tick served at once, and a switch into a task that resumes inside its own lock span, so the measured span runs to that task's unlock. A profiled run of this build (every span over 8,295 sampled every 50 clocks) found one: 8,471, a hold save's pool take in the bench's setup, then a tick and a switch. An earlier build of this task also showed 8,767, a hold's copy step, a tick that showed a console, and a switch: the tick's console show is the same chain as Task 6's 8,787. A trapped task's end opens no window, since it runs on the trap stack, and stays one span, as before; no phase measures it.

### GUI G1, Task 8b fix round 1

A trapped task now ends on its own stack slot (`sched_restart`): the trap handler writes the crash record and restarts it, and it prints its TRAP line and ends with windows. A switch that an interrupt asks for in a window is made at the operation's last `kernel_unlock`. `vcon_free` moves its tasks 16 entries a window, the console still open; the owner walk opens a window halfway; whole words of a run are marked in one loop. Phase 29, a task that traps, is new. Before is 5ef6472.

| Phase | Masked max, before and now |
| --- | ---: |
| `ConCreatePixels` 1024x768 + free | 7,424 and 4,500 |
| hold save, 1 page | 6,150 and 6,605 |
| hold save, 8-thread program | 7,166 and 7,004 |
| `GraphicsLend(1)`, makes HOLD | 4,796 and 4,467 |
| `TaskKill`, held 8 threads | 5,230 and 4,376 |
| `TaskKill`, frees orphan surface | 5,372 and 4,320 |
| a task traps, its end (new) | 54,525 at the round's first build, before the TRAP line moved off the trap stack, and 4,787 |

A run with every span over 4,700 sampled shows the steps of this task alone at about 4,500 at most (a page run's take, `task_owner_of`'s half walk at about 4,100, the trap's crash record and restart at 4,787); the hold saves' 6,605 and 7,004 are a take or a copy step with a tick and a switch. The longest span of the whole run, setup included, is 8,131, a borrow's `lend_borrow` step (Task 5) with a tick; no span passes 8,295. The tick alone is about 2,000 (idle 2,022), and about 3,500 when it shows a console, so a step of 4,500 with the largest tick stays under the limit; the console write steps of Task 8a (`aevum_puts` 7,753, Print 7,710) do not have that margin. Boot to the first phase is 48,016,458 clocks against 47,491,018.

## 2026-11-29: breakpoints and the sampled profile in the batch loop (branch claude/sleepy-tharp-0d75a9)

Breakpoints and a new default sampled profile run inside the C batch loop
(`aevum_machine_run_watched`, ABI v18, folded into v19 when merged with the sequencer); the
exact opcode profile stays as `{"mode": "exact"}`.
`make test-emulator-performance` gains `AEVUM_EMULATOR_DEBUG`: `breakpoint` runs each sample as
`run_until` of one 16 MHz frame (266,667 clocks) with one breakpoint that never hits, as the
desktop debugger does; `profile` runs the default sampled profile (every 1,000 edges) and
`exact-profile` the exact one. Each run was on its own. Before is main at 33ac20f, where
breakpoints and any profile ran edge by edge in Odin.

| Mode | Duel before | Duel after | Panel before | Panel after |
| --- | ---: | ---: | ---: | ---: |
| No debugger | 36.15, 35.65 | 36.04 | 35.59, 36.68 | 36.65 |
| One breakpoint | 26.97, 27.18 | 34.97 | 27.96, 28.19 | 35.93 |
| Profile (before exact, after sampled) | 25.28, 25.58 | 34.79 | 25.57, 25.99 | 34.47 |
| Exact profile | — | 25.13 | — | 25.78 |

MHz; the after column is the first of three alternating rounds, the later two ran 5–10 % slower
across every mode as the host warmed, with the same order between modes. A breakpoint now costs
about 2–3 % and the sampled profile 3–6 %, against 24–30 % for the single-edge paths before. The
unwatched loop is unchanged within spread.

## 2026-11-29: CPU unit build, stack pops, -O3 (branch claude/sleepy-tharp-0d75a9)

Three host-only changes, each its own commit, with 600-vblank runs of the duel, panel and Lisp REPL images byte-identical to the base in snapshot, frame, audio, text and output. Findings and the ideas not taken are in [emulator-perf-2026-11-29.md](emulator-perf-2026-11-29.md). Each bench was run on its own.

**Emulator** (`make test-emulator-performance`), three rounds alternating the base (a585b15) and this branch: duel 33.54, 35.82, 34.87 MHz before and 48.49, 49.51, 49.07 after; panel 34.26, 36.76, 36.12 before and 50.24, 50.63, 51.08 after, about +41 % and +42 %. p99 frame work drops from 7.5–9.0 ms to 5.4–5.9 ms. With `AEVUM_EMULATOR_DEBUG=breakpoint` the branch runs 45.0–49.0 and 46.8–50.9 MHz, and with `profile` 46.3–47.5 and 49.1–49.5.

**Lisp REPL** (`aevum-monitor --native build/kernel.c32n --disk build/bench-lisp-repl.img --vblanks 600`), wall time, three alternating runs: 4.60, 4.58, 4.45 s before, 3.36, 3.26, 3.27 s after.

**Video** (`make bench-video`): unchanged within spread, as its code is (compose 0.77–0.80 ms, glyph on 1.34–1.37 ms, render 3.1–3.3 ms), with identical edge counts.

## 2026-11-29: the batched debugger and CPU unit merged with the sequencer (branch merge-pr34)

PR #34 merged with main at a28ee4d, which adds the sequencer (ADR 0032, ABI 19, snapshot v16).
The watched run is main's run loop with the sequencer's list edges, and the CPU unit now holds the
list engine. 600-vblank monitor runs of the duel, panel and Lisp REPL images, each with the
shipped kernel and with `kernel-seq-bench.c32n`, whose disk and console paths use the sequencer,
are byte-identical to main in snapshot, frame, WAV, text, disk and output. Each bench was run on
its own, three rounds alternating main and the merge.

| Build, mode | Duel MHz | Panel MHz |
| --- | ---: | ---: |
| main a28ee4d, no debugger | 36.46, 36.38, 36.47 | 37.00, 36.71, 36.89 |
| merge, no debugger | 47.34, 47.27, 47.60 | 49.44, 48.32, 48.92 |
| merge, one breakpoint | 46.41, 46.08, 45.88 | 47.49, 48.14, 46.92 |
| merge, sampled profile | 46.56, 47.12, 47.38 | 46.32, 48.16, 48.19 |

About +30 % (duel) and +33 % (panel) over main with no debugger; a breakpoint costs 2–3 % and the
sampled profile 0–5 %. p99 frame work is 5.6–6.1 ms against 7.5–7.8 ms. The Lisp REPL boot and
600 vblanks take 3.31, 3.31, 3.36 s against 4.30, 4.34, 4.29 s on main. The merge runs a little
below PR #34's own 49–50.7 MHz; the sequencer's per-edge checks in main's loop are the likely
cause, not profiled.

## 2026-11-29: the same merge brought up to main at ca8f9bc (branch merge-pr34)

Main at ca8f9bc adds the durable guest workbench (PR #36). PR #36 changes no hardware, binding,
ABI or snapshot code, so the run loop and the watch are as above. With the same build number, the
merged tree builds the same kernel, system and bench images as main. 600-vblank monitor runs of
the duel, panel and Lisp REPL images, each with the shipped kernel and with
`kernel-seq-bench.c32n`, are byte-identical to main in snapshot, frame, WAV, text, disk and
output. One round, each bench run on its own:

| Build, mode | Duel MHz | Panel MHz |
| --- | ---: | ---: |
| main ca8f9bc, no debugger | 36.35 | 35.77 |
| merge, no debugger | 46.22 | 46.18 |
| merge, one breakpoint | 44.38 | 44.41 |
| merge, sampled profile | 45.12 | 45.36 |

About +27 % (duel) and +29 % (panel) over main in this round, which ran a few percent slower
across the board than the rounds above. The Lisp REPL boot and 600 vblanks take 3.40 s against
4.47 s on main.

## 2026-11-30: the loader's text check, table driven (branch fast-elf-check)

Every program load, and the boot stage for the kernel object, checks the object's packed `.text`
(`elf_text_scan` in `compiler/elf_text.c`, called from `kernel/elf.c`). It used to decode every
instruction through `elf_text_decode` with a switch per opcode, set one starts bit per
instruction and decode again for each relocation. It now looks each opcode byte up in one table
whose value both classes it and, by a signed compare with the extension byte, passes an ordinary
short instruction. The starts map is preset to every halfword, so only a long instruction touches
it, clearing its operand's two halfwords. Short transfers and long instructions leave the inner
loop. A relocation's long instruction is found by `elf_text_long`, which tests the start bit inline.
The new `make bench-loader` (`tools/loaderbench`, guest `tests/kernel/loader_bench.c`) times
`elf_parse` of two embedded objects in exact guest clocks.

| Measure | Before (8551235) | After | Speedup |
| --- | ---: | ---: | ---: |
| DUEL, 93,758 bytes of `.text`, clocks per byte | 387.6 | 79.2 | 4.9 × |
| DUEL `elf_parse`, clocks (ms at 16 MHz) | 36,339,407 (2,271) | 7,426,284 (464) | |
| HELLO, 6,946 bytes of `.text`, clocks per byte | 405.9 | 76.8 | 5.3 × |
| Boot to the console bench's first phase, clocks | 38,074,180 | 14,995,291 | 2.5 × |
| Panic kernel, boot to its halt, clocks | 37,527,988 | 14,759,578 | |
| Test kernel (`make test-kernel`), clocks to its halt | 671,257,302 | 488,200,019 | |

Of DUEL's 7.4 M clocks after, the walk is about 4.9 M, the `.rel.text` checks of 2,078 relocations
about 2.1 M and the symbols about 0.35 M, from a disposable split of the bench. The walk's inner
loop is 21 native instructions per ordinary instruction, near the floor for this compiler's code:
unrolling it, a byte-wide table and checking branch targets during the walk instead of after it
each gained under 1 %, so none was kept.

## 2026-11-30: gui-g1 after merging main at 473148d (branch gui-g1)

The merge brings main's table-driven loader text check (PR #37) and live MOD sequencing (PR #38)
into the GUI G1 kernel. Before is gui-g1 at 42aed8a, after is the merge, on the same host. Each
bench was run on its own. The run lengths were measured by stepping aevum-mcp 250,000 clocks at a
time (1,600,000 for the music), and every budget below is a run-length budget, set to about twice
the measured length unless the merged value was already lower.

| Run length, clocks | Before | After | Budget before | Budget after |
| --- | ---: | ---: | ---: | ---: |
| No-disk boot to "/BIN/SHELL did not start" (`kernel.sh`) | 46,500,000 | 18,000,000 | 50,000,000 | 36,000,000 |
| Boot to the exports line, system disk (`symbols.sh`) | 46,500,000 | 17,750,000 | 50,000,000 | 36,000,000 |
| Boot to the guest workspace (`FS_BOOT_BUDGET`) | 50,500,000 | 21,750,000 | 64,000,000 | 44,000,000 |
| Blank-disk boot to "error: no /BIN/SHELL" (`workspace.py`) | 50,750,000 | 22,000,000 | 50 M + 10 M | 44,000,000 |
| Boot to the info block (debugview `KERNEL_INFO_CLOCKS`) | 46,500,000 | 17,750,000 | 48,000,000 | 36,000,000 |
| Boot to the info block (debugui `BOOT_CLOCKS`) | 46,500,000 | 17,750,000 | 50,000,000 | 36,000,000 |
| HELLO as /BIN/SHELL, first run (`shell.sh` quick restart) | 53,750,000 | 22,750,000 | 62,000,000 | main's 24 M + ten 4 M probes |
| Sound demo playing (`demos.sh`), copper-steps and synth | 67,200,000 | 30,400,000 and 28,800,000 | 50 M + 12 windows | 50 M + 7 windows (61.2 M) |
| System disk to the shell prompt | 58,500,000 | 24,750,000 | | |
| Test kernel to its halt (`kernel.sh`, cap) | 985,757,871 | 787,690,700 | 1,200,000,000 | 1,200,000,000 |
| Test kernel, checkpoint run (`kernel_checkpoint.sh`, cap) | 982,227,706 | 784,490,700 | 1,200,000,000 | 1,200,000,000 |
| Panic kernel to its halt (`kernel.sh`, the boot budget) | 46,440,878 | 17,762,926 | | |

The test kernel's cap stays at 1,200,000,000: twice its run is more than that. `pool.sh` keeps
main's task-table sampling, every 500,000 clocks over 20,000,000, which covers gui-g1's twelve
samples 2,000,000 apart. `demos.sh` keeps the 50,000,000-clock boot, which already covers twice
the music's start.

**`make bench-console`**, before then now. Boot to the first phase is 48,016,458 clocks against
18,503,317. The phases are the same within layout noise; masked spans, before then now:

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| `aevum_puts` of 40 chars | 8,785 and 8,865 | 7,753 and 5,775 |
| Print line, scrolls | 62,940 and 62,659 | 7,710 and 7,737 |
| scroll | 42,646 and 42,304 | 4,311 and 5,359 |
| `ConResize`, quiet console | 109,019 and 108,954 | 6,194 and 4,161 |
| hold save, 1 page | 5,275,357 and 5,275,436 | 6,605 and 7,575 |
| hold save, 8-thread program | 5,478,672 and 5,480,872 | 7,004 and 6,975 |
| `GraphicsResume`, 8 threads | 5,136,308 and 5,259,375 | 5,550 and 5,138 |
| Ctrl+Alt+F1, no graphics owner | 615,502 and 491,264 | 6,957 and 6,938 |
| SceneLease + SceneReturn | 5,539 and 5,587 | 4,493 and 5,465 |
| a task traps, its end | 78,545 and 81,655 | 4,787 and 4,855 |

No masked span passes the 8,295-clock limit; the longest is the hold save's 7,575, a take or copy
step with a tick and a switch, as in Task 8b fix round 1. The other phases moved by under 1 %.

**`make bench-loader`** (new with the merge): boot to the first check 22,308,950 clocks; DUEL
114,816 bytes of `.text` in 9,314,471 clocks, 81.1 a byte (79.2 on main for its 93,758-byte DUEL);
HELLO 6,946 bytes in 545,957, 78.6 a byte (76.8 on main).

**`make test-emulator-performance`**, before then now: the duel publishes 44 scenes in its 120
vblanks before and 92 now (Task 7 measured 28 under the old loader): the kernel boots about
30 M clocks sooner and DUEL loads about 4.9 times faster, so the window sits later in the duel.
Duel 41.62 and 43.87 MHz, p99 7.28 and 6.48 ms; panel 41.36 and 41.03 MHz, p99 6.89 and 9.63 ms
(host spread).

## 2026-11-30: GUI G1, final fix wave (branch gui-g1)

Ruling G1-R23 counts a timer tick served as a step ends as part of the step's span. Until now the
benches met such chains only by luck, so `make bench-console` gains five phases that land the tick
on purpose (`tests/kernel/console_bench_chain.c`): before each call the bench waits until timer 0
has a chosen number of clocks left, and the number grows by 250 a call (1,000 for `Print`), so the
tick lands at every point of the call. Phases 32 and 33 push Ctrl+Alt+F1 before each call while
text is shown over the bench task's graphics, so the tick that lands is one that shows a console,
the longest a tick does. Phase 34 borrows the screen over text shown, the longest borrow. The bench
host also takes an optional clock count and prints every masked span that long with its NPC every
250 clocks, which found the code in each chain below.

Before is bec232c with the SoundWait fix and the new phases; now is the wave. Each bench was run
on its own.

| Phase | Masked max, before | Now |
| --- | ---: | ---: |
| `aevum_puts` of 40 chars | 5,775 | 5,404 |
| Print line, scrolls | 7,809 | 6,449 |
| puts, tick landed (30) | 7,852 | 5,404 |
| Print, tick landed (31) | 7,809 | 6,152 |
| puts, console-show tick (32) | 9,576 | 7,128 |
| Print, console-show tick (33) | 9,542 | 7,885 |
| borrow over text, tick landed (34) | 12,086 | 5,662 |
| hold save, 1 page | 8,290 | 6,585 |
| hold save, 8-thread program | 6,975 | 6,906 |
| `GraphicsResume`, 1 page (a step with a tick, layout) | 5,210 | 5,974 |
| a task traps, its end | 4,855 | 4,319 |

- **The console writes.** A run of 32 characters on the shown console is about 5,700 clocks
  under the lock, about 170 a character, and a console-show tick about 3,800 more. The run is now
  16 characters (`kernel/console.c`), about 2,900 clocks with a scroll, so the longest chain,
  a `Print` run that scrolls with a show tick, a repaint row and a frame interrupt, is 7,885.
  `aevum_puts` of 40 characters costs 9,942 clocks a call against 8,853, and a Print line 63,738
  against 62,657, for the extra runs.
- **The borrow.** Over text shown, `lend_borrow` was one span of about 9,000 clocks: the display
  written back, the lender's jobs reaped twice, the release, a 64-store reset of the region table
  (about 1,750) and the borrower's console shown. It now opens a window after the lender's jobs
  are ended, after the owner changes and after the borrower's start, and the region table is reset
  with one FILLW (`graphics_reset_regions`, which every release toward a display, the hold's finish
  among them, also calls). A borrow
  cannot be followed by a console-show tick, since it forgets the console keys' later steps; its
  tick repaints a row of the borrower's console. Its longest chain is 5,662.
- **The hold save.** Its 8,290, the hold's finish (the region reset and the lender's console
  shown) with a tick and a switch, falls to 6,585 with the FILLW reset.

A run with every span over 7,500 sampled finds only phase 33's 7,885, four times, besides boot.
No span passes the 8,295-clock limit. An earlier build of this wave measured 9,968 in phase 25,
Ctrl+Alt+F1 with no graphics owner, once: the bench pushes the key's six events under one lock,
as an input interrupt drains a FIFO holding them all, and the console shown in the key, with a
tick that landed there by chance. The final build's layout puts no tick there (6,938); the chain
is Task 6's key path, outside this wave, and is noted for later. Boot to the first phase is
18,790,323 clocks against 18,503,317 at the merge, for the bench's new file.

## 2026-11-30: GUI G1, the span fix of ruling G1-R28 (branch gui-g1)

`make bench-console` on the fix, against 2bfb439 and the re-review's scratch phase 35. The bench
host now also pushes real events into the input FIFO when the guest asks (a tagged count and an
address in RAM), so phases 37 to 39 drain through the input interrupt, not a stand-in under one
lock. Each phase lands a tick on purpose, as phases 30 to 34 do.

| Phase | Masked max, before | Now |
| --- | ---: | ---: |
| Ctrl+Alt+F1, no graphics owner (25) | 6,938 (9,968 once) | 5,022 |
| Print, console-show tick (33) | 7,885 | 8,064 |
| Print, tick that shows another console (35, new) | 8,848 | 8,102 |
| Print, the tick after that show (36, new) | — | 7,495 |
| input FIFO full, 32 events (37, new) | about 22,000 | 6,945 |
| six-key burst, no owner, tick landed (38, new) | 9,130 | 7,560 |
| six-key burst over graphics, tick landed (39, new) | — | 5,901 |

- **The show in two ticks.** A tick that shows a different console no longer aims the old one
  and rewrites its record entry, about 860 clocks: it only takes it off the screen
  (`screen_end` 0), and the next tick finishes it (`vcon_show_finish`), taking no other key step.
  Phase 35 falls from 8,848 to 8,102, within 40 clocks of a show of the console already shown.
  Phase 33 rose from 7,885 to 8,064: the tick now also checks for a paused FIFO and a show to
  finish, and the layout moved.
- **The input drain.** `IRET` sets IE before its boundary check, so a level source still pending
  is entered again before any instruction runs with interrupts on (native-v2): splitting the
  drain by count alone would not have broken the span. The drain now moves at most 4 events and,
  if events remain, masks the FIFO's interrupt; the timer tick, the idle task and a drain that
  empties the FIFO unmask it. A full FIFO is now 8 drains of about 3,000 clocks with interrupts on
  between them; its longest span, 6,945, is a drain with a tick served as it ends.
- **The rescue key with no owner** shows at the next tick, as over graphics, and the FIFO's events
  after it are routed to the console it shows, so the key alone is 5,022.

No phase passes the 8,295-clock limit; the longest is phase 35's 8,102. Boot to the first phase
is 19,046,670 clocks against 18,790,323, for the bench's new file.

## 2026-11-30: Compiler peephole bundle (branch codegen-peephole)

Fix 3 of the [codegen study](codegen-study-2026-11-30.md): conditions as jumps (`&&`, `||`, `!`,
and an `if` that only breaks, continues or jumps branches straight to the target), `a != b` as
`SUB; JZ`, constant `JZ`, folded constants, shifts and narrowing, no mask before a narrow store,
a field update of a static or automatic object without `DUP`/`SWAP`, pure operands pushed in the
other order instead of swapped, `>=`/`<=` with a constant as one `ULT`, symbol plus offset as one
addend, `LOADB` for a zero test and no second bool normalisation. No ISA change.

| Measure | Before (473148d) | After | Change |
| --- | ---: | ---: | ---: |
| `make bench-loader`: DUEL `elf_parse`, clocks | 8,695,226 | 7,340,043 | −15.6 % |
| DUEL, clocks per `.text` byte | 82.2 | 78.1 | −5.0 % |
| HELLO `elf_parse`, clocks | 554,576 | 488,093 | −12.0 % |
| Boot to the loader bench's first check, clocks | 19,364,623 | 17,329,367 | −10.5 % |
| Boot to the console bench's first phase, clocks | 15,267,337 | 13,650,085 | −10.6 % |
| `aevum_putc`, no scroll, clocks | 721 | 711 | −1.4 % |
| Scroll, clocks | 41,206 | 40,153 | −2.6 % |
| ConClear, clocks | 67,588 | 58,991 | −12.7 % |
| Lisp REPL bench form, Return to `300`, edges (10,000-edge chunks) | 53,850,000 | 50,050,000 | −7.1 % |
| DUEL scenes in 120 vblanks (`test-emulator-performance`) | 93 | 92 | frame-paced |
| DUEL host MHz | 47.55 | 45.07 | host, noise and mix |
| `kernel.o` `.text`, bytes | 76,438 | 69,532 | −9.0 % |
| DUEL `.text`, bytes | 105,822 | 94,042 | −11.1 % |
| `LISP.o` `.text`, bytes | 147,192 | 126,668 | −13.9 % |

The loader figure falls for two reasons: the walk costs fewer clocks a byte and DUEL has 11 % less
`.text` to walk. The DUEL frame is paced by the scene wait, so its scene count does not move; the
host MHz figure measures the emulator, whose speed varies with the guest's instruction mix. The
REPL row is a copy of the `bench-blocks` REPL trace with 10,000-edge chunks instead of 1,000,000.

## 2026-11-30: stack exchange, phase 1 (branch stack-exchange)

[ADR 0033](../adr/0033-stack-exchange.md) adds `XCH n` and `PUT n`, makes `PICK n` read the
buffer for n ≤ 62 and makes `SWAP` one microword. The compiler is unchanged. The new
`make bench-xch` (`tools/xchbench`) runs the codegen study's hand loops as today's code and with
the new instructions, from the dispatch of a NOP before the code to one after it, and takes the
difference of 20 and 220 iterations.

| Loop, per unit | Today | Stack exchange | Change | Study's estimate |
| --- | ---: | ---: | ---: | --- |
| Loader walk, per instruction | 65 | 43 | −34 % | 43–45 |
| `memcpy` word loop, per word | 61 | 31 | −49 % | 30–40 |
| `check_relocations` loop with a stub callee, per entry | 385 | 256 | −34 % | about −160 with the real callees |
| `lisp_bitmap_has` and its call, less the 15-clock loop | 83 | 31 (no frame), 16 (inlined) | −63 %, −81 % | 84 to about 20 inlined |

Per instruction, straight-line from RAM with the entries on chip: `SWAP`, `XCH 1`, `XCH 5` and
`XCH 62` 1 clock; `PICK 5` with `PUT 6` or `DROP` 2 for the pair, against 9 for `LDL` with
`STL`. Far forms: `PICK 70` with `DROP` 10, `XCH 70` 14. `XCH 7` with depths 4 to 7 in RAM is 11,
one clock and four 3-edge fills.

The existing benches gain from `SWAP` and `PICK` alone, main 473148d against this branch:

| Measure | Main | Stack exchange |
| --- | ---: | ---: |
| `make bench-console`, `aevum_putc` no scroll, clocks per call | 721 | 666 |
| `make bench-console`, `ConPutAt`, clocks per call | 954 | 798 |
| `make bench-console`, boot to the first phase, clocks | 15,266,365 | 15,229,332 |
| `make bench-loader`, DUEL `elf_parse`, clocks | 8,695,230 | 8,658,961 |
| `make bench-loader`, boot to the first check, clocks | 19,363,649 | 19,326,814 |
| `test-emulator-performance`, duel and panel guest MHz, mean of two runs | 44.4, 45.9 | 44.0, 45.7 |

The host speed difference is within the run-to-run spread of about 1 MHz.

## 2026-11-30: gui-g1 after merging main at 204468f (branch gui-g1)

The merge brings main's compiler peephole bundle and the ADR 0033 stack exchanges (XCH, PICK,
PUT and a one-microword SWAP, PR #41) into the GUI G1 kernel, so every kernel and LIBGFX routine
is compiled anew. Before is gui-g1 at f6723e2 (the G1-R28 span fix), after is the merge, on the
same host; each bench was run on its own. G1 does not change `kernel/timing/timer.c` or the
compiler, so the Timer 1 path is main's, and `test-kernel-timing` checks both of its entry slots
(packed-native-v6's remeasure rule).

**`make bench-console`**, before and after. Boot to the first phase is 19,046,670 clocks against
16,939,800.

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| `aevum_putc`, no scroll | 800 and 735 | 2,639 and 3,791 |
| `aevum_puts` of 40 chars | 9,870 and 10,096 | 5,505 and 5,539 |
| scroll | 42,668 and 41,703 | 4,423 and 4,324 |
| Print line, scrolls | 64,319 and 62,876 | 6,574 and 6,494 |
| `ConPutAt` | 1,027 and 856 | 2,622 and 2,549 |
| `ConClear` | 48,948 and 48,036 | 6,690 and 6,552 |
| hold save, 1 page | 5,432,561 and 5,433,058 | 6,338 and 6,787 |
| Ctrl+Alt+F12 over a borrower, holds it | 40,297 and 38,251 | 7,393 and 6,847 |
| Ctrl+Alt+F1, no graphics owner | 627,449 and 542,000 | 5,022 and 4,550 |
| a task traps, its end | 81,651 and 77,437 | 4,319 and 4,094 |
| Print, console-show tick (33) | 201,229 and 199,006 | 8,064 and 7,874 |
| Print, tick that shows another console (35) | 183,136 and 181,997 | 8,102 and 7,905 |
| Print, the tick after that show (36) | 188,779 and 187,415 | 7,495 and 7,465 |
| input FIFO full, 32 events (37) | 159,714 and 159,670 | 6,945 and 6,499 |
| six-key burst, no owner (38) | 717,927 and 707,991 | 7,560 and 7,083 |
| six-key burst over graphics (39) | 717,959 and 708,611 | 5,901 and 6,782 |

No phase passes the 8,295-clock limit. The longest chained span is phase 35's 7,905; the longest
span that is one step alone is Ctrl+Alt+F12 over a borrower at 6,847. A run with every span over
7,500 sampled finds phase 33's 7,874 three times, phase 35's 7,905, one span of 7,952 in the
bench's setup between phases, and boot. The 2–4 % fewer clocks a call in the write paths are the
peephole code; `aevum_putc`'s masked maximum, 3,791, is a tick that landed in it.

**`make bench-loader`**: boot to the first check 20,010,372 clocks; DUEL 101,878 bytes of `.text`
in 7,847,132 clocks, 77.0 a byte; HELLO 6,430 bytes in 480,038, 74.7 a byte. At the 473148d merge
DUEL was 114,816 bytes at 81.1 a byte: the peephole code is smaller, and each byte checks faster.

**`make test-emulator-performance`**: the duel publishes 83 scenes in its 120 vblanks (92 at the
473148d merge); duel 48.86 MHz, p99 5.80 ms; panel 50.19 MHz, p99 5.53 ms. The scene count
depends on where the window falls in the duel.

**`make bench-xch`** gives main's figures unchanged, as G1 changes no microcode: walk 65 and 43
clocks an instruction, memcpy 61 and 31 a word, relocation 385 and 256 an entry, `bitmap_has` 98,
46, 31 (inline) and 15 (loop) a call; SWAP, XCH and PICK + DROP 1, 1 and 2 clocks.

The run lengths were measured by stepping aevum-mcp 250,000 clocks at a time (1,600,000 for the
music), and every budget is a run-length budget, set to about twice the measured length where that
is lower than the budget it had.

| Run length, clocks | At 473148d | Now | Budget before | Budget now |
| --- | ---: | ---: | ---: | ---: |
| No-disk boot to "/BIN/SHELL did not start" (`kernel.sh`) | 18,000,000 | 16,250,000 | 36,000,000 | 33,000,000 |
| Boot to the exports line, system disk (`symbols.sh`) | 17,750,000 | 16,000,000 | 36,000,000 | 32,000,000 |
| Boot to the guest workspace (`FS_BOOT_BUDGET`) | 21,750,000 | 19,750,000 | 44,000,000 | 40,000,000 |
| Blank-disk boot to "error: no /BIN/SHELL" (`workspace.py`) | 22,000,000 | 20,000,000 | 44,000,000 | 40,000,000 |
| Boot to the info block (debugview `KERNEL_INFO_CLOCKS`) | 17,750,000 | 16,000,000 | 36,000,000 | 32,000,000 |
| Boot to the info block (debugui `BOOT_CLOCKS`) | 17,750,000 | 16,000,000 | 36,000,000 | 32,000,000 |
| HELLO as /BIN/SHELL, first run (`shell.sh` quick restart) | 22,750,000 | 20,750,000 | 24 M + ten 4 M probes | unchanged |
| Sound demo playing (`demos.sh`), copper-steps and synth | 30,400,000 and 28,800,000 | 25,600,000 both | 50 M + 7 windows | 40 M + 7 windows (51.2 M) |
| System disk to the shell prompt | 24,750,000 | 22,500,000 | | |
| Test kernel to its halt (`kernel.sh`, cap) | 787,690,700 | 780,286,137 | 1,200,000,000 | 1,200,000,000 |
| Panic kernel to its halt (`kernel.sh`, the boot budget) | 17,762,926 | 15,982,092 | | |

The test kernel's cap, and the checkpoint run's, stay at 1,200,000,000: twice the run is more.
The test kernel's run at 473148d is before the final fix wave's and G1-R28's tests (174 now).

## 2026-11-30: GUI G1, the input drain's span budget (precheck I1-I3, branch gui-g1)

A check of the G1-R28 fix found that the tick unmasked the FIFO in the handler entry that had
masked it, so a drain, a tick and a drain made one span (about 8,300-8,600 with a show tick), and
that a lock step's end could serve a drain and a tick together (about 10,800). The drain now has
a budget of its handler's span (kernel/irq_span.c, kernel/input_drain.c): sched_interrupt reads
the clock as it is entered and knows whether it goes on with the last handler's span (entered
within 300 clocks of its end) or a lock span's (EI just set by kernel_unlock or kernel_window),
whose length it does not know. It starts an event only while its span has run under 2,500
clocks, 5,000 at the end of a handler that served the tick. The lock's end, the idle task and
every handler's end unmask a paused FIFO, the lock's end with interrupts on, so its drain is a
span of its own. The tick no longer unmasks the FIFO.

`make bench-console`, against the merge (efa5f5a), with two new phases forcing the two chains:

| Phase | Masked max, merge | Now |
| --- | ---: | ---: |
| Print, console-show tick (33) | 7,874 | 7,928 |
| Print, tick that shows another console (35) | 7,905 | 7,959 |
| Print, the tick after that show (36) | 7,465 | 7,422 |
| input FIFO full, 32 events (37) | 6,499 | 6,734 |
| six-key burst, no owner (38) | 7,083 | 4,190 |
| six-key burst over graphics (39) | 6,782 | 6,346 |
| twelve-event burst, show tick (40, new) | — | 5,182 |
| Print with six events and a show tick landed (41, new) | — | 7,730 |

No span passes the 8,295-clock limit; a trace of every span over 7,500 finds phases 33, 35 and
41 and one 7,543 in the bench's setup, besides boot. The bookkeeping costs about 50 clocks a
handler entry and a few stores a lock's end: a first build that called functions for it put
phase 35 at 8,215, so it is written into sched_interrupt itself. A full FIFO now reaches the
queues in rounds of about three events, so reading 32 with `GetEvent` takes longer (phase 37's
clocks a call doubled, as its reads now cross the next tick); twelve take about 64,000 clocks.
Boot to the first phase is 17,116,447 clocks.

The desktop now queues the pointer motions of one SDL poll as their last, so a 500-1,000 Hz
mouse sends at most one motion per poll between other events.

## 2026-11-30: GUI G1, the security-review fixes and a heavy key late in a drain (branch gui-g1)

**cac0fa1** (a resume's span starts afresh; idle sleeps when no drain moves), `make
bench-console`: no span over 8,295. Worst chained 7,968 (phase 35); phase 33 7,937; phase 36
7,528; phase 41 7,738; full FIFO (37) 6,798 a span and 160,046 clocks a call, back from 319,780,
which was the resume rounds starving; bursts 4,286, 4,304 and 4,357 (38-40). Worst single step
6,926 (Ctrl+Alt+F12 over a borrower). Margin 327.

**Phases 42 and 43** (precheck-review-3 N1): Ctrl, Alt, a character or none, then Ctrl+Alt+F12
(42) or Ctrl+Alt+F1 (43) over a borrower with the releases, pushed as one FIFO burst, so the key
is the 3rd or 4th event the handler routes and starts just under the 2,500-clock budget, with
the tick landed every 250 clocks across the burst. A review estimate put this at 9,300-9,600. It
measures 7,932 (42, fifteen spans of 7,926-7,932 in a trace over 7,500) and 6,976 (43), under
the limit, so the budget was not changed. The rest of the run is unchanged: worst chained 7,968
(phase 35). Boot to the first phase is 17,153,128 clocks.

The desktop now also queues each controller axis's motions of a poll as their last.

## 2026-11-30: Compiler: stack-resident locals (phase 2) (branch codegen-stack-locals)

[ADR 0034](../adr/0034-stack-resident-locals.md): aevumcc keeps up to 12 word locals of each
function on the data stack and reaches them with `PICK` and `PUT`. Parameters stay where the
caller pushed them, and a function with no frame access left drops `ENTER` and `LEAVE`. Default
on, `--no-stack-locals` to disable. Against main 204468f, each bench run on its own:

| Measure | Main 204468f | Stack locals | Change |
| --- | ---: | ---: | ---: |
| `make bench-loader`: DUEL `elf_parse`, clocks | 7,316,947 | 5,194,300 | −29.0 % |
| DUEL, clocks per `.text` byte | 77.8 | 55.5 | −28.7 % |
| HELLO `elf_parse`, clocks | 486,828 | 338,362 | −30.5 % |
| Boot to the loader bench's first check, clocks | 17,308,083 | 10,886,985 | −37.1 % |
| Boot to the console bench's first phase, clocks | 13,628,355 | 8,779,204 | −35.6 % |
| Console idle (handlers only), clocks | 769,801 | 646,433 | −16.0 % |
| `aevum_putc`, no scroll, clocks | 661 | 561 | −15.1 % |
| `aevum_puts` of 40 characters, clocks | 9,902 | 7,117 | −28.1 % |
| Scroll, clocks | 40,096 | 31,802 | −20.7 % |
| Print line that scrolls, clocks | 61,134 | 48,135 | −21.3 % |
| ConPutAt, clocks | 784 | 664 | −15.3 % |
| ConClear, clocks | 59,040 | 32,276 | −45.3 % |
| Lisp REPL bench form, Return to `300`, edges (10,000-edge chunks) | 48,270,000 | 27,670,000 | −42.7 % |
| `kernel.o` `.text`, bytes | 69,544 | 68,648 | −1.3 % |
| DUEL `.text`, bytes | 94,042 | 93,568 | −0.5 % |
| `LISP.o` `.text`, bytes | 126,668 | 126,504 | −0.1 % |
| DUEL scenes in 120 vblanks (`test-emulator-performance`) | 86 | 87 | frame-paced |
| `test-emulator-performance`, duel and panel host MHz, mean of two runs | 46.2, 48.0 | 42.8, 47.1 | host |

The emulator runs about 7 % fewer guest edges a second on the duel, whose mix now has more
`PICK` and `PUT` and fewer frame accesses. Each task takes 29–43 % fewer edges, so host time per
task still falls. The longest interrupts-off span of every console row is shorter: idle 1,738 → 1,297, `putc`
2,156 → 1,636, `puts` 8,767 → 6,255, scroll 5,273 → 3,762, Print line 8,733 → 6,225, ConPutAt
2,143 → 1,606 and ConClear 8,148 → 4,938 clocks.

Against the combined baseline of PR #41 (main 473148d), the loader is −40.3 %, boot to the console
bench's first phase −42.5 %, `putc` −22.2 %, ConPutAt −30.4 %, ConClear −52.2 % and the REPL form
−48.6 %. Phase 2 alone adds 29–43 points, where the study's estimate was 9 points on the REPL and
8 on boot and the loader: each access costs 1 clock, the bottom of the study's range, and the
prologue `STL`s and most `ENTER`/`LEAVE` pairs go as well.

`make bench-xch` now also compiles the study's loops in C (`tools/xchbench/cc-*.c`), per unit:

| Loop | Hand-written, stack exchange | Compiled, stack locals | Compiled, `--no-stack-locals` |
| --- | ---: | ---: | ---: |
| Loader walk, per instruction | 43 | 46 | 67 |
| `memcpy` word loop, per word | 31 | 33 | 57 |
| Relocation loop, stub callee, per entry | 256 | 193 | 326 |
| `lisp_bitmap_has` with its loop, per call | 46 | 56 | 104 |
| The bitmap loop alone | 15 | 12 | 22 |

The slot cap: 6 slots gave the REPL form 31,850,000 edges and the loader 5,325,321 clocks, 16
slots 27,630,000 and 5,179,258, within 0.3 % of 12 on every row.

## 2026-11-30: gui-g1 after merging main at eb91095 (branch gui-g1)

The merge brings main's stack-resident locals (ADR 0034, PR #42): aevumcc keeps up to 12 word
locals on the data stack with `PICK`, `PUT` and `XCH`, the trap data stack grows to 512 words, and
the crash record's backtrace scans the return stack. Every kernel and LIBGFX routine is compiled
anew. Before is gui-g1 at 50f2efb (the entries above), after is the merge, on the same host; each
bench was run on its own.

**`make bench-console`**. Boot to the first phase is 11,282,527 clocks against 17,153,128.

| Phase | Clocks/op | Masked max |
| --- | ---: | ---: |
| `aevum_putc`, no scroll | 674 | 2,064 |
| `aevum_puts` of 40 chars | 7,171 | 3,382 |
| Print line, scrolls | 51,161 | 4,945 |
| `ConPutAt` | 757 | 2,012 |
| `ConClear` | 39,946 | 5,327 |
| hold save, 1 page | 5,114,950 | 5,965 |
| Ctrl+Alt+F12 over a borrower, holds it | 27,011 | 5,084 |
| a task traps, its end | 60,037 | 2,693 |
| Print, console-show tick (33) | 184,366 | 5,933 |
| Print, tick that shows another console (35) | 171,829 | 5,959 |
| Print, the tick after that show (36) | 176,167 | 5,414 |
| input FIFO full, 32 events (37) | 159,590 | 5,952 |
| six-key burst, no owner (38) | 709,169 | 5,775 |
| six-key burst over graphics (39) | 706,128 | 6,153 |
| twelve-event burst, show tick (40) | 704,605 | 5,782 |
| Print with six events and a show tick landed (41) | 202,549 | 6,725 |
| burst, Ctrl+Alt+F12 over a borrower, tick (42) | 740,727 | 6,798 |
| burst, Ctrl+Alt+F1 over a borrower, tick (43) | 729,952 | 5,938 |

No span passes the 8,295-clock limit. The longest chained span is phase 41's 6,725 (7,968 in
phase 35 before), the longest span phase 42's 6,798 (7,932 before); a trace of every span over
6,000 finds phases 39, 41 and 42 and spans of 6,451-6,571 in the bench's setup, besides boot.
The margin grows from 327 to 1,497 clocks. The trapped task's record now comes from main's
return-stack scan, whose owner walk (owner.c) opens a window halfway, so the trap phase's spans
stay at 2,693.

**`make bench-stacks`**: the trap stack peaks at 22 of 512 data words and 7 of 1,024 return
words on the test kernel and on the console bench. Main measured 39 and 78 there with the TRAP
line and the task's end on the trap stack; gui-g1 runs both on the task's own slot. The deepest
task slot is 69 data and 286 return words (test kernel).

**`make bench-loader`**: boot to the first check 12,841,735 clocks (20,010,372 at the 204468f
merge); DUEL 101,362 bytes of `.text` in 5,599,537 clocks, 55.2 a byte (77.0); HELLO 6,274 bytes
in 335,994, 53.6 a byte (74.7).

**`make test-emulator-performance`**, two runs: the duel publishes 87 scenes in its 120 vblanks
(83 at the 204468f merge); duel 44.68 and 45.01 MHz, p99 6.64 and 6.46 ms; panel 48.07 and 49.09
MHz, p99 5.92 and 5.56 ms. At the 204468f merge they were 48.86 and 50.19 MHz in one run; main's
own entry puts the host spread at about 1 MHz, and these runs are about 4 MHz lower, which was
not profiled.

The run lengths were measured by stepping aevum-mcp 250,000 clocks at a time (1,600,000 for the
music), and every budget is a run-length budget, set to about twice the measured length where that
is lower than the budget it had.

| Run length, clocks | At 204468f | Now | Budget before | Budget now |
| --- | ---: | ---: | ---: | ---: |
| No-disk boot to "/BIN/SHELL did not start" (`kernel.sh`) | 16,250,000 | 10,750,000 | 33,000,000 | 22,000,000 |
| Boot to the exports line, system disk (`symbols.sh`) | 16,000,000 | 10,500,000 | 32,000,000 | 21,000,000 |
| Boot to the guest workspace (`FS_BOOT_BUDGET`) | 19,750,000 | 15,270,000 | 40,000,000 | 31,000,000 |
| Blank-disk boot to "error: no /BIN/SHELL" (`workspace.py`) | 20,000,000 | 13,750,000 | 40,000,000 | 28,000,000 |
| Boot to the info block (debugview `KERNEL_INFO_CLOCKS`) | 16,000,000 | 10,500,000 | 32,000,000 | 21,000,000 |
| Boot to the info block (debugui `BOOT_CLOCKS`) | 16,000,000 | 10,500,000 | 32,000,000 | 21,000,000 |
| Sound demo playing (`demos.sh`), copper-steps and synth | 25,600,000 both | 19,200,000 both | 40 M + 7 windows (51.2 M) | 27.2 M + 7 windows (38.4 M) |
| System disk to the shell prompt | 22,500,000 | 15,250,000 | | |
| Test kernel to its halt (`kernel.sh`, cap) | 780,286,137 | 640,278,703 | 1,200,000,000 | 1,200,000,000 |
| Panic kernel to its halt (`kernel.sh`, the boot budget) | 15,982,092 | 10,485,853 | | |

The workspace figure includes the `fs.list` that waits for it. The test kernel's cap stays at
1,200,000,000, as twice the run is more; it now runs 175 tests. `shell.sh`'s sampling window
(24 M and ten 4 M probes) was not remeasured and is unchanged.

One G1 test, `input_rescue_key`, failed after the merge. It checked that Ctrl+Alt+F1 shows
nothing before the next tick, but its keys started at whatever point the tick period had reached,
and with the new code a tick fell between the key and the check. It now starts its keys just after
a tick, as `con_record`'s tests do. It had returned with its console and a sleeping task left
open: the 18 console tests after it failed and the test kernel did not halt. All 175 pass now.

## 2026-11-30: Compiler: the value model and load reuse, phase 1 (branch codegen-reload-cse)

[ADR 0035](../adr/0035-value-model.md): aevumcc keeps a value loaded, or an address or result
computed again, in a straight line on the stack, until a store that may overlap it, a call, a
fresh or device access or a label. Storage classes decide what a store kills; `__shared` and
`__device` tag what must be read fresh, and the kernel was audited and tagged. On by default,
`--no-load-reuse` to disable.

Three builds, each from a clean scratch export, every bench run on its own and in sequence:
**main** (12ad1c2), **off** (this branch, the tags in, the compiler's default set to
`--no-load-reuse`) and **on** (this branch as committed). Off matches main to the clock on every
bench below, so the tags cost nothing and every change is reuse alone; the change column is on
against off. The two REPL edge rows and `aevum_puts` were repeated and gave the same figures.

**Performance, clocks** (edges where the bench reports edges):

| Bench | Main | Off | On | On vs off |
| --- | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,840,939 | 12,840,939 | 12,796,922 | −0.34 % |
| DUEL `elf_parse` | 5,599,537 | 5,599,537 | 5,539,145 | −1.08 % |
| HELLO `elf_parse` | 335,994 | 335,994 | 335,146 | −0.25 % |
| `bench-console`: boot to the first phase | 11,281,740 | 11,281,740 | 11,249,501 | −0.29 % |
| idle (handlers only) | 607,836 | 607,836 | 607,758 | −0.01 % |
| `aevum_putc` | 674 | 674 | 674 | 0 |
| `aevum_puts` of 40 characters | 7,171 | 7,171 | 7,458 | +4.00 % |
| scroll | 34,799 | 34,799 | 34,731 | −0.20 % |
| Print line that scrolls | 51,160 | 51,160 | 51,361 | +0.39 % |
| ConPutAt | 757 | 757 | 763 | +0.79 % |
| ConClear | 39,946 | 39,946 | 39,844 | −0.26 % |
| ConResize, quiet console | 82,581 | 82,581 | 82,593 | +0.01 % |
| ConCreatePixels 1024×768 + free | 1,820,032 | 1,820,032 | 1,823,971 | +0.22 % |
| hold save, 1 page | 5,114,950 | 5,114,950 | 5,274,901 | +3.13 % |
| hold save, 8-thread program | 5,198,881 | 5,198,881 | 5,199,316 | +0.01 % |
| GraphicsResume, 1 page | 4,962,270 | 4,962,270 | 4,938,308 | −0.48 % |
| TaskKill, held 8 threads | 35,977 | 35,977 | 35,843 | −0.37 % |
| Ctrl+Alt+F1, no graphics owner | 569,088 | 569,088 | 551,075 | −3.17 % |
| a task traps, its end | 60,037 | 60,037 | 61,232 | +1.99 % |
| puts, tick landed | 156,230 | 156,230 | 158,758 | +1.62 % |
| input FIFO full, 32 events | 159,576 | 159,576 | 159,602 | +0.02 % |
| burst, F12 over borrower, tick | 740,249 | 740,249 | 740,676 | +0.06 % |
| Lisp REPL form, Return to `300`, edges (10,000-edge chunks) | 27,810,000 | 27,810,000 | 27,670,000 | −0.50 % |
| Lisp REPL form under the exact profile, clocks | 31,380,848 | 31,380,760 | 31,262,052 | −0.38 % |
| `bench-blocks`: MOVER, MOVEK, the Lisp primitives | | | | unchanged (±3 edges) |
| `bench-stacks`: test kernel to its halt, edges | 638,087,366 | 638,087,366 | 637,696,994 | −0.06 % |
| `bench-stacks`: loader bench, edges | 18,776,738 | 18,776,738 | 18,671,485 | −0.56 % |
| DUEL scenes in 120 vblanks (`test-emulator-performance`) | 87 | 87 | 87 | frame-paced |

Every console row's longest interrupts-off span stays under 8,295 clocks; the largest is 6,810
(main 6,798). The hold-save and Ctrl+Alt rows wait for frames, so they move in steps of the
frame and its phase; the 8-thread save, which does the same work, is unchanged.

**Dynamic stack-register use**, from an exact native opcode profile (every dispatch and its
clocks, as `--profile` and `machine.profile_read` count them; the boot run's totals match
`aevum-monitor --profile` to the dispatch). Boot is the first 16,000,000 clocks of the kernel
on the system disk, the console run the console bench's first 60,000,000 clocks (a fixed window,
so its counts are a mix, not work), the REPL run the bench form from Return to `300`. Shares are
of the run's clocks.

| Run | Build | Dispatches | LOAD* | STORE* | PICK | PUT | DUP | OVER | SWAP | ROT | DROP | LDL | STL | LIT.long |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Boot | off | 7,424,125 | 575,413 | 191,444 | 991,581 | 490,406 | 335,481 | 382,909 | 17,549 | 13 | 90,501 | 26,202 | 8,414 | 284,451 |
| Boot | on | 7,400,927 | 572,291 | 190,736 | 994,124 | 496,430 | 327,749 | 388,928 | 17,392 | 13 | 90,301 | 26,000 | 8,409 | 281,599 |
| REPL | off | 15,536,318 | 1,147,649 | 274,652 | 1,876,304 | 673,163 | 724,543 | 541,907 | 40,935 | 0 | 1,436,939 | 15,819 | 8,321 | 285,724 |
| REPL | on | 15,470,795 | 1,139,873 | 274,180 | 1,873,146 | 676,720 | 723,015 | 536,110 | 40,665 | 0 | 1,442,322 | 15,816 | 8,321 | 282,583 |
| Console | off | 21,985,496 | 2,172,688 | 485,186 | 1,956,613 | 774,833 | 800,777 | 1,247,965 | 905,659 | 1,103 | 475,191 | 86,804 | 68,860 | 1,680,522 |
| Console | on | 21,962,644 | 2,166,474 | 483,060 | 1,965,049 | 784,438 | 796,275 | 1,249,049 | 909,777 | 1,103 | 478,052 | 86,115 | 68,517 | 1,678,125 |
| DUEL | off | 2,787,943 | 291,849 | 21,945 | 466,322 | 114,018 | 60,231 | 50,778 | 12,166 | 0 | 26,860 | 12,723 | 4,031 | 108,593 |
| DUEL | on | 2,755,421 | 288,969 | 21,494 | 461,860 | 113,110 | 59,338 | 50,255 | 11,947 | 0 | 26,438 | 12,509 | 4,031 | 107,011 |

`XCH` ran 0 times in every run. Share of clocks, off → on:

| Run | Loads | Stores | Stack shuffles | LDL/STL | All LIT |
| --- | ---: | ---: | ---: | ---: | ---: |
| Boot | 14.6 → 14.6 % | 4.4 → 4.4 % | 16.4 → 16.5 % | 0.95 → 0.95 % | 11.8 → 11.8 % |
| REPL | 12.9 → 12.9 % | 3.0 → 3.0 % | 19.9 → 19.9 % | 0.34 → 0.34 % | 13.2 → 13.1 % |
| Console | 11.0 → 11.0 % | 2.7 → 3.0 % | 13.0 → 13.1 % | 1.17 → 1.15 % | 9.5 → 8.9 % |
| DUEL | 22.5 → 22.3 % | 1.3 → 1.3 % | 15.2 → 15.1 % | 1.32 → 1.32 % | 11.1 → 11.3 % |

Loads fell by 0.4 % (boot), 0.7 % (REPL), 0.3 % (console window) and 1.0 % (DUEL), and
`LIT.long` by 1.0, 1.1, 0.1 and 1.5 %. On boot and the console they moved into stack work: `PICK`
and `PUT` rose by about as many as loads and long literals fell. On DUEL every group fell, since
there a held address or load replaced several instructions with one `PICK`. On the REPL loads,
long literals, `PICK` and `OVER` fell, and `PUT` and `DROP` rose by 3,557 and 5,383: the
temporaries' first copies and their cleanup.

**Stack depth and spills.** Logical data-stack depth at each dispatch (from DSP and DS_Base),
and the entries moved between the 64-entry on-chip buffer and RAM (from the Buffered signal):

| Run | Build | Median | 90th percentile | Peak | Dispatches deeper than 64 | Spilled / filled entries |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Boot | off | 22 | 48 | 82 | 1.78 % | 48 / 27 |
| Boot | on | 22 | 48 | 84 | 2.57 % | 50 / 29 |
| REPL | off | 52 | 66 | 129 | 11.8 % | 3,136 / 3,139 |
| REPL | on | 54 | 68 | 135 | 15.2 % | 4,677 / 4,680 |
| Console | off | 17 | 37 | 64 | 0 | 137 / 104 |
| Console | on | 17 | 37 | 64 | 0 | 130 / 96 |
| DUEL | off | 36 | 46 | 54 | 0 | 0 / 0 |
| DUEL | on | 36 | 46 | 56 | 0 | 0 / 0 |

`bench-stacks`: the test kernel's trap data stack peaked at 28 words of 512 off and 33 on, its
trap return stack at 11 and 17 of 1,024; the console bench's trap data stack at 22 both; the
task slots' data peaks at 1,026 words both.

**Static**, with the codegen study's analyser, and `.text`:

| | Main / off | On |
| --- | ---: | ---: |
| `kernel.o`: same global addressed again in a function | 531 | 473 |
| `kernel.o`: identical address and load recomputed | 110 | 87 |
| `kernel.o`: instructions | 37,095 | 37,029 |
| ROBOLISP: same global addressed again | 715 | 643 |
| ROBOLISP: identical address and load recomputed | 69 | 42 |
| ROBOLISP: instructions | 96,730 | 96,690 |
| `.text`: `kernel.o` / `LISP.o` / DUEL / ROBOLISP, bytes | 89,538 / 126,504 / 101,362 / 230,128 | 89,102 / 126,454 / 100,824 / 229,536 |

**Policy variants**, in the order they were tried (DUEL clocks; the REPL form under the profile):

| Variant | DUEL | REPL clocks | REPL dispatches |
| --- | ---: | ---: | ---: |
| First cut: `LDL` at 4 clocks, temporaries may displace locals, no branch or opening rule | 5,692,519 | 28,760,000 edges in the bench | |
| `LDL` at 1 clock, no displaced locals | 5,660,585 | | |
| and uses past a branch at half weight each | 5,686,551 | 31,467,477 | 15,595,920 |
| and the lost free opening charged (kept) | 5,539,149 | 31,262,853 | 15,471,932 |
| the same, uses past a branch at full weight | 5,516,666 | 32,766,985 | 16,398,332 |
| the same, uses past a branch not counted | 5,706,219 | 31,569,610 | 15,643,388 |

The first cut held values whose first copy stopped the stack-locals pass opening later locals
with their own stores (ADR 0034 §4), so each of those locals cost a `LIT 0` and a `PUT`; the
guides now charge that. It also counted a local's `LDL` at 4 clocks, which the pass turns into a
1-clock `PICK`, and let a temporary take a slot from one of the function's own locals.

**Layout.** The DUEL text check's inner loop is the same instructions in every build, but where it
sits 2 bytes later in its fetch words its `LOADB` and `LIT.long` pair takes 6 clocks a pass
instead of 5, 42,000 passes per load: about ±1.5 % of the loader bench. Clock rows carry that
much noise; the dispatch counts do not. `aevum_puts` and ConPutAt were not profiled and may be
such cases.

**Verdict.** Reuse helped where a function computes the same address or load several times
before a branch: the loader's ELF checks (−1.2 % instructions, −1.0 % loads, −1.5 % long
literals) and the Lisp interpreter (−0.4 % instructions, −0.5 % REPL edges). Elsewhere the effect
is within ±0.4 %. Its costs are slots and depth, not shuffles: stack-shuffle clocks stayed within
0.1 point of their share, but each held value is one more word, so the REPL's median depth rose
from 52 to 54, the share of dispatches deeper than the 64-entry buffer from 11.8 % to 15.2 %,
and the entries spilled from 3,136 to 4,677. That is still under 0.1 % of the REPL's clocks, but
the guides do not yet charge for depth past 64, and phase 2 should. The tags blocked reuse in the
kernel's hottest shared state: `sched_running` (47 sites in `kernel.o`), `vcon_view_top` on every
cursor update, `ticks`, the ready queues and the console-switch steps, each read fresh and each a
barrier; off matching main shows they cost nothing against main, only what reuse might have saved.
`aevum_puts` (+4.0 %) and the 1-page hold save (+3.1 %, a frame-paced row) are the largest
regressions. The following phase 2 entry profiles both.

## 2026-11-30: aevumcc phase 2, step 1: joins, the depth charge and the two regressions (branch codegen-ssa)

Step 1 of the [SSA plan](../designs/2026-11-30-compiler-ssa-design.md): value reuse
meets at joins, a forward branch that skips an early exit halves the uses past it, and a new
temporary that pushes a function past the 64-entry stack buffer is charged for the spill. This
entry sets the charge's two constants from measurement and explains phase 1's two regressions.

Three builds, each clean: **main** (12ad1c2, a scratch `git worktree`), **off** (this branch, an
export with the compiler's default set to `--no-load-reuse`) and **on** (this branch as
committed). Guest clocks are simulated, so a bench gives the same figure however the host is
loaded; each was nevertheless run alone per build, and the console rows, the REPL form and DUEL
were repeated with identical figures. Off matches main on every row except a few hundred clocks of
boot (main is a worktree checkout, the others exports). The change column is on against off. The
exact profiles come from the phase 1 scratch tool, extended to stop at a phase's end, to serve the
console bench's input requests, to record the data-stack depth at each call's return and to time
each dispatch that moved buffer entries against the same instruction moving none.

**Performance, clocks** (edges where the bench reports edges):

| Bench | Main | Off | On | On vs off |
| --- | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,841,735 | 12,840,939 | 12,757,133 | −0.65 % |
| DUEL `elf_parse` | 5,599,537 | 5,599,537 | 5,675,453 | +1.36 % (layout, below) |
| HELLO `elf_parse` | 335,994 | 335,994 | 343,558 | +2.25 % (the same loop) |
| `bench-console`: boot to the first phase | 11,282,527 | 11,281,740 | 11,214,925 | −0.59 % |
| idle (handlers only) | 607,836 | 607,836 | 647,718 | +6.56 % (layout, below) |
| `aevum_putc` | 674 | 674 | 653 | −3.12 % |
| `aevum_puts` of 40 characters | 7,171 | 7,171 | 7,095 | −1.06 % |
| scroll | 34,798 | 34,799 | 34,171 | −1.80 % |
| Print line that scrolls | 51,161 | 51,160 | 50,854 | −0.60 % |
| ConPutAt | 757 | 757 | 737 | −2.64 % |
| ConClear | 39,946 | 39,946 | 39,467 | −1.20 % |
| ConResize, quiet console | 82,581 | 82,581 | 81,514 | −1.29 % |
| ConCreatePixels 1024×768 + free | 1,820,037 | 1,820,032 | 1,801,884 | −1.00 % |
| hold save, 1 page | 5,114,950 | 5,114,950 | 5,114,948 | 0 |
| hold save, 8-thread program | 5,198,883 | 5,198,881 | 5,199,684 | +0.02 % |
| GraphicsResume, 1 page | 4,961,532 | 4,962,270 | 4,939,362 | −0.46 % |
| TaskKill, held 8 threads | 35,977 | 35,977 | 35,597 | −1.06 % |
| Ctrl+Alt+F12 over it, holds it | 27,011 | 27,011 | 26,461 | −2.04 % |
| Ctrl+Alt+F1, no graphics owner | 569,264 | 569,088 | 502,438 | −11.71 % (frame-paced) |
| SceneLease + SceneReturn | 4,552 | 4,551 | 4,461 | −1.98 % |
| a task traps, its end | 60,037 | 60,037 | 59,810 | −0.38 % |
| puts, tick landed | 156,229 | 156,230 | 157,822 | +1.02 % |
| Print + burst + show tick | 202,549 | 202,583 | 201,052 | −0.76 % |
| burst, F1 over borrower, tick | 729,952 | 729,954 | 734,948 | +0.68 % |
| Lisp REPL form, Return to `300`, edges (10,000-edge chunks) | 27,810,000 | 27,810,000 | 27,490,000 | −1.15 % |
| Lisp REPL form under the exact profile, clocks | 31,383,081 | 31,380,668 | 31,099,985 | −0.89 % |
| `bench-blocks`: block operations; the Lisp primitives | | | | unchanged; ±21 edges |
| `bench-stacks`: test kernel to its halt, edges | 637,878,703 | 638,087,366 | 635,875,708 | −0.35 % |
| `bench-stacks`: loader bench, edges | 18,777,534 | 18,776,738 | 18,776,412 | 0 |
| DUEL scenes in 120 vblanks | 87 | 87 | 87 | frame-paced |

The other console rows are within ±0.5 %. The longest interrupts-off span of any console row is
6,352 clocks (off 6,798), under the 8,295 bound.

**The two phase 1 regressions.** Both are gone in this build, and neither was extra work.

- *`aevum_puts` of 40 characters, 7,171 → 7,458 (+4.0 %) in phase 1.* The exact profile of the
  phase (40 calls) has 126,065 dispatches off and 126,485 on: 420 more (+0.33 %), about one more
  timer tick landing in a longer phase (17 more calls and returns). The clocks rose by 11,490,
  and 11,480 of them are in one loop: `vcon_write`'s per-character loop, the same instructions
  in every build, 1,640 passes (40 calls × 41 passes). Off it starts at 0x00CB16A8, a word boundary; phase 1's on build
  put it at 0x00CB1562, 2 bytes later in its fetch words, where seven of its `LOADB` and `STOREB`
  take 4 clocks instead of 3 (164,040 → 175,520 clocks for the loop). In this build
  it starts at 0x00CB14EC, on a boundary again, takes 164,040 clocks, and the row is 1.06 % faster
  than off. The recorded instruction timings point to fetch layout; padding was not varied independently.
- *Hold save, 1 page, +3.1 % in phase 1.* Busy clocks (all but `WAITIRQ`) were 5,059,760 off
  and 5,062,839 on (+0.06 %, 2,155 more dispatches); the rest, 156,872 clocks, is a third
  `WAITIRQ`: the bench polls with `TaskSleep(10)` (160,000 clocks) until HOLD gives the screen
  back, and phase 1's build missed one poll (the margin was not measured) and slept one more period. This
  build's busy clocks are 5,023,108 (−0.7 %) and it sleeps twice, as off does. A sleep quantum.
- *Idle +6.6 % in this build* is the same kind of case: the bench's own loop, 15 identical
  instructions in both builds, sits at 0x00CB4C92 off and 0x00CB4A0C on, where its `LIT.long`
  takes 3 clocks instead of 1 and its `LOAD` and `STORE` 4 instead of 3, while its `DUP` takes 2
  instead of 4: 2 clocks a pass, 20,000 passes. DUEL's +1.36 % is
  the text check loop phase 1 described, the same instructions 2 bytes later: its `LIT.long`
  takes 3 clocks instead of 1, 82,072 clocks over 42,300 passes, more than the whole difference;
  outside the loop DUEL is 6,000 clocks faster than off, and 1.3 % fewer instructions overall.
  Aligning loop heads would remove this noise; it is layout work, not reuse.

**The depth charge.** `VALUE_ENTRY_DEPTH` is the words a function's callers have in use when it
starts. Measured as the logical data-stack depth on the return from each call (the caller's depth
plus any result):

| Run | Calls | Median | 10th–90th percentile | Dispatches deeper than 64 |
| --- | ---: | ---: | --- | ---: |
| Lisp REPL form | 404,008 | 51 | 29–64 | 15.5 % |
| DUEL `elf_parse` | 16,533 | 37 | 30–40 | 0 |
| Boot, first 16 M clocks | 50,438 | 33 | 9–47 | 2.6 % |
| Console bench, first 60 M clocks | 231,457 | 16 | 12–35 | 0 |

`make bench-stacks` puts the task slots' data peaks at 50 to 65 words outside the deep-recursion
test. Only the REPL passes the buffer, so the constant takes its figure: 48, its median less the
result word, rounded to a setting that was benched. A sweep of 0, 16, 32 and 48 found the charge
changes no code at all up to 32 (`kernel.o`, `LISP.o`, ROBOLISP and DUEL identical) and a few
library functions at 48 (DUEL −94 clocks, loader −33): a function's own depth plus its locals
rarely passes 16, and a group's benefit is larger than a few words' spill. The REPL's depth
comes from recursion, which one constant cannot see.

`SPILL_CLOCKS` is the cost of one word past the buffer, spilled and later refilled. A dispatch
that moved one entry took 2.9 to 3.3 clocks more than the same instruction moving none, and 2.3
to 3.0 clocks an entry when it moved two to four, on boot, the REPL, the console bench and the
hold save (a RAM transaction is 3 edges). One spill and one fill is about 6 clocks: the
provisional 8 became 6.

**The half-per-branch rule.** Task 3 replaced phase 1's rule (a use counts half for every
conditional branch after its first copy) with one that counts only branches that can skip the
use: a jump past it, or one that skips an early return, `break` or `goto` out. Three builds,
the rest as committed:

| Rule | Loader | DUEL (outside its inner loop) | Console boot | REPL clocks (exact) | REPL spills |
| --- | ---: | ---: | ---: | ---: | ---: |
| Every conditional branch (phase 1) | 12,854,671 | 5,627,545 (3,938,324) | 11,308,298 | 31,380,861 | 4,721 |
| Jumps past the use only | 12,675,743 | 5,455,218 (3,849,351) | 11,120,904 | 32,499,998 | 6,880 |
| And early exits (committed) | 12,757,166 | 5,675,547 (3,985,575) | 11,214,925 | 31,099,985 | 4,778 |

Counting every branch gives back the joins' gains on the console (most rows within 0.3 % of off).
Without the early exits, values are held past `if (...) return` checks: the loader's ELF checks
gain (their early returns are error paths, rarely taken) but the Lisp REPL form loses 4.5 %
(858,000 more dispatches, most of them `DUP`, `PUT` and `DROP` of temporaries, and 44 % more
spills). The early-exit rule is kept; the trade is 3.5 % of DUEL's check outside its loop and
0.6 % of the loader against 4.3 % of the REPL. A profile of which way such branches go would
settle it.

**Dynamic stack-register use** (exact opcode profile; boot and console are fixed windows, so their
counts are a mix, not work):

| Run | Build | Dispatches | Loads | Stores | Stack shuffles | LDL/STL | `LIT.long` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Boot | off | 7,424,097 | 575,392 | 191,430 | 2,308,451 | 34,616 | 284,437 |
| Boot | on | 7,439,473 | 570,729 | 190,413 | 2,396,279 | 34,360 | 251,385 |
| REPL | off | 15,536,273 | 1,147,649 | 274,652 | 5,293,772 | 24,141 | 285,726 |
| REPL | on | 15,529,858 | 1,142,117 | 274,358 | 5,339,896 | 24,062 | 268,142 |
| Console | off | 21,985,496 | 2,172,688 | 485,186 | 6,162,141 | 155,664 | 1,680,522 |
| Console | on | 21,882,114 | 2,135,936 | 488,218 | 6,351,060 | 157,923 | 1,530,840 |
| DUEL | off | 2,787,943 | 291,849 | 21,945 | 730,375 | 16,754 | 108,593 |
| DUEL | on | 2,751,448 | 288,608 | 21,454 | 722,051 | 16,529 | 106,801 |

Share of clocks, off → on: loads 14.6 → 14.5 % (boot), 12.9 → 13.0 % (REPL), 11.0 → 11.2 %
(console), 22.5 → 22.4 % (DUEL); stack shuffles 16.4 → 16.8 %, 19.9 → 19.8 %, 13.0 → 12.2 %,
15.2 → 14.7 %. Against phase 1, the joins cut `LIT.long` much further (boot −11.6 %, REPL −6.2 %,
console window −8.9 %, against −1.0 %, −1.1 % and −0.1 %): a held address now reaches past the
`if` that used to end its region.

**Depth.** REPL median 52 → 54, 90th percentile 66 → 68, peak 129 → 140, dispatches deeper than
64 11.8 → 15.5 %, entries spilled 3,133 → 4,778 (phase 1: 4,677). The 1,645 more, at about 6
clocks each to spill and refill, cost under 0.04 % of the form's clocks. Boot median 22 → 21, peak 82 → 83; console, DUEL, `aevum_puts`
and the hold save never pass 64. `bench-stacks`: the test kernel's trap data stack peaked at 28
words off and 33 on (of 512), its trap return stack at 11 and 17 (of 1,024); the console bench's
trap data stack at 22 both; the task slots' data peaks at 1,026 to 1,031 words.

**Static** (the codegen study's analyser) and `.text`:

| | Main / off | On |
| --- | ---: | ---: |
| `kernel.o`: same global addressed again in a function | 531 | 445 |
| `kernel.o`: identical address and load recomputed | 110 | 79 |
| `kernel.o`: instructions | 37,095 | 37,001 |
| ROBOLISP: same global addressed again | 715 | 630 |
| ROBOLISP: identical address and load recomputed | 69 | 38 |
| ROBOLISP: instructions | 96,730 | 96,673 |
| `.text`: `kernel.o` / `LISP.o` / DUEL / ROBOLISP, bytes | 89,538 / 126,504 / 101,362 / 230,128 | 88,894 / 126,400 / 100,724 / 229,382 |

**Compile cost**, the compiler compiling itself (`build/aevumcc-self.c32n`, one run each, host
wall time): main 0.79 s and 111 MB peak resident, off 0.81 s and 122 MB, on 0.83 s and 123 MB.
There is no `--ssa-report` yet; step 2 adds the SSA path it reports on.

**Verdict.** With the joins, reuse now gains on every bench outside fetch-layout noise: the
loader 0.65 %, console boot 0.6 %, most console rows 0.5 to 3 %, the REPL 0.9 % (1.15 % in
edges) and the test kernel 0.35 %. The rows that are slower than off are a loop 2 bytes off its
fetch words (idle, DUEL, HELLO), a frame or sleep quantum, or under 1 %. Neither of phase 1's
regressions was reuse: `aevum_puts` was the `vcon_write` loop's fetch layout, and the hold save
a sleep period.

## 2026-11-30: aevumcc phase 2, step 2: the SSA round trip with naive lowering (branch codegen-ssa)

Step 2 of the [SSA plan](../designs/2026-11-30-compiler-ssa-design.md): every
eligible function is lifted to SSA and lowered straight back (`AEVUMCC_SSA=1`, `--ssa`). The
lowering is deliberately naive: a value used once and next stays on the data stack, a literal is
made again at each use, every other value goes to a frame slot (`STL` after its definition, `LDL`
per use), a block parameter takes two slots. Step 4 replaces it. The bar for this step is
correctness (all suites pass with every eligible function round-tripped), so slower and bigger
is the expected result and these benches are recorded, not gated.

Two clean builds of this tree, both exports of the committed `HEAD` (b21eb2b): **off** (the
default, `AEVUMCC_SSA=0`, the committed step 1 compiler) and **ssa** (`make AEVUMCC_SSA=1`,
the host and guest compilers default to `--ssa`). Guest clocks are simulated, so each bench gave
one figure however the host was loaded; each ran alone, one tree after the other. Off reproduces
step 1's "on" column exactly (loader 12,757,133, REPL 31,099,985, test kernel 635.9 M edges).
The change column is ssa against off.

**Performance, clocks** (edges where the bench reports edges):

| Bench | Off | Ssa | Ssa vs off |
| --- | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,757,133 | 25,004,516 | +96.0 % |
| DUEL `elf_parse` | 5,675,453 | 7,273,874 | +28.2 % |
| HELLO `elf_parse` | 343,558 | 460,252 | +34.0 % |
| `bench-console`: boot to the first phase | 11,214,925 | 19,452,360 | +73.5 % |
| idle (handlers only) | 647,718 | 689,004 | +6.4 % |
| `aevum_putc` | 653 | 676 | +3.5 % |
| `aevum_puts` of 40 characters | 7,095 | 13,808 | +94.6 % |
| scroll | 34,171 | 41,721 | +22.1 % |
| Print line that scrolls | 50,854 | 66,491 | +30.7 % |
| ConPutAt | 737 | 783 | +6.2 % |
| ConClear | 39,467 | 53,026 | +34.4 % |
| ConResize, quiet console | 81,514 | 95,193 | +16.8 % |
| ConResize 128x64/63, printer | 160,008 | 479,995 | +200 % (two more 160,000-clock frame periods) |
| ConCreatePixels 1024x768 + free | 1,801,884 | 1,843,817 | +2.3 % |
| hold save, 1 page | 5,114,948 | 5,274,425 | +3.1 % |
| GraphicsResume, 1 page | 4,939,362 | 5,174,504 | +4.8 % |
| TaskKill, held 8 threads | 35,597 | 46,474 | +30.6 % |
| SceneLease + SceneReturn | 4,461 | 4,776 | +7.1 % |
| a task traps, its end | 59,810 | 73,571 | +23.0 % |
| Print, console-show tick | 183,269 | 202,686 | +10.6 % |
| Print + burst + show tick | 201,052 | 211,630 | +5.3 % |
| Lisp REPL form, Return to `300`, edges (10,000-edge chunks) | 27,490,000 | 33,860,000 | +23.2 % |
| Lisp REPL form under the exact profile, clocks | 31,099,985 | 37,867,489 | +21.8 % |
| `bench-blocks`: block operations | | | clocks per operation and every edge count identical; ms/MiB rows +0 to +6 % |
| `bench-blocks`: Lisp primitives, edges | | | +3 to +16 % (`copy-vector-range` 116,445 → 135,385) |
| `bench-stacks`: test kernel to its halt, edges | 635,893,662 | 720,502,197 | +13.3 % |
| `bench-stacks`: loader bench, edges | 18,776,412 | 32,738,940 | +74.4 % |
| Emulator bench: DUEL scenes in 120 vblanks | 87 | 76 | −12.6 % |
| Emulator bench: DUEL, MHz | 41.98 | 39.63 | −5.6 % |

Rows within ±1 % are the frame-paced and input-burst rows (Ctrl+Alt+F2, the 6-key and 12-event
bursts, input FIFO full, `Print, tick landed`); three rows are faster by 1 to 9 % (Ctrl+Alt+F1 to
the owner's console, `puts, tick landed`, `borrow, tick landed`), rows that depend on where a
tick lands; not investigated further, as the step is not gated. The `aevum_puts` row is the
worst of the small operations: the exact profile of its phase shows 126,162 dispatches off and
197,703 on (+56.7 %), 56,444 of them frame operations where off had 361.

**Interrupts-off spans.** The longest interrupts-off span of any console row was 6,352 clocks off
and 8,395 on (`Print, tick after a show`; the hold save is next at 8,063), against the 8,295
bound. The bound is asserted by `tests/timing/input_flow_test.odin` on its own flow (the SSA run
of the suites at b21eb2b passed it); this figure is the console bench's own masked maximum, a
different measurement, and it is the one number this step moves past the limit. The naive
lowering lengthens the kernel's masked paths along with the rest of the code. Step 4 has to
bring it back; the spec's anti-goal stands.

**Dynamic stack and frame use** (exact opcode profile; boot and console are fixed windows):

| Run | Build | Dispatches | Clocks | Frame clocks (share) | Stack-shuffle clocks (share) | Loads | `LIT.long` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Boot | off | 7,439,345 | 15,936,531 | 149,342 (0.9 %) | 2,683,381 (16.8 %) | 570,675 | 251,382 |
| Boot | ssa | 7,396,310 | 15,999,959 | 5,431,168 (33.9 %) | 2,952,366 (18.5 %) | 379,201 | 115,151 |
| REPL | off | 15,529,845 | 31,099,985 | 106,112 (0.3 %) | 6,170,006 (19.8 %) | 1,142,115 | 268,146 |
| REPL | ssa | 19,994,192 | 37,867,489 | 1,208,924 (3.2 %) | 10,082,027 (26.6 %) | 1,155,504 | 274,527 |
| Console | off | 21,882,114 | 59,999,672 | 715,404 (1.2 %) | 7,330,736 (12.2 %) | 2,135,936 | 1,530,840 |
| Console | ssa | 23,011,438 | 59,999,961 | 11,701,341 (19.5 %) | 9,287,246 (15.5 %) | 1,507,622 | 880,587 |
| DUEL | off | 2,751,448 | 5,675,453 | 72,975 (1.3 %) | 834,686 (14.7 %) | 288,608 | 106,801 |
| DUEL | ssa | 3,774,883 | 7,273,874 | 417,104 (5.7 %) | 1,739,433 (23.9 %) | 326,381 | 119,278 |

The frame operations (`LDL`, `STL`, `ENTER`, `LEAVE`) are where the time goes: the boot window
runs 34,360 frame dispatches off and 1,194,502 on, the console window 157,923 and 2,571,861, the
REPL 24,063 and 264,100. Boot and console are fixed windows, so their dispatch counts do not mean
more work; the boot and console benches' own first phase took 1.96 and 1.73 times as long.
Loads fall (boot −33 %, console −29 %) and `LIT.long` falls (−54 %, −42 %); the cause was not
investigated, and the frame traffic costs far more than they save.

**Depth and spills.** The values that the lowering keeps on the stack across operands, and the
two-slot block parameters, deepen the data stack:

| Run | Median | 90th percentile | Peak | Dispatches deeper than 64 | Entries spilled (off) |
| --- | --- | --- | --- | ---: | ---: |
| REPL, off | 54 | 68 | 140 | 15.5 % | 4,767 |
| REPL, ssa | 77 | 95 | 210 | 78.3 % | 80,050 |
| Boot, off → ssa | 21 → 50 | 48 → 63 | 83 → 78 | 2.6 → 7.6 % | 49 → 34 |
| Console, off → ssa | 17 → 29 | 37 → 62 | 64 → 91 | 0 → 4.4 % | 185 → 4,083 |
| DUEL, off → ssa | 36 → 57 | 46 → 64 | 56 → 80 | 0 → 8.8 % | 0 → 16 |

(The REPL's spills are 17 times off's; at about 6 clocks each that is about 0.5 M clocks of its
6.8 M extra.) `bench-stacks`: the test kernel's trap data stack peaked at 33 words off and 61 on
(of 512), its trap return stack at 17 and 74 (of 1,024); the console bench's trap data stack at
22 and 49, its return stack 7 and 64; the task slots' data peaks fell (1,031 → 829) and the
return peaks stayed at 4,096 (the deep-recursion test). The trap stacks stay well inside ADR
0034's sizes.

**Static** (the codegen study's analyser) and `.text`:

| | Off | Ssa |
| --- | ---: | ---: |
| `kernel.o`: instructions | 37,001 | 48,485 (+31.0 %) |
| `kernel.o`: stack shuffles / frame ops, share of instructions | 27.9 % / 5.2 % | 37.5 % / 6.8 % |
| `kernel.o`: functions still using a frame | 290 of 830 | 314 of 830 |
| `kernel.o`: same global addressed again in a function | 445 | 504 |
| `kernel.o`: identical address and load recomputed | 79 | 108 |
| ROBOLISP: instructions | 96,673 | 123,822 (+28.1 %) |
| ROBOLISP: stack shuffles / frame ops | 29.6 % / 6.6 % | 38.9 % / 7.8 % |
| ROBOLISP: functions still using a frame | 548 of 1,433 | 621 of 1,433 |
| `.text` `kernel.o` | 88,894 | 112,498 (+26.6 %) |
| `.text` `LISP.o` | 126,400 | 160,580 (+27.0 %) |
| `.text` DUEL | 100,724 | 121,272 (+20.4 %) |
| `.text` ROBOLISP | 229,382 | 284,988 (+24.2 %) |
| `libc.o` / `libgfx.o` / `libsnd.o`, bytes | 9,720 / 67,332 / 52,944 | 11,692 / 76,540 / 59,508 |
| `kernel.c32n` / `kernel-test.c32n`, bytes | 167,840 / 432,292 | 195,888 / 484,212 |
| `aevumcc-self.c32n` (the compiler's own image), bytes | 207,652 | 254,096 (+22.4 %) |

The kernel's repeated global addresses rise 13 % and its recomputed address-and-load pairs 37 %
against off; not investigated, since step 3's GVN and step 4's back end replace both.

**Coverage** (`--ssa-report`, counted over the commands the build runs, one object per file; the
kernel set is the 93 objects behind `kernel.o`, which includes the runtime files it links):

| Set | Lifted | Refused | Reasons |
| --- | ---: | ---: | --- |
| `kernel.o` (kernel/, timing/, `elf_text.c`, runtime) | 778 | 39 | context 26, fixed 9, interrupt 1, variadic 3 |
| `LISP.o` | 736 | 2 | context 1, fixed 1 |
| DUEL (`replay.o`, the soccer sources) | 79 | 0 | |
| ROBOLISP (the Lisp runtime and soccer sources) | 828 | 2 | context 1, fixed 1 |
| The compiler's own sources (self build) | 1,065 | 6 | context 1, variadic 5 |

The refusals are the functions that save or restore a task context, run on a fixed stack, take
the interrupt, or are variadic: `Schedule`, `sched_interrupt`, `TrapGuard`, `Panic`, `Print`,
`memset` and the like. They stay on the old path unchanged.

**Compile cost.** Host wall time on one binary with `--no-ssa` against `--ssa`, three runs each,
the commands the build runs: the 93 kernel objects 0.54 to 0.55 s against 0.56; `LISP.o` 0.23
against 0.22; the compiler compiling itself 0.71 to 0.75 against 0.74 to 0.77. SSA construction,
the lift and the lowering add less than the run-to-run spread (about 0 to 4 %). The self build
peaked at 140.3 MB resident off and 139.6 MB on. The emulator figure the spec asks for (instructions
for one self-hosted compile of a sample file) needs `make test-selfhost`, which is only run on
request, so it is not measured here.

**Memory and recursion on the machine.** A counter behind `--ssa-report` already prints each
lifted function's peak arena (`ssa: NAME lifted arena BYTES`, `arena_used`). Over the 3,486
lifted functions of the five coverage sets (the table's sum; LISP.o and ROBOLISP share the Lisp
runtime, so unique functions are fewer; the 2,421 of the four non-compiler sets alone have median
32,224 bytes, 99th percentile 108,304 and maximum 150,120): median 42,360 bytes, 99th percentile
120,160, maximum 224,512
(`branch_order` in the compiler's own sources; next `stack_locals_rewrite` 198,696, then
`loop_stack_rewrite` 178,248; in the kernel `check_sections` 84,648, in LISP `lisp_reader_token`
143,184, in ROBOLISP `main` 150,120). The arena is freed after each function is lowered, so the
peak adds one function's 224 KB to the compiler's other tables: under 1.5 % of the self-hosted
compiler's 16 MiB.

The one recursion is variable construction (`read_join` through `add_operands` back to
`ssa_vars_read`, one level per join between a use and its definition). A scratch build with a
depth counter and a stack-pointer difference (not committed) found a deepest chain of 8 joins
(compiler sources; 6 in the kernel, LISP and DUEL; ROBOLISP not run) using 1,008 host stack bytes. The guest frames
of the three functions are `ENTER` 84, 48 and 116 bytes, about 270 bytes a level with the saved
return and arguments, so the deepest seen is about 2.2 KB. A function would need tens of
thousands of nested joins to threaten the stack; neither the arena nor the recursion threatens the
self-hosted compiler's 16 MiB. The dense tables are `nblocks × nvars` words; the largest function
(`branch_order`, 224 KB of arena) is the bound seen.

**Verdict.** As the spec expected, the naive round trip is slower and bigger: `.text` +20 to
+27 %, instructions +28 to +31 %, the loader's boot +96 %, DUEL +28 %, the REPL +22 %, the test
kernel +13 %, console rows from 0 to +95 %, the emulator bench's DUEL −5.6 % in MHz and −12.6 %
in scenes. The cause is the frame traffic (boot window 34,360 → 1,194,502 frame dispatches) and
the deeper stack it brings (REPL median 54 → 77, spills 17 times). The ConResize 128x64/63 row's
+200 % is two extra 160,000-clock frame periods, not work. The only measure past a stated limit
is the longest interrupts-off span (8,395 against 8,295), step 4's to fix. Correctness is met:
after the review fixes (b21eb2b) `rm -rf build && make test AEVUMCC_SSA=1` passes in full, the
test kernel at 175 passed and 0 failed, and `make test` passes on the default build (run for
this commit). Compile time and memory are not a concern.

## 2026-12-01: aevumcc phase 2, step 3: SCCP, GVN, LICM and DCE on the naive lowering (branch codegen-ssa)

Step 3 of the [SSA plan](../designs/2026-11-30-compiler-ssa-design.md) adds the passes
(SCCP, GVN with store forwarding, LICM, then DCE, the four run twice) between the lift and the
step 2 naive lowering, which is unchanged. Method as in step 2: two clean exports of `HEAD`
(dacee1e), **off** (the default, `AEVUMCC_SSA=0`) and **ssa** (`make AEVUMCC_SSA=1`, passes on),
each built from scratch, `fullbench.sh` run on each with each bench alone. Guest clocks are
simulated, so one figure each. Besides off, the ssa build is set against the step 2 ssa numbers
(logged above, b21eb2b) so the passes' own effect shows; the kernel and the compiler's sources
changed a little in between (off reproduces step 2's off to within 0.01 %: test kernel 635,874,351
against 635,893,662 edges), so the step 2 column is the guide, not a controlled A/B.

**Performance, clocks** (edges where the bench reports edges):

| Bench | Off | Step 2 ssa | Step 3 ssa | vs off | vs step 2 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,757,133 | 25,004,516 | 23,840,046 | +86.9 % | -4.7 % |
| DUEL `elf_parse` | 5,675,453 | 7,273,874 | 6,916,696 | +21.9 % | -4.9 % |
| HELLO `elf_parse` | 343,558 | 460,252 | 457,295 | +33.1 % | -0.6 % |
| `bench-console`: boot to the first phase | 11,214,925 | 19,452,360 | 18,645,424 | +66.3 % | -4.1 % |
| idle (handlers only) | 647,718 | 689,004 | 689,054 | +6.4 % | 0.0 % |
| `aevum_puts` of 40 characters | 7,095 | 13,808 | 14,291 | +101.4 % | +3.5 % |
| scroll | 34,171 | 41,721 | 42,545 | +24.5 % | +2.0 % |
| Print line that scrolls | 50,854 | 66,491 | 68,068 | +33.8 % | +2.4 % |
| ConPutAt | 737 | 783 | 741 | +0.5 % | -5.4 % |
| ConClear | 39,467 | 53,026 | 53,428 | +35.4 % | +0.8 % |
| ConResize, quiet console | 81,514 | 95,193 | 94,638 | +16.1 % | -0.6 % |
| ConCreatePixels 1024x768 + free | 1,801,884 | 1,843,817 | 1,841,272 | +2.2 % | -0.1 % |
| hold save, 1 page | 5,114,948 | 5,274,425 | 5,436,337 | +6.3 % | +3.1 % |
| GraphicsResume, 1 page | 4,939,362 | 5,174,504 | 5,257,310 | +6.4 % | +1.6 % |
| TaskKill, held 8 threads | 35,597 | 46,474 | 46,035 | +29.3 % | -0.9 % |
| a task traps, its end | 59,810 | 73,571 | 74,566 | +24.7 % | +1.4 % |
| Print, console-show tick | 183,269 | 202,686 | 203,665 | +11.1 % | +0.5 % |
| Lisp REPL form under the exact profile, clocks | 31,099,984 | 37,867,489 | 38,187,656 | +22.8 % | +0.8 % |
| Lisp REPL form, Return to `300`, edges (10,000-edge chunks) | 27,490,000 | 33,860,000 | 38,190,000 | +38.9 % | +12.8 % |
| `bench-stacks`: test kernel to its halt, edges | 635,874,351 | 720,502,197 | 722,532,517 | +13.6 % | +0.3 % |
| `bench-stacks`: loader bench, edges | 18,776,412 | 32,738,940 | 31,214,354 | +66.2 % | -4.7 % |
| `bench-blocks`: `copy-vector-range`, edges | 116,445 | 135,385 | 142,527 | +22.4 % | +5.3 % |
| Emulator bench: DUEL scenes in 120 vblanks | 87 | 76 | 76 | -12.6 % | 0 |

The rows not listed move by under 1 % from step 2 or are the frame-paced rows (`ConResize
128x64/63, printer` is two extra 160,000-clock frame periods again). The two REPL figures
disagree: the exact profile counts 20,137,532 dispatches and 38,187,656 clocks (+0.7 % and +0.8 %
on step 2), while the edges to the visible `300` rose 12.8 % (parked time 0.38 % to 2.04 % of the
run, and the edges once sat below the profile's clocks and now equal them). Where the extra 4 M
edges go was not investigated; the exact profile is the figure for the work. `copy-vector-range`
is the one block row that moved (the edge counts of every other primitive and every block
operation are within 1 % of step 2). The emulator bench's MHz are host time and noisy (DUEL 41.04
off, 39.63 step 2, 40.03 now); its scene count is the figure. The passes bought back 2 to 5 % of
the loader and console boots and did not touch the REPL, and the build is still +66 to +87 % on
those boots against off: the frame traffic of the naive lowering dominates what the passes save.

**Interrupts-off spans.** The longest interrupts-off span of any console row is now **8,648**
clocks (`Print, tick after a show`), against 8,395 at step 2, 5,372 for that row off (off's own
longest is 6,352), and the 8,295 bound: 353 clocks over, 4.3 %. It is the only row over; the next
are `Print, show other console tick` 8,288 (7 under), `Print, console-show tick` 8,260 and
`puts, console-show tick` 8,237. All four are the paths that run the console show while a tick
lands. The passes made them longer, not shorter (8,048, 8,025, 8,005 at step 2). Step 4 has to cut
at least 353 clocks from that path, or about 4.3 %, with every other row held under the bound.

**Dynamic stack and frame use** (exact opcode profile, same windows as step 2; the boot and
console windows are fixed, so a faster boot leaves more of the console window for the heavier
later phases and the console rows are not directly comparable):

| Run | Build | Dispatches | Clocks | Frame clocks (share) | Stack-shuffle clocks (share) | Loads | `LIT.long` |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Boot | off | 7,439,241 | 15,936,323 | 149,342 (0.9 %) | 2,683,354 (16.8 %) | 570,623 | 251,382 |
| Boot | step 2 | 7,396,310 | 15,999,959 | 5,431,168 (33.9 %) | 2,952,366 (18.5 %) | 379,201 | 115,151 |
| Boot | step 3 | 7,254,496 | 15,999,960 | 5,088,813 (31.8 %) | 2,742,380 (17.1 %) | 373,484 | 117,724 |
| REPL | off | 15,529,720 | 31,099,984 | 106,126 (0.3 %) | 6,169,952 (19.8 %) | 1,142,113 | 268,158 |
| REPL | step 2 | 19,994,192 | 37,867,489 | 1,208,924 (3.2 %) | 10,082,027 (26.6 %) | 1,155,504 | 274,527 |
| REPL | step 3 | 20,137,532 | 38,187,656 | 1,426,417 (3.7 %) | 10,750,869 (28.2 %) | 1,024,210 | 255,513 |
| Console | off | 21,882,114 | 59,999,672 | 715,404 (1.2 %) | 7,330,736 (12.2 %) | 2,135,936 | 1,530,840 |
| Console | step 2 | 23,011,438 | 59,999,961 | 11,701,341 (19.5 %) | 9,287,246 (15.5 %) | 1,507,622 | 880,587 |
| Console | step 3 | 20,833,521 | 59,999,961 | 15,555,196 (25.9 %) | 7,020,541 (11.7 %) | 1,382,115 | 812,394 |
| DUEL | off | 2,751,448 | 5,675,453 | 72,975 (1.3 %) | 834,686 (14.7 %) | 288,608 | 106,801 |
| DUEL | step 2 | 3,774,883 | 7,273,874 | 417,104 (5.7 %) | 1,739,433 (23.9 %) | 326,381 | 119,278 |
| DUEL | step 3 | 3,525,937 | 6,916,696 | 522,630 (7.6 %) | 1,665,563 (24.1 %) | 298,761 | 110,319 |

Loads fall by 1.5 % (boot), 11.4 % (REPL), 8.3 % (console) and 8.5 % (DUEL) against step 2, and
the dispatches of the boot and DUEL fall 1.9 and 6.6 %, but the frame clocks of DUEL rise 25 %
and the REPL's by 18 %: the passes cut loads and recomputed values, and the naive lowering puts
what they keep alive in frame slots. Depth (median, 90th percentile, peak, share of dispatches
deeper than 64, the REPL's entries spilled): REPL step 2 77, 95, 210, 78.3 %, 80,050 against
**step 3 89, 110, 231, 85.9 %, 159,787**; boot 50, 63, 78, 7.6 % against 49, 64, 80, 7.5 %;
console 29, 62, 91, 4.4 % against 32, 63, 94, 5.1 %; DUEL 57, 64, 80, 8.8 % against 59, 64, 84,
9.9 %. The REPL's spills doubled, and they are why its clocks did not fall with its loads. The
trap stacks: the test kernel's data stack peaked at 33 words off, 61 at step 2 and 64 now (of
512), its return stack 17, 74 and 78 (of 1,024); the console bench's 22, 49, 50 and 7, 64, 68;
the task slots' data peak 1,031, 829, 831, return 4,096 each. All stay well inside ADR 0034.

**Static, `.text` and image size.**

| | Off | Step 2 ssa | Step 3 ssa | vs step 2 |
| --- | ---: | ---: | ---: | ---: |
| `kernel.o`: instructions | 37,001 | 48,485 | 47,631 | -1.8 % |
| `kernel.o`: stack shuffles / frame ops | 27.9 % / 5.2 % | 37.5 % / 6.8 % | 38.1 % / 7.6 % | |
| `kernel.o`: functions still using a frame | 290 of 830 | 314 | 320 | |
| `kernel.o`: same global addressed again in a function | 445 | 504 | 420 | -16.7 % |
| `kernel.o`: identical address and load recomputed | 79 | 108 | 53 | -50.9 % |
| `kernel.o`: loads in loops, of all loads | 488 of 2,501 | 447 of 2,566 | 423 of 2,307 | |
| ROBOLISP: instructions | 96,673 | 123,822 | 120,813 | -2.4 % |
| ROBOLISP: stack shuffles / frame ops | 29.6 % / 6.6 % | 38.9 % / 7.8 % | 39.5 % / 9.0 % | |
| ROBOLISP: recomputed address and load | 38 | 46 | 3 | |
| `.text` `kernel.o` | 88,894 | 112,498 | 110,058 | -2.2 % |
| `.text` `LISP.o` | 126,400 | 160,580 | 154,976 | -3.5 % |
| `.text` DUEL | 100,724 | 121,272 | 118,830 | -2.0 % |
| `.text` ROBOLISP | 229,382 | 284,988 | 276,806 | -2.9 % |
| `libc.o` / `libgfx.o` / `libsnd.o`, bytes | 9,720 / 67,332 / 52,944 | 11,692 / 76,540 / 59,508 | 11,704 / 74,716 / 57,668 | 0 / -2.4 / -3.1 % |
| `kernel.c32n` / `kernel-test.c32n`, bytes | 167,840 / 432,308 | 195,888 / 484,212 | 192,332 / 476,576 | -1.8 / -1.6 % |
| `aevumcc-self.c32n`, bytes | 228,628 | 254,096 | 275,628 | the compiler grew by the step 3 files; vs off +20.6 % (step 2 +22.4 %) |

The recomputed address-and-load pairs that step 2 saw rise (79 to 108) now fall under off's
(53 against 79), the repeated global addresses are 6 % under off's, and `.text` is 2 to 3.5 %
under step 2: this is what GVN and LICM are for. The frame ops rise as a share, because the
instructions they sit among fell and the naive lowering spends a slot per kept value. Against
off the build is still +18 to +24 % in `.text`.

**What each pass removed, statically.** Over the objects the build makes (`--ssa-report`, summed;
the load counts are the loads in the SSA form of the lifted functions before the passes and after
all four, `LOAD*` operations in the blocks, from a scratch compiler that counts around each pass,
not committed). The pass columns are the totals over both rounds.

| Set | Lifted | Refused | Loads before / after | SCCP loads | GVN loads | LICM moves | DCE loads |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `kernel.o` | 778 | 39 | 2,326 / 2,043 (-12.2 %) | 0 | -283 | 104 ops, 2 loads | 0 |
| `LISP.o` | 736 | 2 | 3,214 / 2,843 (-11.5 %) | 0 | -371 | 158 ops, 5 loads | 0 |
| DUEL | 79 | 0 | 341 / 323 (-5.3 %) | 0 | -18 | 55 ops, 0 loads | 0 |
| ROBOLISP | 828 | 2 | 3,585 / 3,190 (-11.0 %) | 0 | -395 | 213 ops, 5 loads | 0 |
| The compiler's own sources | 1,147 | 6 | 8,126 / 7,039 (-13.4 %) | 0 | -1,087 | 972 ops, 50 loads | 0 |

The `--ssa-report` totals behind it, as `folded F branches K removed R reused L forwarded S
hoisted H`: `kernel.o` 1,182, 3, 596, 278, 5, 104; `LISP.o` 2,557, 0, 801, 371, 0, 158; DUEL 333,
0, 132, 18, 0, 55; ROBOLISP 2,935, 0, 948, 395, 0, 213; the compiler's sources 883, 1, 425,
1,083, 4, 972. Only GVN removes a load (reused plus forwarded equal its column): SCCP folds
constants (it settled 3 branches in `kernel.o`, 1 in the compiler, none in the rest), LICM moves
and DCE finds no dead load left after GVN. Operations in the SSA form, constants included
(a constant is written again at each use, so this is not an instruction count), lifted to final:
`kernel.o` 30,671 to 23,249 (SCCP -3, GVN -6,830, DCE -589), `LISP.o` 47,856 to 34,593 (GVN
-12,467, DCE -796), DUEL 6,177 to 4,315 (GVN -1,739, DCE -123), ROBOLISP 54,923 to 39,580 (GVN
-14,409, DCE -934), the compiler 69,238 to 53,952 (SCCP -2, GVN -14,885, DCE -399). The loads
that GVN brought round a back edge (`gvn-loop` lines): 0, 4, 0, 4, 14; the loads LICM moved out
of loops: 2, 5, 0, 5, 50. The frame loads (`LDL`) of the SSA form are unchanged by every pass (195
in `kernel.o`, as lifted). The refusals are step 2's.

**Compile cost.** Host wall time, one binary with `--no-ssa` against `--ssa`, three runs each,
the commands the build runs: the 93 kernel objects 0.38 to 0.39 s against 0.40; `LISP.o` 0.20 to
0.22 against 0.21 to 0.22; the compiler compiling itself 0.71 to 0.72 against 0.74 to 0.75 s
(+3 to +4 %). The self build's resident size was 149.3 MB off and 148.9 MB ssa. The passes add
about as much host time as the lift did at step 2; not a concern.

**LICM of pure operations only, the cost the reviewer asked about.** LICM hoists a pure operation
(`p != 0`, `arr + k*4`) whenever its operands are invariant, with no cost model, which lengthens
what is live across the loop; under the naive lowering that is a frame slot for each. A scratch
build, not committed, hoists no pure operation by itself (a pure operation moves only when a
load or a division that moves needs it as an operand; loads and divisions move as before) and is
set against the committed LICM on the benches that carry the cost model's question:

| | LICM as committed | no pure-only hoisting | the hoisting buys |
| --- | ---: | ---: | ---: |
| Loader boot to the first check, clocks | 23,840,046 | 23,877,925 | 0.2 % |
| DUEL `elf_parse`, clocks | 6,916,696 | 6,962,525 | 0.7 % |
| Console boot to the first phase, clocks | 18,645,424 | 18,696,462 | 0.3 % |
| REPL form, exact profile, clocks | 38,187,656 | 38,795,866 | 1.6 % |
| REPL form, edges | 38,190,000 | 38,750,000 | 1.4 % |
| REPL depth median / peak, entries spilled | 89 / 231 / 159,787 | 86 / 231 / 159,083 | |
| Console bench, longest interrupts-off span | 8,648 | 8,667 | |
| `kernel.o` `LDL` + `STL` / instructions | 2,417 / 47,631 | 2,342 / 47,461 | 3.2 % of the frame ops |
| `LISP.o` `LDL` + `STL` / instructions | 3,813 / 67,676 | 3,649 / 67,511 | 4.3 % |
| DUEL `LDL` + `STL` / instructions | 3,622 / 51,865 | 3,459 / 51,619 | 4.5 % |
| `LISP.o`, DUEL: sum of the `ENTER` frame words | 15,970, 6,934 | 15,798, 6,813 | 1.1, 1.7 % |

So the effect the reviewer expected is there and small. Hoisting every invariant pure operation
adds 3 to 4.5 % more frame accesses and 0.2 to 0.5 % more instructions, 1 to 2 % more frame words,
and pays for itself in clocks: the benches run 0.2 to 1.6 % faster with it than without, and the
longest span is 19 clocks shorter. It is not why the REPL's depth grew from step 2 (77 median at
step 2 and 86 without pure hoisting): GVN, which keeps values alive that were recomputed, or the
two together, is the likelier cause, and was not isolated. For task 14: against the naive
lowering a pure hoist is a net win by a small margin, so the cost model should not forbid
hoisting a cheap pure operation by itself; it should charge the slot or stack position the moved
value holds across the loop, and a back end that keeps such values on the stack or
rematerialises a constant or a base plus offset will change the answer.

**`LIT.long`.** The measured cost of a `LIT.long` against a short `LIT` is in `compiler/ssa_cost.c`
as 4 clocks against 1, from the `make bench-xch` rows "DROP", "LIT short + DROP" and "LIT.long +
DROP" (64 of each between two NOPs against none: 1.00, 2.00 and 5.00 clocks). The rows are added
to `tools/xchbench/op.odin`. A literal that the back end can make with a short `LIT` or fold into
an operand saves 3 clocks a use. The SSA build executes 255,513 `LIT.long` in the REPL window,
812,394 in the console window and 110,319 in DUEL's, so 3 clocks each is the most a cheaper
literal can win there (a ceiling: not every constant has a short form).

**Verdict.** The passes did what they should statically: loads -5 to -13 %, recomputed
address-and-load pairs under off's, operations in the SSA form -22 to -30 %, `.text` -2 to -3.5 %
and the loader and console boots -4 to -5 % against step 2. They did not help the REPL (+0.8 %
clocks, spills doubled) and made the one stated limit worse: the longest interrupts-off span is
8,648 against 8,295 (step 2 8,395). Against off the build is still +66 to +87 % on the boots, +22
% on the REPL, +13.6 % on the test kernel's edges and +18 to +24 % in `.text`: the naive
lowering's frame traffic, which step 4 replaces, is where those costs sit. Step 4 starts with the
console show path 353 clocks over its bound and with the REPL's stack depth (median 89, 85.9 % of
dispatches deeper than 64, 159,787 spills) as its two measures. `make test` passes (default
build).

## 2026-12-01: aevumcc phase 2, step 4: stack allocation and lowering, headline (branch codegen-ssa)

Step 4 of the [SSA plan](../designs/2026-11-30-compiler-ssa-design.md) replaces the naive
lowering on the SSA path: values get stack slots or frame words from liveness and the cost model
(`ssa_alloc.c`, `ssa_interfere.c`), block parameters are written by parallel copies at each edge
(`ssa_edges.c`), and the stack-locals pass no longer runs on SSA output. These are headline figures
from one `make AEVUMCC_SSA=1` build of the working tree, each bench alone; the full measurement
(off against ssa, profiles, `.text`, compile cost) is step 4's measurement task. Step 3's ssa and
off columns are copied from the entry above.

| Bench | Off (step 3 entry) | Step 3 ssa | Step 4 ssa | vs off | vs step 3 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,757,133 | 23,840,046 | 14,282,332 | +12.0 % | -40.1 % |
| DUEL `elf_parse` | 5,675,453 | 6,916,696 | 5,853,561 | +3.1 % | -15.4 % |
| `bench-console`: boot to the first phase | 11,214,925 | 18,645,424 | 12,317,363 | +9.8 % | -33.9 % |
| Lisp REPL form under the exact profile, clocks | 31,099,984 | 38,187,656 | 32,409,626 | +4.2 % | -15.1 % |

**Interrupts-off spans.** The longest of any console row is now **6,356** clocks (`input FIFO
full, 32 events`), under the 8,295 bound; `Print, tick after a show`, 8,648 at step 3, is 5,869.
No budget was changed. Still to come before the SSA path can match off: shuffle reduction (step
4's next task: the commutative operand order that today loads both operands of an `ADD` whose
first is a slot), and opening slots with their first store as ADR 0034 does (each opened slot is
a `LIT 0` and a `DROP` per call today).

## 2026-12-01: aevumcc phase 2, step 4b: the on-chip stack as registers (branch codegen-ssa)

Step 4b treats the 64-entry data-stack buffer as a register file and the RAM stack and frames as
the program stack. A function's slots are no longer capped at 12: it takes as many positions as
fit above `VALUE_SSA_ENTRY_DEPTH` callers' words and its own peak of temporaries, up to the soft
cap `SSA_REG_CAP` (owner, for headroom: interrupt handlers and callees push on top, and a task
switch saves the buffer); the most used values win and the rest go to the frame
(`ssa_alloc_calls.c`). A value live across a call is charged `SPILL_CLOCKS` for each call where
the callee's words (its `Symbol.stack_need` when step 4 lowered it earlier, else
`VALUE_CALLEE_DEPTH`) would push the buffer past 64, at the call's weight, against the frame's
`LDL`/`STL`. The entry and the blocks that follow it with nothing to copy open their positions by
their first stores instead of `LIT 0` (`ssa_open.c`), and the head of every loop of weight 8 or
more is word-aligned by a 2-byte pad `NOP` that layout puts in only where the head would start at
an odd half-word (`image_layout.c`). Software only: spills stay legal.

Builds are scratch exports of the working tree, each bench alone; guest clocks are exact. **off**
is `AEVUMCC_SSA=0`, **step 4** is 707206f with `AEVUMCC_SSA=1`, **4b** is this entry with the
chosen constants (`SSA_REG_CAP` 12, `VALUE_SSA_ENTRY_DEPTH` 31, `VALUE_CALLEE_DEPTH` 23).
Profiles and spills come from the phase 1 scratch tool (exact opcode profile, data-stack depth and
the entries moved between buffer and RAM, from DSP, DS_Base and Buffered).

| Bench | Off | Step 4 | 4b | 4b vs off | 4b vs step 4 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,757,133 | 14,281,553 | 14,011,812 | +9.8 % | −1.9 % |
| DUEL `elf_parse` | 5,675,453 | 5,853,562 | 5,822,971 | +2.6 % | −0.5 % |
| `bench-console`: boot to the first phase | 11,214,925 | 12,316,579 | 12,092,754 | +7.8 % | −1.8 % |
| Lisp REPL form under the exact profile, clocks | 31,099,997 | 32,408,964 | 31,838,703 | +2.4 % | −1.8 % |

**Implicit spills and fills** (entries moved between the buffer and RAM; the first-class measure
from now on):

| Window | Off | Step 4 | 4b |
| --- | ---: | ---: | ---: |
| Boot (16 M clocks) | 49 / 28 | 35 / 0 | 35 / 0 |
| REPL form | 4,779 / 4,768 | 26,121 / 26,120 | 2,933 / 2,933 |
| Console bench (60 M clocks) | 185 / 153 | 23 / 0 | 21 / 0 |
| DUEL `elf_parse` | 0 / 0 | 0 / 0 | 0 / 0 |
| Loader boot (14 M clocks) | 13 / 0 | 0 / 0 | 0 / 0 |

The call charge is what cut the REPL's spills by 89 %, below off's. Median logical depth on
return from a call (boot / REPL / console / DUEL): off 33 / 51 / 16 / 37, step 4 32 / 63 / 18 /
36, 4b 27 / 48 / 17 / 34.

**Gates.** The longest interrupts-off span of any console row is **7,170** clocks (`burst, F12
over borrower, tick`; step 4 6,327), under 8,295. The test kernel's trap data stack peaked at 33
words of 512 (step 4 32): ADR 0034 sized it at 512 for a peak of 39 under 12 slots, and the cap
of 12 keeps that argument.

**The register cap** (owner's sweep; `VALUE_SSA_ENTRY_DEPTH` 31, `VALUE_CALLEE_DEPTH` 23;
"budget" is no cap, 64 − 31 − the function's peak of temporaries):

| Cap | Loader boot | DUEL | Console boot | REPL clocks | REPL spills / fills | Other spills (boot, console) | Masked max | Trap data peak |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 8 | 14,031,817 | 5,817,668 | 12,121,406 | 32,267,629 | 3,093 / 3,093 | 33, 21 | 7,370 | 33 |
| 12 | 14,011,812 | 5,822,971 | 12,092,754 | 31,838,703 | 2,933 / 2,933 | 35, 21 | 7,170 | 33 |
| 16 | 14,012,002 | 5,824,195 | 12,092,754 | 31,835,044 | 2,929 / 2,929 | 35, 21 | 7,170 | 33 |
| 24 | 14,012,234 | 5,824,860 | 12,092,754 | 31,841,829 | 2,957 / 2,957 | 35, 21 | 7,170 | 33 |
| 32 | 14,012,234 | 5,824,860 | 12,092,754 | 31,841,829 | 2,957 / 2,957 | 35, 21 | 7,170 | 33 |
| budget | 14,012,234 | 5,824,860 | 12,092,754 | 31,841,829 | 2,957 / 2,957 | 35, 21 | 7,170 | 33 |

DUEL and the loader spill nothing at any cap. From 12 up the rows are within 0.05 % of each other
with the same spills: few functions have more than 12 values live at once, and at an entry depth
of 31 the budget itself stops near 24. 8 is 1.3 % slower on the REPL, which is still within the
±1.5 % rule. **12 is the default** for its fewer spills (2,933 against 8's 3,093; ruling R14).

**The entry depth.** Measured as the old path's `VALUE_ENTRY_DEPTH` was, step 4's boot gives 31
(32 on return less the result). Step 4b's own boot gives 26, so a sweep at cap 12 decided:

| `VALUE_SSA_ENTRY_DEPTH` | Loader boot | DUEL | Console boot | REPL clocks | REPL spills |
| --- | ---: | ---: | ---: | ---: | ---: |
| 26 | 13,965,704 | 5,816,478 | 12,043,786 | 32,691,122 | 9,148 |
| **31** | 14,011,812 | 5,822,971 | 12,092,754 | 31,838,703 | 2,933 |
| 36 | 14,005,324 | 5,808,816 | 12,099,358 | 33,933,231 | 386 |
| 41 | 14,226,557 | 5,951,286 | 12,326,171 | 35,942,754 | 91 |
| 48 | 14,272,905 | 5,889,655 | 12,390,515 | 36,952,859 | 90 |

Higher values charge more calls, so fewer spills but more frame traffic; 31 is best overall (26
gains 0.3 % on the loader and console and loses 2.7 % on the REPL). `VALUE_CALLEE_DEPTH` 23 is the
median `stack_need` of the 6,953 function lowerings of a `AEVUMCC_SSA=1` build (p10 5, p90 34).

**Loop-head alignment**, measured at entry depth 26 with and without the pads: loader −1.4 %, DUEL
−0.8 %, console −1.3 %, REPL −1.8 %. Its size cost is 0.14 to 0.24 % of `.text` (kernel.o +236
bytes, LISP.o +262, DUEL +158, ROBOLISP +422). One effect to watch: without the pads the longest
masked span was 8,250, 45 clocks under the bound, from layout alone. The old path should get the
same alignment (it has the same fetch unit), but that is a change to its code and was not made
here; it needs its own A/B.

**`.text`** (bytes, off / step 4 / 4b): kernel.o 88,894 / 100,922 / 99,384; LISP.o 126,400 /
155,210 / 152,168; DUEL 100,724 / 113,994 / 112,190; ROBOLISP 229,382 / 272,152 / 267,282.

**Boot hotspots** (main's sampling profiler, 2,000 samples over 120 vblanks from power-on, % of
active clocks): `count_free` off 15.0 / step 4 14.0 / 4b 14.1, `strcmp` 3.3 / 3.1 / 3.7, `walk` 3.4
/ 3.1 / 3.3, `disk_read_words` 3.3 / 2.9 / 3.0, `find_symbol` 2.3 / 2.9 / 2.6. The boot window is
half `WAITIRQ`; the differences are within the sampler's resolution (one sample is 0.1 % of
active), so the gains above are spread thin rather than in one function. The REPL's runtime is a
program, which the profiler reports by address only.

**Still slower than off** on every bench. While opening was first written, a bug sent functions
whose first stretch stored under a temporary back to the old path; that build was faster on the
loader (13,922,138 at cap 8) than the fixed one, so for some functions the old path's code still
beats step 4's. Finding which is the next measurement.

### aevumcc phase 2, step 4b, fix round 1

Four changes after review, then the benches again (same method). **ld starts each object's
`.text` at a word**, after a short `NOP` when the text before it ends at an odd half-word, as
[elf-v1](../../spec/abi/elf-v1.md#merged-objects) already said; before, it joined texts on
half-words, so a loop head aligned within its object lost it in a link (libc's own loops after
any odd-length input). The entry's **region** (the blocks after it that have one predecessor and
no parameter) opens slots as it goes, so an early return drops only what is open; at the exit
copy into a loop, each slot is opened with the loop parameter that lives there; and the slots are
numbered in the order their first values are made (`ssa_alloc_order.c`), so the entry's values open
their own. `--ssa-report` counts step 4's fallbacks; there were three (`strchr`, `strrchr`,
`print_conversion`: an opening the exit copy cut short), now none in the shape and program tests.

| Bench | Off (new ld) | Step 4 | 4b | 4b fix 1 | Fix 1 vs off | Fix 1 vs step 4 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `bench-loader`: boot to the first check | 12,764,958 | 14,281,553 | 14,011,812 | 13,914,287 | +9.0 % | −2.6 % |
| DUEL `elf_parse` | 5,531,833 | 5,853,562 | 5,822,971 | 5,834,549 | +5.5 % | −0.3 % |
| `bench-console`: boot to the first phase | 11,222,299 | 12,316,579 | 12,092,754 | 12,003,353 | +7.0 % | −2.5 % |
| Lisp REPL form, clocks | 30,857,990 | 32,408,964 | 31,838,703 | 31,467,441 | +2.0 % | −2.9 % |

Off with the new ld gains 2.5 % on DUEL (5,675,453 → 5,531,833) and 0.8 % on the REPL from the
word-aligned object starts alone. Fix 1's spills and fills: boot 34 / 0, REPL 2,651 / 2,652,
console 31 / 0, DUEL 0, loader boot 15 / 0. Longest interrupts-off span **6,220** (`input FIFO
full, 32 events`); trap data stack peak 33 words.

**`VALUE_CALLEE_DEPTH`**, swept at cap 12 and entry depth 31:

| Value | Loader boot | DUEL | Console boot | REPL clocks | REPL spills | Masked max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 16 | 13,890,156 | 5,780,094 | 11,976,502 | 31,899,990 | 7,714 | 6,220 |
| **23** | 13,914,287 | 5,834,549 | 12,003,353 | 31,467,441 | 2,651 | 6,220 |
| 32 | 14,115,199 | 5,923,281 | 12,220,010 | 37,255,758 | 93 | 8,734 |

16 gains 0.2 to 0.9 % outside the REPL and loses 1.4 % on it, with three times its spills; 32
sends so much to the frame that the REPL loses 18 % and the longest masked span passes the 8,295
bound. 23 stays.

**Loop-head alignment** again, now that it survives links: loader −1.5 %, console −1.5 %, REPL
−0.3 %, DUEL +0.3 % (within noise), at 0.16 to 0.25 % of `.text` (kernel.o +240 bytes, LISP.o
+302, DUEL +164, ROBOLISP +468). `.text` of 4b fix 1: kernel.o 98,204, LISP.o 150,948, DUEL
110,992, ROBOLISP 264,860 (off 88,978 / 126,400 / 100,778 / 229,434).

The register-cap sweep above was taken before these fixes; the cap choice rests on it (ruling
R14: every cap matched within ±1.5 %, and 12 had fewer spills than 8).

## 2026-12-01: aevumcc phase 2, SSA against the normal path, a study (branch codegen-ssa)

[The study](ssa-study-2026-12-01.md) ran exact profiles of ef525b4 on both paths: per opcode, per
half-word alignment, per address and per function. `make test` exits 0 on both. Guest clocks are
exact and reproduce to the clock.

| Workload | Normal | SSA | SSA vs normal | Instructions |
| --- | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 12,766,581 | 13,915,890 | +9.0 % | +19.7 % |
| DUEL `elf_parse` | 5,540,946 | 5,841,872 | +5.4 % | +5.7 % |
| Lisp REPL form | 31,179,987 | 31,669,988 | +1.6 % | +2.8 % |
| Guest CC compiling `hello.c` | 66,749,989 | 68,929,207 | +3.3 % | +8.6 % |
| Console bench rows | | | geomean +1.1 % | |

Measured excess clocks over the four fixed-end workloads:

- a value `PUT` to its slot and `PICK`ed straight back: +2.52 M;
- loading bigger code: about +1.4 M;
- frame words from call-aware placement: +0.96 M, against 13 K clocks of spill stalls saved;
- edge copies: +0.91 M;
- `LIT 1; XOR` before `JZ`: +0.53 M;
- odd `LIT.long`s: +0.42 M (3 clocks against 1);
- closing `DROP`s: +0.32 M.

GVN, SCCP, frameless leaves and region opening gain about 3.7 M. Masked spans are 6,220 against
6,426 (bound 8,295), and the trap data peak is 33 on both. `seq_tick` and `tick` are 8 to 9 %
slower on SSA. A per-instruction cost model with fetch alignment fits within 0.5 % on three
workloads. The study ranks the fixes, all compiler-only.

## 2026-12-01: aevumcc phase 2, task R1: operand order and compares (branch codegen-ssa)

The SSA review's items 1a and 2, measured with the study's exact profiles (`vmprof3`) on the same
four fixed-end workloads. Base is e7d0bf2 (task R0); "normal" is the final tree built with
`AEVUMCC_SSA=0`. Guest clocks are exact, so the builds and runs shared the host.

| Workload | Base SSA | 1a | 1a + 2 | Normal | Final vs normal |
| --- | ---: | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 13,915,890 | 13,550,765 | 13,305,616 | 12,766,581 | +4.2 % |
| DUEL `elf_parse` | 5,841,872 | 5,552,702 | 5,556,388 | 5,540,946 | +0.3 % |
| Lisp REPL form | 31,669,987 | 31,639,989 | 30,929,986 | 31,179,984 | −0.8 % |
| Guest CC compiling `hello.c` | 69,006,544 | 68,199,813 | 67,783,768 | 66,874,199 | +1.4 % |
| Total | 120,434,293 | 118,943,269 | 117,575,758 | 116,361,710 | +1.0 % |

- **1a, operand order** (−1.49 M): a leaf operand pushed after a computed second operand instead
  of the computed one going to a slot. The inversion patterns (`PUT; PICK leaf; PICK`,
  `PUT; LIT; PICK`, `PUT; LDL; PICK`) fall from 2.63 M to 0.41 M clocks. What remains is mostly a
  multi-use value used at once.
- **2, the function's peephole before the lift** (−1.37 M): `LIT 1; XOR; JZ` falls from 0.23 M to
  0.15 M (what remains tests a computed value, not a pure push). The pass keeps symbol addends
  apart: joining them first cost DUEL's `elf_parse` 0.13 M in extra relocations.
- The review expected 1.8 M and 0.5 M. Static `.text` of the SSA build falls 2.6 to 3.8 % (kernel
  98,204 to 94,440 bytes, `LISP.o` 153,680 to 149,636). REPL buffer spills are 2,377 entries
  (base 2,722, normal 4,774).

## 2026-12-01: aevumcc phase 2, task R2: repricing the call charge (branch codegen-ssa)

The SSA review's item 3, measured as R1 was: the four fixed-end workloads with exact profiles
(`vmprof3`), plus the console bench, the study's console run (`kernel-console-bench.c32n` from
phase 1 to its halt), buffer spills from `vmprof2` and the longest interrupts-off span from the
console bench's "masked max" column. Base is 9f853f3 (R1). "Normal" is the same tree built with
`AEVUMCC_SSA=0`. Guest clocks are exact.

What changed (`ssa_alloc_calls.c`, `ssa_cost.c`, `ssa_alloc.c`, `ssa_sched.c`):

- **Call charge.** A call whose own words and the caller's pass 64 entries pushes the caller's
  words out at every call, so a word held across it is charged a spill and a fill (6 clocks) at
  the call's weight, as before. A call that passes 64 only above the callers' expected
  `VALUE_SSA_ENTRY_DEPTH` words is charged `SSA_CALL_SPILL_EIGHTHS` eighths of that. The buffer
  slides with the stack, so in shallow code the window slides once and the later calls of a loop
  are free, but in deep recursion it slides at every call. 8 eighths matches the old charge.
- **The frame's fixed cost.** While a function has no frame, a value sent to it also pays ENTER and
  LEAVE (13 + 9 clocks at the entry's weight). An exact tie goes to the frame, whose memory traffic
  the code states, not to the implicit spills.
- **Addresses remade.** A `LEAL` value that would go to the frame is written again at each use
  (2 clocks) instead of an `STL` and 4-clock `LDL`s. Constants (`LIT`, `LIT.long`) were already
  remade. `slot + constant` is not remade (see below).

Sweep of the share. "Active" is console-run clocks less `WAITIRQ`. Spills are entries spilled and
filled. "Frame ops" is the dynamic `LDL` + `STL` count over the four workloads.

| Tree | Boot | DUEL | REPL | CC | Total | Console run active | Spills REPL | Spills boot / console | Frame ops | Masked max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Base (R1) | 13,305,616 | 5,556,388 | 30,929,986 | 67,779,986 | 117,571,976 | 945,514,853 | 2,371 | 46 / 164 | 713,932 | 6,276 |
| Share 8 | 13,301,908 | 5,555,418 | 30,539,989 | 67,815,503 | 117,212,818 | 945,238,745 | 3,736 | 46 / 167 | 671,657 | 6,276 |
| Share 4 | 13,290,181 | 5,516,539 | 31,749,989 | 67,638,353 | 118,195,062 | 943,937,255 | 7,207 | 46 / 192 | 533,148 | 6,276 |
| Share 2 | 13,291,003 | 5,523,718 | 31,579,989 | 67,646,631 | 118,041,341 | 942,943,696 | 7,684 | 46 / 194 | 527,475 | 6,276 |
| Share 1 | 13,292,511 | 5,524,799 | 31,449,813 | 67,639,989 | 117,907,112 | 938,542,534 | 7,682 | 46 / 199 | 505,959 | 6,276 |
| Share 0 | 13,294,189 | 5,524,525 | 31,449,981 | 67,639,987 | 117,908,682 | 937,846,131 | 7,669 | 47 / 184 | 505,774 | 6,360 |
| Normal | 12,766,581 | 5,540,946 | 31,179,984 | 66,926,173 | 116,413,684 | 926,250,285 | 4,784 | 49 / 202 | 488,374 | 6,426 |

- **Share 8 against base** (the frame's fixed cost, the tie rule and the LEAL remake, since the call
  charge at 8 equals the old one): the four workloads fall 0.36 M (−0.31 %), from +1.0 % over
  normal to +0.68 %. In the REPL, `lisp_cons`, `lisp_push_eval`, `setq_prepare` and
  `apply_function` lose their frames (−0.26 M together). REPL spills rise 58 %, from 2,371 to
  3,736 entries, because frameless functions keep more values on the stack.
- **The smaller shares against share 8:** boot is −8 to −12 K, DUEL −31 to −39 K and CC −0.17 to −0.18 M.
  The console run's active clocks fall 1.3 to 7.4 M (−6.7 M at share 1), from the frame traffic of
  `save_copy` and `next_tick`. But the REPL is +0.9 to +1.2 M, so the four workloads are +0.69 to
  +0.98 M, and REPL spills roughly double (7,207 to 7,684 entries). The spills' own clocks are
  about 30 K. The Lisp collector does 10 to 14 % more work (`shade_region`, `lisp_bitmap_has`,
  `mark_step` and `lisp_gc_slice` calls). The REPL's depth at entry is 62, not 31, so its
  recursion slides the window at every call.
- **All these four-workload differences are inside the ±1.5 % matching band.** Keeping share 8 in
  this round was a preference, not a measured best: it had the fewest spills among the swept
  shares, which suits the owner's determinism preference. It does not have fewer spills than
  base.
- **Split share, unknown callees at 8 and known at 0, 1 or 4, against share 8:** the four workloads
  are +0.76 to +1.04 M. The REPL's loss remains, so the loss comes from known callees too. This
  split was dropped; fix round 1 below tries the opposite split.
- **Review expectation.** The review expected 0.8 to 0.9 M on the four workloads and about 28 M on
  the console run. Share 8 gives 0.36 M and 0.28 M against base.
- **Longest interrupts-off span:** at most 6,366 in the SSA trees and 6,426 on the normal path, all
  under the bound of 8,295. Console bench rows move by less than 0.15 % (first phase 11,472,444 to
  11,468,082 at share 8).
- **Not done: `slot + constant` remade.** An instrumented build of `kernel.o`, `LISP.o`, DUEL and
  the console bench at share 1 left 137 values in the frame. 52 are `ADD(x, constant)`, with `x` a
  slot in 36 of them, mostly LICM hoists at weight 8. Remaking them needs `x` live at every use,
  which liveness and interference would have to know before the homes are chosen. The win is 1
  clock a use plus one `STL`. The review's LICM profit test (item 9) would stop the hoist instead.

### aevumcc phase 2, task R2, fix round 1: known callees, self-recursion, unknown share

At share 8 the call charge equals the old one, so this round tries the review's own model. A call
is charged in full when its words with the function's pass 64. It is also charged in full when the
callee's recorded `stack_need` plus the function's words pass 64 above the callers' expected
words, and for a call of the function to itself (`SsaFunc.self`, the function's own symbol). The
self check does not go through `sym_pos`, because the function's label lies before `ENTER`. Unknown
callees (a CALLI, or a callee not yet lowered) are charged a share. "Model 1" sweeps a variant that
charges known callees only when their need plus the function's words alone pass 64. "Kept" is the
first round's share 8, rebuilt with this round's compiler sources. Its CC row differs from the
table above because the guest CC is itself built from those sources.

| Tree | Boot | DUEL | REPL | CC | Total | Console run active | Spills REPL | Spills boot / console | Frame ops | Masked max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Kept (share 8) | 13,301,908 | 5,555,418 | 30,539,989 | 67,824,071 | 117,221,386 | 945,238,745 | 3,736 | 46 / 167 | 671,700 | 6,276 |
| Unknown 0 | 13,302,781 | 5,554,510 | 30,479,996 | 67,809,986 | 117,147,273 | 937,999,657 | 3,698 | 46 / 208 | 666,618 | 6,360 |
| **Unknown 1 (kept)** | 13,300,478 | 5,554,999 | 30,479,990 | 67,809,988 | 117,145,455 | 939,475,449 | 3,697 | 46 / 182 | 667,002 | 6,276 |
| Unknown 2 | 13,298,963 | 5,554,608 | 30,479,996 | 67,809,988 | 117,143,555 | 941,238,954 | 3,710 | 46 / 189 | 667,988 | 6,276 |
| Model 1, unknown 0 | 13,293,693 | 5,524,532 | 31,449,989 | 67,655,505 | 117,923,719 | 937,796,200 | 7,656 | 47 / 180 | 506,000 | 6,366 |
| Model 1, unknown 1 | 13,291,769 | 5,525,721 | 31,449,990 | 67,655,934 | 117,923,414 | 938,468,623 | 7,654 | 47 / 201 | 506,159 | 6,276 |
| Model 1, unknown 2 | 13,290,501 | 5,524,355 | 31,449,989 | 67,656,575 | 117,921,420 | 942,513,404 | 7,660 | 47 / 198 | 506,765 | 6,276 |
| Normal | 12,766,581 | 5,540,946 | 31,179,984 | 66,926,173 | 116,413,684 | 926,250,285 | 4,784 | 49 / 202 | 488,374 | 6,426 |

- **Kept: known callees and self-recursion in full, unknown callees at 1/8**
  (`SSA_CALL_SPILL_EIGHTHS` 1).
  - **Against share 8:** the four workloads are −76 K (−0.07 %) and the console run's active clocks
    −5.8 M (−0.6 %; `save_copy`'s callee is not known when it is lowered). REPL spills are 3,697
    against 3,736 and console spills 182 against 167.
  - **Against base:** the four workloads are −0.43 M (−0.36 %), now +0.63 % over normal. REPL
    spills are 56 % higher than base (2,371 to 3,697) but below the normal path's 4,784.
- **Unknown shares 0, 1 and 2** are within 4 K of each other on the four workloads, which is noise.
  Share 1 has the fewest REPL spills (3,697) and fewer console spills than 2 (182 against 189).
  Share 0 has 208 console spills and a longer span (6,360).
- **Model 1** charges a known callee only when its words alone overflow. It loses the REPL again
  (+0.70 M on the four workloads against share 8, the REPL +0.91 M, with 7.7 K spills): the REPL's known callees pass 64 only above the callers'
  words, and the window slides there at every call. Model 1 is rejected.
- **Review expectation.** The four-workload differences against share 8 are inside the ±1.5 %
  matching band. The review expected 0.8 to 0.9 M on the four workloads and 28 M on the console
  run. Against base the savings are 426,521 and 6,039,404 clocks. Against share 8 they are
  75,931 and 5,763,296.
- **Longest interrupts-off span:** 6,276 in the kept tree. The SSA trees reach at most 6,366 and
  normal 6,426, all under the bound of 8,295.
- **Console bench rows** are within 0.1 %, except `hold save` and `GraphicsResume`, whose rows are
  bounded by sleeps and step by a tick (hold save 1 page: 5,275,305 to 5,435,311).

## 2026-12-01: aevumcc phase 2, task R3: tree-order emission (branch codegen-ssa)

The SSA review's item 1b, measured as R1 and R2 were: the four fixed-end workloads with exact
profiles (`vmprof3`), the study's console run, buffer spills from `vmprof2` and the console
bench's longest interrupts-off span. Base is 2a96ad9 (R2, fix round 1). "Normal" is that tree
built with `AEVUMCC_SSA=0`. Guest clocks are exact. The CC row's guest compiler is built from
each tree's own sources.

What changed (`ssa_settle.c`, new, and `ssa_sched.c`, read by the dry run, the interference walk,
the opening scan, the emitter and the call depth):

- **Leaves pushed early.** A leaf (a constant, a value with a slot, frame word or remade address,
  or no value) that comes before a temporary in an operation's operands is pushed where that
  temporary's tree starts, as the tree walker wrote it. The operation then takes every operand up
  to its last temporary in place, so `store(0, f + 116)` is `LIT 0; PICK f; LIT 116; ADD; STORE`
  again. This covers three-word calls and stores, nested non-commutative operations and leaves
  between two temporaries, which R1's two-operand reversal did not.
- **What may move.** Only the leaf's push moves, never an operation, so calls, loads, stores and
  device accesses keep their order. A leaf made inside the temporary's tree is not moved; the
  operation falls back to R1's reversal and `SWAP`, or to a slot. A commutative operation or a
  signed compare still takes R1's reversal, which holds no word longer.
- **The leaf is read where it is pushed.** Its live range ends there, so its slot can be reused
  inside the tree. The words pushed early count in the dry run's temporaries, the reach of every
  access and the stacked depth at a call.

| Workload | Base SSA | Tree order | Change | Normal | Tree order vs normal |
| --- | ---: | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 13,300,478 | 13,093,201 | −1.56 % | 12,766,581 | +2.6 % |
| DUEL `elf_parse` | 5,554,999 | 5,474,976 | −1.44 % | 5,540,946 | −1.2 % |
| Lisp REPL form | 30,479,990 | 30,399,987 | −0.26 % | 31,179,984 | −2.5 % |
| Guest CC compiling `hello.c` | 67,809,988 | 67,099,987 | −1.05 % | 66,926,173 | +0.3 % |
| Total | 117,145,455 | 116,068,151 | −0.92 % | 116,413,684 | −0.30 % |

- **−1.08 M on the four workloads.** The review expected about 0.8 M beyond item 1a. The SSA path
  is now 0.30 % faster than the normal path on them, from +0.63 %.
- **Patterns** (the review's classifier, four workloads): `PUT n; PICK other` falls from 1.14 M
  to 0.86 M clocks, slot-leaf inversions from 392 K to 362 K, constant-leaf ones from 9 K to 7 K.
  What remains of the slot-leaf form is a value with more than one use, used at once (item 7).
  Executed alignment `NOP`s rise from 0.35 M to 0.71 M clocks as the loop heads move (item 9), so
  the scheduling gain itself is about 1.4 M.
- **Console run:** active clocks 939,475,449 to 934,541,455 (−4.9 M, −0.5 %); normal is
  926,250,285. Console bench first phase 11,466,330 to 11,270,931.
- **Spills.** A leaf pushed early sits under the calls inside its tree, so the stack is deeper
  there. REPL buffer spills rise from 3,697 to 4,418 entries (normal 4,784). The 60 M-clock
  console bench window rises from 182 to 223 (21 above normal's 202). Boot falls from 46 to 39. At 6 clocks each the REPL's are about 4 K clocks.
- **Longest interrupts-off span:** 6,336 (base 6,276, normal 6,426), under the bound of 8,295.
- **Static `.text`.** Each object is SSA bytes against the normal path's; "cut" is the share of
  the SSA path's extra text that tree order removes. The review expected 17 to 35 %.

| Object | Normal | Base SSA | Tree order | Cut of the extra text |
| --- | ---: | ---: | ---: | ---: |
| kernel | 88,978 | 94,412 | 92,404 | 37 % |
| `LISP.o` | 128,462 | 149,304 | 139,352 | 48 % |
| libgfx | 45,246 | 48,214 | 47,166 | 35 % |
| replay | 16,026 | 17,214 | 16,886 | 28 % |
| All 35 system objects | 522,888 | 585,824 | 559,644 | 42 % |

## 2026-12-01: aevumcc phase 2, task R4: sink increments, coalesce before colouring (branch codegen-ssa)

The SSA review's item 4, measured as R1 to R3 were: the four fixed-end workloads with exact
profiles (`vmprof3`), the study's console run, buffer spills from `vmprof2` and the console
bench's longest interrupts-off span. Base is 2197aab (R3). "Normal" is R2's tree built with
`AEVUMCC_SSA=0`. Guest clocks are exact.

What changed:

- **Sinking** (`ssa_sink.c`, new, run just before step 4's liveness). A pure operation whose value
  is passed to a block parameter moves to just after the last operation of its block that reads
  that parameter. The tree walker writes `p++` as `p + 4` before the access that reads `p`, so the
  new value used to be made while the old one was live; the two interfered and the back edge
  copied one into the other. Only arithmetic that `ssa_fold` folds moves (no division), with no
  memory state, operands that are constants, parameters or values of other blocks, within its
  block, and past no call, fresh or device access, `ENTER`, `LEAVE`, branch or use of itself.
- **Coalescing** (`ssa_coalesce.c`, new). Before colouring, each parameter and the values passed
  to it join one group when no member of either interferes with any member of the other, the
  copies of the heaviest blocks first; two arguments never share a group. Colouring
  (`ssa_color.c`, moved out of `ssa_alloc.c`) colours a group as one, the groups of the arguments
  first, so an argument passed into a loop keeps the loop parameter at its own position.

| Workload | Base SSA | R4 | Change | Normal | R4 vs normal |
| --- | ---: | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 13,093,201 | 12,543,027 | −4.20 % | 12,766,581 | −1.8 % |
| DUEL `elf_parse` | 5,474,976 | 5,460,825 | −0.26 % | 5,540,946 | −1.4 % |
| Lisp REPL form | 30,399,987 | 30,159,312 | −0.79 % | 31,179,984 | −3.3 % |
| Guest CC compiling `hello.c` | 67,099,987 | 66,924,688 | −0.26 % | 66,926,173 | −0.0 % |
| Total | 116,068,151 | 115,087,852 | −0.84 % | 116,413,684 | −1.14 % |

- **−0.98 M on the four workloads** against the review's expected 0.6 M. The SSA path is now
  1.14 % faster than the normal path on them (was 0.30 %). Boot, which the review traced to the
  copies in `memcpy` and `memset`, is now faster than the normal path.
- **Attribution** (the same tree with one half turned off): sinking alone −707 K, coalescing alone
  −27 K, both −980 K. Coalescing mostly pays once sinking has removed the interference.
- **Edge copies** (dynamic clocks of the executed shuffles just before a `JMP`, the study's
  definition, with the boot stage's image restored over its RAM dump): 1,631 K to 973 K (normal
  751 K); the `PICK`/`PUT` pairs just before a `JZ` 80 K to 59 K (normal 119 K). What is left
  before a `JMP` is almost all the loop value's own `PUT`, not a copy.
- **Console run:** active clocks 934,541,455 to 931,431,909 (−3.1 M); normal is 926,250,285.
  Console bench first phase 11,270,931 to 10,984,389.
- **Spills** (buffer entries spilled; base → R4, normal in brackets). Two windows bear the
  console's name: the study's console run (`vmprof3`, 1.06 G clocks) and the console bench window
  (`vmprof2`, its first 60 M clocks).
  - REPL form: 4,418 → 4,313 (normal 4,784).
  - Study console run: 45,169 → 42,865 (normal 41,364).
  - Console bench window: 223 → 278 (normal 202). Sinking alone gives 254, coalescing alone 262,
    and the pass that colours argument groups first adds 12 (v1 266).
  - Boot window (`vmprof2`, first 16 M clocks): 39 → 39 (normal 49).
  - Guest CC: 550 → 593 (normal 583); sinking alone 545, coalescing alone 543.
  - **The console bench window and the guest CC now spill more than the normal path.** The
    functions behind the rise are not traced: `vmprof2` counts spills but does not attribute them
    to a PC. In clocks the rise is small (a few hundred in the console window).
- **Longest interrupts-off span:** 6,239 (base 6,336, normal 6,426), under the bound of 8,295.
- **Static `.text`:** all 35 system objects 559,644 to 557,388 bytes (normal 522,888); kernel
  92,404 to 91,872, `LISP.o` 139,352 to 138,912, libgfx 47,166 to 47,018, replay 16,886 to 16,842.
  The loops are short, so the bytes saved are few.

## 2026-12-01: aevumcc phase 2, task R5: long literals and half-word order (branch codegen-ssa)

The SSA review's item 5 (Cause 6), with the `NOP` placement of item 9, measured as R1 to R4 were.
Base is 3a38f07 (R4). "Normal" is this task's sources built with `AEVUMCC_SSA=0`, so that the
guest CC, which is the compiler itself, carries the same source on both paths; R4's normal column
(R2's sources) is given where it matters. Guest clocks are exact.

**What a `LIT.long` costs** (new rows of `make bench-xch`, `tools/xchbench/op.odin`, 64 runs
between two `NOP`s against none):

| Row | Clocks |
| --- | ---: |
| `LIT.long` + `DROP`, odd half-word / even | 5.00 / 5.00 |
| `LIT.long` + 5 short operations, even / odd | 9.00 / 9.00 |
| `LIT` short + 5 short operations | 6.00 |
| `PICK 1` + 5 short operations | 6.00 |
| `LIT.long` + `DROP`, `LDL`, `STL`, even / odd | 12.03 / 13.02 |
| `LIT` short + `DROP`, `LDL`, `STL` | 11.00 |

A `LIT.long` is 4 clocks at either half-word where the fetch sets the pace, and 2 even or 3 odd
where a slower instruction lets the fetch fill its queue; a short `LIT` or a `PICK` is 1. The
study's 1.03 even and 3.04 odd are per-instruction attributions: an even `LIT.long` leaves part of
its wait to the next instruction. The real difference between the half-words is about 1 clock, not
2, so the review's 0.42 M for Cause 6 was about twice what alignment alone can recover.
`ssa_cost_lit_long` is now 3 (was 4, measured on one alignment in a fetch-bound run).

What changed:

- **Held literals** (`ssa_hold.c`, new, just before sinking). Each loop that reads a literal
  needing a `LIT.long` gets one copy of it, made at the end of the loop's preheader and marked
  held; the uses in the loop's own blocks read the copy. Inner loops first. A held literal is an
  ordinary value: `ssa_cost_choose` keeps it in a slot when a `PICK` per weighted use pays for the
  `LIT.long` and `PUT` that make it and the slot's opening and closing, and otherwise writes it
  again at each use (`SSA_HOME_REMAKE`), as before.
- **Half-word order** (`image_parity.c`, new, in `image_layout`, both paths). Every instruction is
  2 or 6 bytes, so each one's half-word is known before layout. A `LIT.long` at an odd half-word
  whose next instruction is `ADD`, `AND`, `OR`, `XOR`, `MUL`, `EQ`, `LT` or `GT` moves before the
  code that makes the other operand when that code starts at an even half-word and the move puts
  more 6-byte instructions on even half-words than it takes off; `LT` and `GT` swap. The code it
  passes has no label, control, call or written assembly, and each depth in it that reaches below
  it grows by one (`DUP` to `OVER`, `OVER` to `PICK 2`), never past 62. Nothing changes size.
- **Pad placement** (item 9). A loop head's pad `NOP` goes just after the nearest earlier `JMP`,
  `JMPI`, `RET`, `IRET` or `HALT` within 64 instructions, where no path runs it, instead of on the
  fall-through into the loop. Its size comes from the parity of the instructions between.

Trees: **o** half-word order only; **a** order and pad placement; **R5** all three (this commit);
**d** R5 with no held literal live across a call (not kept).

| Workload | Base (R4) | o | a | R5 | Normal | R5 vs normal |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 12,543,027 | 12,530,107 | 12,529,652 | 12,312,423 | 12,753,122 | −3.5 % |
| DUEL `elf_parse` | 5,460,825 | 5,450,204 | 5,450,020 | 5,228,879 | 5,528,386 | −5.4 % |
| Lisp REPL form | 30,159,312 | 30,039,989 | 30,039,980 | 31,298,267 | 31,139,985 | +0.5 % |
| Guest CC compiling `hello.c` | 66,924,688 | 67,109,985 | 66,879,989 | 66,229,985 | 67,538,849 | −1.9 % |
| Total | 115,087,852 | 115,130,285 | 114,899,641 | 115,069,554 | 116,960,342 | −1.6 % |

- **Held literals: −1.1 M on boot, DUEL and the guest CC** (a to R5: −217 K, −221 K, −650 K).
  Executed `LIT.long`s at odd half-words fall from 401,685 (base) to 133,886; all `LIT.long`s
  from 861 K to 493 K.
- **The REPL's +1.26 M is a layout effect, not code.** The boot stage of `kernel.c32n`
  (`boot/stage.c`, `kernel/reloc.c` and `elf_text.c`, compiled around the kernel object) grows by
  44 bytes with held literals. With the *same* kernel object and the same system image, the stage
  built without held literals gives 29,499,986 for the REPL form and the stage built with them
  31,289,990: 1.79 M from 44 bytes of the boot loader. The extra clocks are Lisp collector work
  (`lisp_gc_shade`, `lisp_bitmap_has`, `shade_region`: +650 K dispatches, +1.17 M clocks); the
  kernel's own clocks in the window change by 17 K, and LISP.o built with or without held literals
  changes the form by 11 K. Growing the kernel by 772 bytes of data does nothing. So every REPL
  figure in this log carries a layout sensitivity of about ±6 % whose sign for a given build is
  unknown; a REPL difference smaller than that says nothing about the code. Not chased further.
- **Half-word order: neutral on the four workloads** (o: boot −13 K, DUEL −11 K, REPL −119 K, CC
  +185 K, of which the guest CC's own larger binary is part: its load in the kernel grows with the
  compiler's source). Odd `LIT.long`s 401,685 → 196,137 on the SSA path and 268,643 → 188,812 on the
  normal path. With pad placement (a) the guest CC is −230 K against o.
- **Pad placement:** executed `NOP`s 555,721 → 365,601 (clocks 911 K → 716 K). Alone (an earlier,
  otherwise equal tree) it was +22 K on the four workloads: the instructions between the new pad
  and the head change half-word, which gives back most of the `NOP`s' clocks.
- **Guest CC split** (kernel loader / compiler's own work): base 21.18 M / 45.74 M, a 21.41 M /
  45.47 M, R5 20.96 M / 45.26 M, normal 21.06 M / 46.48 M.
- **Console run** (the study's, 1.06 G clocks): active clocks 931,431,909 → 932,010,934 (normal
  925,233,885), but that figure includes `spinning_borrower`, which only waits (51.5 M base,
  54.2 M o). Without it: base 879,906,796, o 879,669,338, a 879,618,627, R5 879,185,571 (−721 K);
  normal 872,863,378 (R4's normal 872,892,154). Console bench first phase 10,984,389 →
  10,732,963.
- **Spills** (buffer entries spilled; base → R5, normal in brackets):
  - REPL form: 4,313 → 4,781 (4,759); a 4,280. Whether the REPL rise comes with the layout effect
    above is not measured.
  - Study console run: 42,865 → 45,740 (41,437); a 42,749.
  - Console bench window (`vmprof2`, first 60 M clocks): 278 → 342 (203); a 289.
  - Boot window: 39 → 48 (49).
  - Guest CC: 593 → 780 (584); a 539.
  - **Held literals raise spills everywhere the stack is deep.** Keeping no held literal across a
    call (tree d) gives the same four-workload clocks and spills of 4,787, 45,864, 313, 47 and 763,
    so the rise is mostly not under calls. That it comes from loops already near the buffer's 64
    entries is a guess, not measured: `vmprof2` does not attribute spills to a PC. Fix round 1
    below limits the held literals.
- **Longest interrupts-off span:** 6,408 (base 6,239, normal 6,189), under the bound of 8,295.
- **Static `.text`:** 35 system objects 557,388 → 560,196 bytes (+0.5 %; normal 522,888). Order
  and pads change no size; held literals add the preheader `LIT.long` and `PUT` and the slot's
  `DROP`s for 4 bytes saved per use.

### Task R5, fix round 1: held literals dropped

Ruling R20: held literals must not raise any window's spills above the normal path. A sweep of
limits on them (minimum uses of the literal in the loop, a cap of literals per loop, the most read
first, and a depth guard that writes a held literal again where the callers' expected words, the
function's own and the slot would pass a total) found none that keeps the clock gain without raising
spills. Spills are buffer entries in five windows: the REPL form, the study console run (`vmprof3`,
1.06 G clocks), the console bench window (`vmprof2`, first 60 M), the boot window and the guest CC.

| Tree | Min uses / cap / depth | Four workloads | REPL | Console run | Console window | Boot | CC |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| No held literals (a) | — | 114,899,641 | 4,280 | 42,749 | 289 | 39 | 539 |
| R5 as committed | 1 / none / none | 115,069,554 | 4,781 | 45,740 | 342 | 48 | 780 |
| h1 | 2 / none / none | 115,288,638 | 4,810 | 43,421 | 319 | 40 | 557 |
| h2 | 1 / none / 48 | 115,095,312 | 4,778 | 45,532 | 317 | 48 | 776 |
| h3 | 2 / 2 / 48 | 113,388,963 | 4,009 | 43,475 | 325 | 40 | 562 |
| h4 | 2 / 1 / 40 | 114,898,565 | 4,271 | 43,437 | 284 | 40 | 584 |
| h5 | 3 / 1 / 32 | 114,929,651 | 4,280 | 42,749 | 289 | 39 | 577 |
| h6 | 2 / 2 / 40 | 114,898,727 | 4,260 | — | 295 | 40 | 612 |
| h7 | 2 / none / 44 | 114,725,075 | 4,195 | — | 294 | 40 | 552 |
| h8 | 3 / 2 / 48 | 113,405,132 | 4,017 | — | 318 | 39 | 572 |
| h9 | 2 / 2 / 36 | 114,902,524 | 4,266 | — | 287 | 39 | 591 |
| Normal | — | 116,851,214 | 4,766 | 41,437 | 203 | 49 | 577 |

(— : the console run was not taken for that tree.) A minimum of two uses fixes the guest CC (the
review's rare-arm case), but the gain on boot, DUEL and the guest CC (about −0.2 M, −0.2 M and
−0.47 M against a) appears only with a depth limit of 48 or more, and every such tree puts the
console window at 317 to 325 and the console run near 43.4 K, above tree a. With a limit of 44 or
less the gain is gone. The REPL column moves with the layout effect above (h3 and h8 at 29.4 M are
layout, not code).

So the held literals are gone (`ssa_hold.c` removed); the half-word order and the pad placement
stay. `ssa_cost_lit_long` stays 3, a judgement between 2 and 4: the spread of the measured figures
comes from how much time the fetch has, not from the half-word.

**Open for the owner: the console bench window and the study console run are above the normal path
already at R4** (278 and 42,865 there; 289 and 42,749 with this task's order and pads; normal 203 and
41,437). No hold limit can bring them to normal.

Final (this commit; normal is the same sources with `AEVUMCC_SSA=0`):

| Workload | Base (R4) | R5 final | Change | Normal | vs normal |
| --- | ---: | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 12,543,027 | 12,529,652 | −0.11 % | 12,753,122 | −1.8 % |
| DUEL `elf_parse` | 5,460,825 | 5,450,020 | −0.20 % | 5,528,386 | −1.4 % |
| Lisp REPL form | 30,159,312 | 30,039,984 | −0.40 % | 31,139,987 | −3.5 % |
| Guest CC compiling `hello.c` | 66,924,688 | 66,779,111 | −0.22 % | 67,429,719 | −1.0 % |
| Total | 115,087,852 | 114,798,767 | −0.25 % | 116,851,214 | −1.76 % |

- −0.29 M against R4, against the review's expected 0.3 M for item 5; REPL figures carry the ±6 %
  layout sensitivity above. Odd `LIT.long`s executed 401,685 → 198,955; `NOP`s 555,682 → 365,601.
- Spills, base → final (normal): REPL 4,313 → 4,281 (4,766); console run 42,865 → 42,749 (41,437);
  console window 278 → 289 (203); boot 39 → 39 (49); guest CC 593 → 538 (577).
- Console run active clocks 933,815,060 (base 931,431,909, normal 925,233,885); without the
  `spinning_borrower` wait, 879,618,627 against base 879,906,796.
- Longest interrupts-off span 6,548 (base 6,239), under the bound of 8,295. Static `.text`
  unchanged (557,388 bytes): order and pads change no size.

## 2026-12-01: aevumcc phase 2, task R6: SSA against the normal path, re-measured (branch codegen-ssa)

[The follow-up study](ssa-study-2026-12-01-followup.md) repeats the SSA study on c669459, after
R0 to R5. Both paths are built from the same sources; guest clocks are exact.

| Workload | Normal | SSA | SSA vs normal | At the study |
| --- | ---: | ---: | ---: | ---: |
| Boot, loader bench, to the first check | 12,753,122 | 12,529,652 | −1.8 % | +9.0 % |
| DUEL `elf_parse` | 5,528,386 | 5,450,020 | −1.4 % | +5.4 % |
| Lisp REPL form | 31,139,987 | 30,039,984 | −3.5 % (−3.1 to −3.8 % over 55 layouts and delays) | +1.6 % |
| Guest CC compiling `hello.c` | 67,429,719 | 66,779,111 | −1.0 % | +3.3 % |
| Four workloads | 116,851,214 | 114,798,767 | −1.76 % | +3.5 % |

- **Console bench rows:** geometric mean 0.997. **DUEL frames:** program work +0.6 % and +0.2 % in
  the steady windows; the same calls priced per call are −1.1 to −2.8 %.
- **Static text** is +5.4 % over all programs (+13.5 % at the study). The static estimate for LIBGFX
  is 1.058 and for DUEL 1.101, against 1.164 and 1.175. The estimator never counted long-form back
  edges as loops; counting them gives 1.017 and 1.037.
- **Spills** (SSA / normal): REPL 4,274 / 4,766; study console run 42,749 / 41,437; console bench
  window 289 / 203; boot 39 / 49; guest CC 538 / 577. Every spill in the two console windows is
  the context switch's `SPILL` in `Schedule`, not an overflow.
  - The console run's +1,312 entries are mostly `TaskSleep` (+4,851): it holds dead GVN slots
    under its call to `Schedule`.
  - With `kernel/sched.c` alone on the normal path the run flushes 37,881 entries.
  - Without R4 the run flushes 44,985 entries, more than with it.
  - The 60 M window fits 34 switches on SSA against 29 on normal.
- **REPL layout sensitivity:** R5's ±6 % is collector work. Its slow image runs 10.5 % more
  collector slices in the window. No boot delay, stage size or kernel or Lisp pad moved the REPL by
  more than 1.4 %.
- **Interrupt path:** `seq_tick` is now equal on both paths; `tick` is +7.6 %, because it remakes
  `LIT.long &ticks`. Expiry lateness is 45 against 38 clocks, and the masked max 6,548 against
  6,189 (bound 8,295). The trap stack peaks at 29 words against 33.
- The largest remaining loss is `save_copy`, +8.9 M on the console run, from frame words under R2's
  call charge.

## aevumcc phase 2, allocator close-out (2026-12-01)

The four fixed-end workloads take 115,729,451 SSA clocks versus 117,752,971 normal (-1.72%). The complete console script takes 1,040,637,338 versus 1,052,957,220 clocks and spills 29,301 versus 40,540 data-stack words. The near-expiry case is still seven clocks later with SSA. The normal compiler remains the default. See the [close-out measurements](ssa-phase2-closeout.md) and [ADR 0036](../adr/0036-ssa-optimiser.md).

## aevumcc returning regions, immediate ADD and timer calibration (2026-12-01)

The four fixed jobs take 115,446,897 SSA clocks versus 117,877,024 normal (2.06% fewer). The
complete console spills 29,026 versus 39,988 physical words. Near-expiry lateness is 9/10 versus
12/13 clocks. The owner selected ADD with SSA, trading 196 full-console spills for 362,443 fewer
fixed-workload clocks compared with the same compiler without the rewrite. The normal compiler
remains the default. [Integrated measurements and regression
coverage](ssa-optimisation-tactics.md#integrated-results)

## Buddy root sizing after the main integration (2026-12-01)

In build 112 the debug-frame Lisp REPL took 7,516 clocks with interrupts masked on SSA,
down from 9,766. A timer forced pending during the same free took 7,517 on framed normal.
The four fixed jobs took 111,513,233 clocks on SSA and 113,442,234 on normal. Across the full
console, SSA spilled 29,763 words and normal spilled 40,021. The separate loader overrun
persists on both backends. [Matched workloads and timer replays](ssa-optimisation-tactics.md#verified-allocator-follow-up)

## SSA becomes the default (2026-12-01)

The host and installed guest compiler now select the measured SSA configuration by default.
With build number 112, the default build reproduced the measured SSA kernel and entire
system disk byte for byte. A default → opt-out → default incremental build restored all eight
checked artifacts, including the installed guest compiler. In each mode, a guest-compiled
C object matched the corresponding host compiler output and linked with a HolyC32 object.
[ADR 0037](../adr/0037-default-ssa.md)

## GUI G2 Task 1: session program, themes and chrome (2026-12-08)

`/BIN/GUI` boots from `build/gui.img`. The default session is unchanged, so these figures track the hardware and emulator after the change. `make bench-gui` starts with Task 2.

- **`make bench-video`:**
  - The worst-case scene takes 175,616 render edges, with `render_ns=3148062` and `compose_ns=792791`.
  - The glyph plane costs `glyph_on_compose_ns=1325604` against 760,875 with it off.
  - 200 icon expands take 476,800 Blitter edges and 27,725 CPU edges.
- **`make test-emulator-performance`:**
  - Robo-Soccer duel runs at 88.87 MHz with a 3.28 ms p99 and publishes 89 scenes in 120 vblanks.
  - The 1024 × 768 panel runs at 92.79 MHz with a 3.10 ms p99.

## GUI G2 Task 2: text panes and the renderer (2026-12-08)

These are the first `make bench-gui` figures. Budgets are at 16 MHz and 60 fps (ADR 0028 A7).

| Case | Measured | Budget |
| --- | --- | --- |
| Idle, full-area pane | 1,744 edges a frame, at most 3,225 | ≤ 5,000: met |
| One 80 × 30 pane scrolling a line a frame | 161,287 edges a frame, at most 180,479 | ≤ 40,000: about 4 × over |
| Full repaint of 128 × 48 cells | 544,416 edges | ≤ 80,000: about 7 × over |
| Key to the focused console | 72,749 edges, at most 139,062 (0.52 frames) | Within 1 frame: met |

The over-budget cases and their routes are in ADR 0028 A7:
- a block `ConCells` or a row-change call in the kernel;
- a multi-row or map-to-map move in LIBGFX;
- textmap attributes in the glyph plane.

`make bench-video`: `render_edges=175616`, `render_ns=3141229`, `compose_ns=782750`, glyph plane on 1,330,042 ns against 771,083 off. `make test-emulator-performance`: Robo-Soccer at 90.35 MHz (3.24 ms p99) and the 1024 × 768 panel at 94.56 MHz (3.06 ms p99).

## GUI G2 Task 3: frames, panes, focus and input routing (2026-12-08)

| Case | Measured | Budget |
| --- | --- | --- |
| Idle, full-area pane | 2,388 edges a frame, at most 4,554 | ≤ 5,000: met |
| One 80 × 30 pane scrolling a line a frame | 161,964 edges a frame, at most 181,863 | ≤ 40,000: about 4 × over |
| Full repaint of 128 × 48 cells | 545,726 edges | ≤ 80,000: about 7 × over |
| Key to the focused console | 72,795 edges, at most 139,108 (0.52 frames) | Within 1 frame: met |

Idle rose from 1,744 to 2,388 edges because the event drain now routes keys, the pointer and the command line through the layout. It is still under budget. A layout change repaints the whole pane area, which takes about 2 frames.

`make bench-video`: `render_edges=175616`, `render_ns=3078229` and `compose_ns=772749`. `make test-emulator-performance`: Robo-Soccer runs at 91.81 MHz (3.20 ms p99) and the 1024 × 768 panel at 94.91 MHz (3.08 ms p99).

## GUI G2 Task 4: command line, history, completion and saved commands (2026-12-08)

The `bench-gui` figures are unchanged from Task 3 within noise:

| Case | Edges |
| --- | --- |
| Idle | 2,385 |
| 80 × 30 scroll | 161,928 a frame |
| Full repaint | 545,735 |
| Key | 72,795 (0.52 frames) |

The command line runs only on key events, so it costs nothing when idle.

- `make bench-video`: `render_edges=175616`, `render_ns=3131291`, `compose_ns=773541`.
- `make test-emulator-performance`:
  - Robo-Soccer: 90.85 MHz (3.22 ms p99).
  - Panel: 94.92 MHz (3.02 ms p99).

## GUI G2 Task 5: pixel panes and full-screen programs (2026-12-09)

| Case | Measured | Budget |
| --- | --- | --- |
| Idle | 2,696 edges a frame, at most 4,821 | ≤ 5,000: met |
| One 80 × 30 pane scrolling a line a frame | 162,667 a frame | ≤ 40,000: about 4 × over |
| Full repaint of 128 × 48 cells | 547,351 | ≤ 80,000: about 7 × over |
| Key to the focused console | 72,838 (0.52 frames) | Within 1 frame: met |
| 320 × 240 pixel pane fully presented | 265,414 a copy, at most 268,582 | ≤ 200,000: 33 % over |

- **The pixel present.** It goes through the new route-checked `gfx_raster_copy`, so the GUI never writes a page a borrower owns. The MOVER is about 198,000 edges. Each of the 80 bands adds a route check of about 840 edges.
- **Bands.** Each band is bounded by rows and bytes. The measured masked span is at most 4,281 edges, against the kernel's 8,295-clock limit. A cheaper route check is a candidate follow-up.
- **`make bench-video`:** `render_edges=175616`, `render_ns=3134395`.
- **`make test-emulator-performance`:** Robo-Soccer at 89.61 MHz (3.25 ms p99), and the panel at 93.08 MHz (3.14 ms p99).

## GUI G2 Task 6: Friendly icons, borders and live theme switching (2026-12-09)

| Case | Measured | Budget |
| --- | --- | --- |
| Idle | 2,854 edges a frame, at most 4,982 | ≤ 5,000: met |
| One 80 × 30 pane scrolling a line a frame | 170,828 a frame | ≤ 40,000: about 4.3 × over |
| Full repaint of 128 × 48 cells | 567,935 | ≤ 80,000: about 7.1 × over |
| Key to the focused console | 72,838 (0.52 frames) | Within 1 frame: met |
| 320 × 240 pixel pane fully presented | 267,954 a copy | ≤ 200,000: 34 % over |

Borders cost text panes about 5 % on scroll and 4 % on repaint, because each pane's edge cells are now transparent so the border shows through. Icons and borders are drawn by a Blitter queue started at vertical blank, so a layout change takes 2 frames. `bench-gui` does not measure that.

- `make bench-video`: `render_edges=175616`, `render_ns=3147479`.
- `make test-emulator-performance`:
  - Robo-Soccer at 89.31 MHz (3.26 ms p99).
  - The panel at 92.65 MHz (3.14 ms p99).

## Cheaper text and pixel presents: `ConRows`, glyph rows and moves, a cheaper raster band (2026-12-09)

ADR 0028 Amendment 2, on branch `gui-present-perf` from `gui-g2`. Each bench ran alone. The baseline is `gui-g2` at a6af83c5.

`make bench-gui`:

| Case | `gui-g2` | After | Budget |
| --- | --- | --- | --- |
| Idle | 2,858 edges a frame, at most 4,974 | 2,880, at most 4,998 | ≤ 5,000: met |
| One 80 × 30 pane scrolling a line a frame | 170,830, at most 191,438 | 63,448, at most 85,206 | ≤ 40,000: about 1.6 × over |
| Full repaint of 128 × 48 cells | 575,581 | 149,454 | ≤ 80,000: about 1.9 × over |
| Key to the focused console | 72,838 (0.52 frames) | 72,840 (0.52 frames) | Within 1 frame: met |
| 320 × 240 pixel pane fully presented | 267,956 a copy, at most 268,583 | 231,437, at most 233,661 | ≤ 200,000: about 16 % over |

The steps, each measured with `make bench-gui` as it landed:

| Step | Scroll | Repaint | Pixels |
| --- | --- | --- | --- |
| `ConRows`, `gfx_glyph_move`, `gfx_glyph_rows`, inline band check | 82,215 | 449,737 | 239,059 |
| Rows chosen in one span; a forced repaint reuses unchanged words | 67,466 | 154,997 | 240,639 |
| Leaner row loop and bottom row | 63,992 | about 150,000 | (unchanged) |
| Bands of 3,840 edges of `MOVER`, 60 for the pane instead of 80 | 63,152 | 149,454 | 231,437 |
| Stamps set with one `FILLW` (the final run) | 63,448 | 149,454 | 231,437 |

Where the time goes now, from a profile with `TimeEdges` around each step (it counts interrupts and other tasks run in a step):

- **A scrolling draw.** The map-to-map move of 29 rows, about 29,000 (12.5 edges a cell). `ConRows` about 6,500. Choosing and converting rows about 12,000. Writing two rows about 10,000. The cursor about 1,200.
- **The repaint.** The chrome about 52,000. 5,504 pane cells written by one `gfx_glyph_rows` about 73,000. `ConRows` about 6,000.
- **The pixel copy.** `MOVER` alone measured 197,920 edges for 320 × 240 in the LIBGFX probe. The whole call took 259,954 with `gfx_guard` and 80 bands, 234,253 with the inline check and 80 bands.

- **Masked spans.** The `make test-libgfx` probe now bounds a band by timing two bands less one. Results: 1 × 162 at 3,775 edges, 8 × 91 at 3,199, 320 × 4 at 3,660 and 1,024 × 1 at 3,272. A 1 × 1 call costs 1,519. The old whole-call figures with 2,560-edge bands were 4,281 at most.
- **`make bench-console`** (clocks, against `gui-g2`):
  - `aevum_putc` costs 652, from 641, for the row stamp.
  - A scrolling `Print` line costs 51,310, from 51,135.
  - `ConClear` costs 39,617, from 38,911.
  - A quiet `ConResize` costs 68,107, from 79,460: the spare grid is blanked with one `FILLW`, and the stamps are set with one.
- **Resize spans.** `ConResize`'s longest masked span is 3,903, 3,408 and 4,122, from 4,013, 4,019 and 4,019. A loop of stamp stores measured 4,781 before it became a `FILLW`.
- **Chained spans.** The 8-thread hold save's longest masked span moved from 5,521 to 6,568, and Print + burst + show tick from 4,919 to 6,375. The traces show the same chained handlers as before, with a tick now landing while a repaint step is due. Both are under the 6,725 that kernel v6 records for phase 41, and under 8,295.
- `make bench-video`: `render_edges=175616`, `render_ns=3140625`, `compose_ns=779979`. The edges are unchanged.
- `make test-emulator-performance`: Robo-Soccer at 88.52 MHz (3.28 ms p99), the panel at 92.28 MHz (3.16 ms p99). The baseline run measured 85.15 and 89.11 MHz, so the host varies by a few percent.

## 2026-12-09: raster text on Blitter v2 expand (branch claude/sharp-darwin-9907d6, from 4853371)

`gfx_text` in a hardware session moves from v1's colour atlases, a 416-edge key copy a glyph from one of two 32 KiB atlases in scratch, to the Blitter v2 expand (START 4) from a 4 KiB 1-bit copy of the font in scratch ([LIBGFX v2 raster text](../../spec/abi/libgfx-v2.md#raster-text)). A string that the clip keeps whole is one descriptor queue. Pane text is unchanged.

**Bench** (`make bench-gfx-text`, `tests/benchmarks/gfx-text.sh`). A `BUFFERED_1024` session draws the 40 glyphs of "The quick brown fox jumps over the lazy " at even columns, fg 15, bg 1. Each case is the least of three runs, timed by `TimeEdges` around the call with interrupts on. The expand and queue rows are made by the program's own calls: one `gfx_expand` a glyph from a per-glyph scratch bitmap, and one `gfx_queue_add` a glyph followed by `gfx_queue_submit` and `BlitWait`. Those rows do not change with the library. The atlas column is the base's library, built from the same sources with the same compiler and run back to back. "Per glyph start" was an intermediate build: one expand started a glyph from a precomputed command, without the queue.

| Case, 40 glyphs | Atlas (base) | Expand, per glyph start | Expand, one queue (merged) |
| --- | ---: | ---: | ---: |
| `gfx_text`, transparent | 403,724 (10,093 a glyph) | 66,952 (1,673) | 32,725 (818) |
| `gfx_text`, opaque | 419,226 (10,480) | 66,957 (1,673) | 32,730 (818) |
| `gfx_text`, first use after `gfx_font_reload` | 756,110 (18,902) | 82,708 (2,067) | 51,783 (1,294) |
| `gfx_text`, opaque in XOR (background fill first) | 423,303 (10,582) | 94,364 (2,359) | 49,794 (1,244) |
| Program's `gfx_expand` a glyph | 172,320 (4,308) | | |
| Program's queue, until `BlitWait` returns | 160,802; submit returned at 144,245 | | |

**Blitter edges of one 8 × 16 glyph at an even column**, read from BLIT_EDGES after the call: 416 for the atlas key copy and 320 for an expand, as `32 + 8H + 2T` predicts (64 + 64 transfers against 16 + 64). A one-glyph `gfx_text` now reads 368: the queue adds 48 fetch edges an entry.

- **The CPU, not the Blitter, was the cost.** Each atlas glyph took about 10,000 edges: three steps through `gfx_step` and a `BlitWait` sleep after every 416-edge blit. The first expand build, which kept one step a glyph, took 4,440 a glyph. Computing each glyph's command from one built at begin, so that only the source and column change, brought that to 1,673.
- **The queue** writes 12 descriptor words a glyph and starts the chain once, so the CPU no longer waits on the Blitter between glyphs. It costs 818 a glyph, of which the Blitter's own work is 368. A trial that wrote the descriptor words inline took 29,285 (732 a glyph). The merged code reuses `gfx_descriptor_store`, shared with `gfx_queue_add`, for about 90 edges a glyph. The CPU cannot append descriptors while the chain runs, because a running expand locks scratch, its source.
- **The program's own queue** costs 3,600 edges a glyph in `gfx_queue_add`, which validates and clips every entry, so the library's internal queue is about 4.4 times cheaper.
- **Scratch.** Text keeps 12 KiB, the font rows and its queue, instead of 64 KiB of atlases, so bitmaps get 244 KiB.

**Emulator** (`make test-emulator-performance`, host load average about 5). Robo-Soccer's scoreboard uses `gfx_text`. With the same kernel and images, a DUEL linked against the base library published 89 scenes in 120 vblanks in both runs, and the merged library 116 in every run. Duel host speed: 88.60 and 88.39 MHz against 85.90, 86.84 and 87.58, with p99 3.36–3.39 ms against 3.56–3.62. That is about 2 % slower, under the load other sessions put on the host. The duel now runs more Blitter work per edge, so this needs a quiet-host rerun before anyone reads it as a cost. The panel ran at 89.78 MHz, 3.38 ms p99.

## 2026-12-11: Graphics V2 stages 1 and 2 on V1 machines (branch claude/graphics-v2-impl, at e80d177d)

Stages 1 and 2 add the display layout table, the V2 device beside V1, the CPU bus contract and the bus memory v9 refresh rule. A V1 machine (contract 8) gains a layout lookup per display access and two well-predicted branches per CPU edge.

**Emulator** (`make test-emulator-performance`, host load average about 3): Robo-Soccer duel 89.12 MHz (3.27 ms p99), the panel 91.32 MHz (3.14 ms p99), against 88.52 and 92.28 MHz before the work. Within the host's few-percent variation, so no measurable cost.

## 2026-12-11: Graphics V2 stages 3 to 6 on V1 machines (branch claude/graphics-v2-impl, e80d177d against HEAD)

Stages 3 to 6 add the command processor, snapshot and ABI work and the host tools. Stage 6 itself changes only host code and the bench's `AEVUM_EMULATOR_GRAPHICS` selection (V1 unless set). An unpaired run after Stage 6 read 81.93 MHz for the duel against 89.12 before, so it was measured as an interleaved A/B: a detached build of e80d177d (end of Stage 2) and HEAD, alternated A, B, six pairs, the same host load (load average 5 to 7).

| Pair | e80d177d duel | HEAD duel | e80d177d panel | HEAD panel |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 85.64 | 82.11 | 89.79 | 90.24 |
| 2 | 85.65 | 86.75 | 91.39 | 89.76 |
| 3 | 86.21 | 85.64 | 89.32 | 86.00 |
| 4 | 87.37 | 86.02 | 87.57 | 87.74 |
| 5 | 85.82 | 86.98 | 88.26 | 90.28 |
| 6 | 86.49 | 87.27 | 90.55 | 91.22 |
| Mean | 86.20 | 85.80 | 89.48 | 89.21 |

Means differ by 0.5 % (duel) and 0.3 % (panel), inside the 82 to 87 MHz spread of single runs, and HEAD wins three of six duel pairs. The 82 MHz figures are load outliers (the first run after a build, with other sessions running). So no regression from stages 3 to 6 is measured on V1; the earlier 89.12 and 91.32 were taken at lower load. Absolute figures at this load are about 3 % under those. No bisect by stage was needed.

**V2** (`make bench-emulator-v2`): both machines are created with 53,603,200 device bytes and the kernel runs its 360 warm-up vblanks without a fault. Neither workload publishes a frame, as LIBGFX has no V2 driver, so the bench exits 1 with "V2 workloads need the LIBGFX V2 driver (Stage 7)". There is no V2 figure yet.

## LIBG2 draw list, single-pass submit (Graphics V2 library Task 7A, 2026-12-12)

The CPU cost of one `g2_submit`, read as the FRAME_REMAINING edges that pass while a long frame
runs (V2 machine, oracle sizes, 1024 mode; the first four fills cover the page, the rest are 16
by 16). Every submit measures the list (`g2_list_fit`), then emits every command again into the
owner part, writing each descriptor slot whole in its own guarded span.

| List | 6afc6c04 | Task 7A fix | of which the measure, after |
| --- | ---: | ---: | ---: |
| 20 fills | 178,116 | 129,776 | 37,371 |
| 223 fills | 1,859,715 | 1,315,738 | 409,072 |
| 10 fills and 213 hidden commands | 173,296 | 108,493 | 41,921 |

**Where it goes (profile of 6afc6c04).** For 20 fills the measure walk alone took 66,454 edges
(37 %) and the emit walk with the part and the commit the rest. The device side of a drawn
fill (one slot span with its ownership test, 17 device stores at about 40 edges, a sixteenth of a
list-run span) is about 1,000 to 1,100 edges, roughly 13 %; about 85 % was CPU work in the list
path: two full emits, structures passed and returned by value, `gfx2_charge` three times a
transfer and a `GraphicsEpoch` call for each asset source in each walk.

**The fix** reads asset sources from the heap entry without the epoch, computes each
transfer's charge once and hands it to the part, fills the emit's structures in place, tests a
surface's `word3` before keying it, reads RAM_SIZE once a walk, skips hidden nodes in the walk
without a call, and tests `TaskId` once a submit. The two emits remain, as does the whole-slot
write: Task 7B's single emit into the pass buffer and its shadow (only changed words, spans only
around them) are the next levers.

## LIBG2 draw list, passes and incremental writes (Graphics V2 library Task 7B, 2026-12-12)

The CPU cost of one `g2_submit`, timed with `TimeEdges` around the call after the previous frame
is published, least of three (V2 machine, oracle sizes, 1024 mode; the first four fills cover
the page, the rest are 16 by 16). The 7A column is Task 7A's library (c6a72658) timed by the same
program, which matches the FRAME_REMAINING figures above. Every 7A submit wrote every word, so
its three columns are one. In 7B a submit walks the list once and builds its first pass in RAM,
comparing each transfer with the shadow as it is stored, then writes only the words that
differ, each slot or 16-word list run in a guarded span only when a word of it changed.
`REBUILD` writes every word, as 7A did; "moved" moves one fill by a pixel each submit.

| List | 7A | 7B `REBUILD` | 7B unchanged | 7B moved |
| --- | ---: | ---: | ---: | ---: |
| 20 fills | 129,956 | 124,150 | 77,163 | 78,361 |
| 223 fills | 1,315,832 | 1,255,777 | 731,143 | 732,341 |
| 10 fills and 213 hidden commands | 108,093 | 108,749 | 85,210 | 85,210 |
| 1 fill | | 17,707 | 14,851 | 14,851 |

**Where it goes.** The walk alone (`g2_list_measure`, which emits and places every command
without storing it) is 46,103 edges for 20 fills, 508,678 for 223 and 63,727 for 10 fills and
213 hidden: about 2,280 edges a drawn fill and 200 a hidden node. An unchanged 223-fill submit
spends 70 % of its time in that walk, about 1,000 edges a fill storing the list word, comparing
the slot with the shadow and comparing the list words, and about 11,000 edges once a submit on
the commit span (the copy window is 5,120) and the tests. The emit itself (`g2_emit`, the
charge, the clip) is the next lever for long static lists; the design's later "unchanged run"
mark would remove it.

**Task 7B fix: a FILL fast path.** `g2_emit` emits a valid FILL wholly inside the clip
directly, without the boxes (`fill_inside`, list_emit.c). Same program, same cases:

| List | `REBUILD` before | after | unchanged before | after |
| --- | ---: | ---: | ---: | ---: |
| 20 fills | 124,150 | 114,518 | 77,163 | 65,942 |
| 223 fills | 1,255,777 | 1,148,860 | 731,143 | 622,851 |
| 10 fills and 213 hidden commands | 108,749 | 103,892 | 85,210 | 78,779 |

The walk falls to 38,116 edges for 20 fills and 399,611 for 223 (about 1,790 a fill).

**Passes.** A list of k passes walks once and then once more for each pass after the first,
and writes each pass after the previous one has started; the shadow is invalid after it.

## LIBG2 release and debug builds (Graphics V2 library Task 7C, 2026-12-12)

Edges a `g2_submit`, the Task 7B program and cases (TimeEdges, least of three). The release
build (`build/libg2.o`) checks no command field and has no node pre-walk; the debug build
(`build/libg2-debug.o`) checks every command and walks the nodes first.

| List | Release `REBUILD` | Release unchanged | Debug `REBUILD` | Debug unchanged |
| --- | ---: | ---: | ---: | ---: |
| 20 fills | 112,995 | 64,139 | 119,094 | 70,238 |
| 223 fills | 1,132,356 | 602,896 | 1,199,966 | 672,119 |
| 10 fills and 213 hidden commands | 86,003 | 62,337 | 107,126 | 83,085 |
| 1 fill | 17,138 | 14,271 | 17,480 | 14,613 |

The walk alone (`g2_list_measure`) is 36,124 / 377,726 / 43,979 edges in release and 42,231 /
445,922 / 64,734 in debug: the checks cost about 300 edges a drawn command and the node walk
about 100 a node. The release figures are also below Task 7B's fix (65,942 unchanged 20 fills),
which validated in the emit.

## LIBG2 text commands (Graphics V2 library Task 8, 2026-12-12)

Edges a `g2_submit` of a list of one opaque TEXT command at the left edge, capacity equal to its
count, release build, TimeEdges after the previous frame is published, least of three. "One glyph
changed" flips a glyph byte before each submit, so the place is stale in the copy the submit
names and its 16 rows are uploaded, one chunk a row.

| Glyphs | Unchanged | One glyph changed |
| ---: | ---: | ---: |
| 1 | 18,301 | 45,960 |
| 40 | 19,978 | 78,129 |
| 128 | 23,763 | 156,306 |

An unchanged text command costs its compare of the glyph bytes and the emit (about 3,500 edges
above a fill at 1 glyph, 9,300 at 128). An upload costs about 27,000 edges of guarded chunk spans
for the 16 rows plus about 1,000 edges a glyph to draw the rows from the font cache. A grown
string uploads the same place, so adding a glyph costs as changing one.

The fill cases of Task 7B's program after this task (release): 20 fills 113,382 `REBUILD`, 66,120
unchanged; 223 fills 1,152,827 and 623,146; 10 fills and 213 hidden 87,092 and 63,418. They are
about 3 % above Task 7C's: each transfer records its list node for a refusal's report, the charge
tests for a side past 16,384 before gfx2_charge, and the submit asks the atlas for its copy and
its uploads.

Task 8 fix: the side test is one mask of SIZE (`0xC000C000`); 20 fills 113,362 `REBUILD` and
66,100 unchanged, 223 fills 1,152,603 and 622,922, 10 fills and 213 hidden 87,082 and 63,408.

## Graphics V2 library Task 13: V1 stepped edges after the kernel's hold and return

The V1 stepped edges moved by 2 at commit c4b88cfd, the kernel's hold, return and resume on V2:
batch `1605 5733 4738 1764 3555` became `1607 5735 4740 1766 3557`, and raster copy
`1512 3775 3199 3660 3272` became `1514 3775 3199 3660 3272`. The review traced it to the kernel's
layout: each V1 call makes one `TaskId` kernel call, and the kernel's code moved. LIBGFX's V1
driver is unchanged, so this is the new baseline for the plan's V1-unchanged constraint.

## Graphics V2 library Task 16: COPBLIT2 on LIBG2 against the V1 copblit

`make test-copblit-v2`, oracle sizes, 640 × 480. COPBLIT2 (`system/graphics/v2`) keeps the V1
demo's stage, logo, display Copper list and rotating octahedron. The logo is a bitmap asset that
the draw list keys in each frame, and its wobble is region 1's scroll set once a frame. The
octahedron is drawn as its 12 edges, not V1's filled faces, because a changed draw command costs
about 8,000 CPU edges. COPBLIT1 is the V1 demo's own frame code (`demo.c` with logo.c, copper.c
and vector.c) on a V1 machine.

| Figure | COPBLIT2 (V2) | COPBLIT1 (V1) |
| --- | ---: | ---: |
| 120 frames took | 122 vertical blanks (60 Hz) | 354 vertical blanks (about 20 Hz) |
| Edges a frame, its waits included | 269,457 (submit 251,024, region 1,618) | 785,583 (before its scene wait) |
| Frame cost (device edges) | 129,431 | — (Blitter bands, no command list) |

COPBLIT2's submit, on an idle device, for its 25-command frame list:

| List | Edges |
| --- | ---: |
| After the object moved (12 lines changed) | 117,693 |
| Unchanged | 103,279 |
| Rebuilt (`AEVUM_G2_REBUILD`) | 162,689 |

An unchanged submit still walks and measures all 25 commands; the shadow of incremental writes
saves about 60,000 edges of bank writes against a rebuild. A display Copper commit of the demo's
whole list with a move for each logo row costs about 150,000 edges to write plus a wait for its
latch: committed every frame it halves the rate (122 frames took 242 blanks). That is why
COPBLIT2 commits the list once and sways the logo with one region write.


## Graphics V1 against V2, end of the V2 library plan (2026-12-12)

Measured at 68ac5b3b on the owner's Mac. Two kinds of number: guest cost (edges and blanks, deterministic) and host emulator speed (wall time, varies run to run).

**Guest: the copper-blitter demo** (`make test-copblit-v2`, from Task 16). The V2 demo keys a pre-expanded logo and draws a wireframe; V1 recomposes a tiled scene. Not the same picture (the V2 wobble is a sway), so this compares the two models' typical cost, not identical work.

| | COPBLIT2 (V2, LIBG2) | V1 copblit (LIBGFX) |
| --- | --- | --- |
| 120 frames take | 122 blanks (60 Hz) | 354 blanks (about 20 Hz) |
| CPU edges per frame | 269,457, waits included | 785,583, before its scene wait |
| Device frame cost | 129,431 edges | — |

**Guest: LIBG2 submit costs** (release build, edges per `g2_submit`): 20 fills unchanged 66,100, rebuilt 113,362; 223 fills unchanged 622,922, rebuilt 1,152,603; text of 128 glyphs unchanged 23,763, one glyph changed 156,306. LIBGFX V1 stepped edges after the V2 kernel: batch 1607 5735 4740 1766 3557, raster copy 1514 3775 3199 3660 3272 (+2 each from kernel layout, see Task 13).

**Host: emulator speed** (`make test-emulator-performance` and `make bench-emulator-v2`, 32,000,000 edges each):

| Workload | V1 | V2 |
| --- | --- | --- |
| Robo-Soccer duel (LIBGFX; on V2 through the compatibility layer) | 90.23 MHz, p99 3.50 ms, bus idle 18.45% | 79.60 MHz, p99 4.22 ms, bus idle 20.18% |
| 1024 × 768 panel (GFXPANEL) | 93.03 MHz, p99 3.19 ms, bus idle 16.40% | did not publish: GFXPANEL is in `scripts/graphics-v1-only.txt` |

The V2 machine emulates about 12% slower on the host for the same guest workload: the command processor, pixel processors and TRAM model run per frame. On V2 the duel's scene count is not printed (the bench checks only that frames publish). `bench-emulator-v2` exits 2 until the panel workload is moved to V2 or skipped there (V1 stream).

## Graphics V1 against V2 benchmarks

Measured 12 December 2026 at `816ab5b460886b4829b6e626f81dbc6b75ca46ae`, based on PR #63
(`7d0e98d0`). Apple M5 Max, macOS 26.6.2 arm64, Apple Clang 21.0.0, Odin
`dev-2026-06:285f6d87b`, default PGO build. Run each target below from the repository root
with `PATH="/usr/bin:$PATH" make TARGET`. These are measurements with no speed thresholds.

Both guests run the same kernel at 16 MHz with 16 MiB RAM and 60 blanks/s. V2 uses
`--graphics v2 --tram-input-kib 512 --tram-map-kib 64` with 32 KiB per output band and
16 MiB VRAM. Guest call times are elapsed CPU clock edges from `TimeEdges`, including
interrupts, scheduling and any blocking inside the call. Device costs overlap those times.
A blank interval is about 266,667 edges. A dash means the machine lacks that operation
or the baseline does not measure it.

### Same LIBGFX frame · `bench-libgfx`

One linked binary on both machines, buffered 1024 × 768. After one warm-up, take all
values from the shortest of five complete frames. The frame includes the timing probes.
The queue uses `AEVUM_GFX_AT_VBLANK`. V1 waits for the queue before flipping. V2 records
the queue into the current batch and commits at present.

| Guest edges unless specified | V1 | V2 compatibility |
| --- | ---: | ---: |
| Fill 64 × 64 | 10,111 | 5,796 |
| Bitmap copy 64 × 64 | 19,501 | 9,939 |
| Opaque expand 64 × 64 | 10,804 | 6,964 |
| Diagonal line, 64 pixels | 7,261 | 6,395 |
| Transparent text, 40 glyphs | 32,748 | 38,786 |
| Queue begin | 858 | 555 |
| Queue add, mean of eight 16 × 16 copies | 5,932 | 5,930 |
| Queue submit | 960 | 45,137 |
| Start through submit, before present | 131,146 | 162,405 |
| Present including wait | 400,528 | 368,438 |
| **Start through present** | **531,674** | **530,843** |
| Vertical blanks crossed | 2 | 2 |
| Device work | 39,168 | 37,513 |

V1 device work sums `BLIT_EDGES` for the single-band operations and counts the last
entry once per identical aligned glyph or icon, including queue fetch. V2 reads
`FRAME_COST` through `gfx_frame_status` after publication. The 831-edge difference in
elapsed time buys no extra frames. V2 spends 24% more edges getting to present.
The first place to profile is `gfx2_queue_feed`. V2 checks each add, then unpacks
and records each entry again at submit. V1 already has the descriptors in scratch.

### Transfer and band costs · `bench-video-v2` and `bench-video`

Each cell gives **device edges (pixels/edge)**. V1 times one buffered Blitter START
through retirement with `aevum-videobench --transfers`. V2 publishes a one-transfer
LIBG2 raw list, pauses the guest, and pairs `FRAME_COST` with MCP `gfx_timeline`.
Each V2 cell includes 64 base edges, the command, END and memory. The command alone
takes one edge more than the corresponding V1 operation. A line connects opposite
corners, including both endpoints. The three TRAM transfers move one byte per pixel.

| Operation | Size | V1 | V2 |
| --- | --- | ---: | ---: |
| FILL | 16 × 16 | 416 (0.6154) | 4,610 (0.0555) |
| FILL | 64 × 64 | 4,640 (0.8828) | 9,314 (0.4398) |
| FILL | 320 × 240 | 78,752 (0.9752) | 92,514 (0.8301) |
| COPY | 16 × 16 | 672 (0.3810) | 4,898 (0.0523) |
| COPY | 64 × 64 | 8,736 (0.4689) | 13,922 (0.2942) |
| COPY | 320 × 240 | 155,552 (0.4937) | 178,914 (0.4293) |
| KEY | 16 × 16 | 672 (0.3810) | 4,898 (0.0523) |
| KEY | 64 × 64 | 8,736 (0.4689) | 13,922 (0.2942) |
| KEY | 320 × 240 | 155,552 (0.4937) | 178,914 (0.4293) |
| EXPAND | 16 × 16 | 448 (0.5714) | 4,646 (0.0551) |
| EXPAND | 64 × 64 | 5,152 (0.7950) | 9,890 (0.4142) |
| EXPAND | 320 × 240 | 88,352 (0.8692) | 103,314 (0.7434) |
| LINE | 16 × 16 | 64 (0.2500) | 4,228 (0.0038) |
| LINE | 64 × 64 | 160 (0.4000) | 4,330 (0.0148) |
| LINE | 320 × 240 | 672 (0.4762) | 4,874 (0.0657) |
| LOAD | 16 × 16 | — | 4,866 (0.0526) |
| LOAD | 64 × 64 | — | 13,410 (0.3054) |
| LOAD | 320 × 240 | — | 169,314 (0.4536) |
| STORE | 16 × 16 | — | 4,866 (0.0526) |
| STORE | 64 × 64 | — | 13,410 (0.3054) |
| STORE | 320 × 240 | — | 169,314 (0.4536) |
| MOVE | 16 × 16 | — | 4,834 (0.0530) |
| MOVE | 64 × 64 | — | 12,898 (0.3176) |
| MOVE | 320 × 240 | — | 159,714 (0.4809) |
| PP backdrop | 640 × 480, 16-row bands | — | 86,872 (3.5362) |
| PP backdrop | 640 × 480, 48-row bands | — | 86,132 (3.5666) |

For the 640 × 480 backdrop, each band runs the same two-instruction pixel program
(`LDI`, `OUT`). The first GROUP in `gfx_timeline_detail` takes two quarter edges.
Across 160 groups per row this gives 38,400 edges of PP execution, included in DRAW.
At 16 rows, 30 bands each use 1,316 DRAW and 160 ENDB edges. At 48 rows, ten bands each
use 3,940 and 416. Both pay 42,496 memory edges. The taller bands save 740 edges.
V1's `bench-video` base scene costs 175,616 edges with its full scene and sprite budgets.
It draws a more complex picture, so it is only a reference.

### Upload throughput · `bench-upload-v2`

Bytes per elapsed edge, word-aligned RAM source and source +1 byte. V1 calls
`gfx_bitmap_upload` into mapped scratch, reusing a 64 KiB bitmap 16 times for 1 MiB.
V2 calls `g2_asset_upload` once per size. It sends at most 1,024 bytes per guarded
span through the 64 KiB window. Allocation is outside the clock. For locked samples
a 64 × 64 copy names the first asset page just after a blank. Timing starts on return
from submit. Every locked sample saw two refused OPENs and retried through publication.

| Bytes | V1 aligned | V2 aligned | V1 +1 | V2 +1 | V2 locked aligned | V2 locked +1 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4 | 0.0011123 | 0.0017391 | 0.0011041 | 0.0016800 | 0.0000078 | 0.0000077 |
| 64 | 0.0115753 | 0.0261118 | 0.0106613 | 0.0209424 | 0.0001233 | 0.0001234 |
| 1,024 | 0.0166724 | 0.1971506 | 0.0144975 | 0.0690539 | 0.0019630 | 0.0019635 |
| 4,096 | 0.0168169 | 0.2220656 | 0.0150108 | 0.0698726 | 0.0076575 | 0.0072665 |
| 65,536 | 0.0169543 | 0.2280846 | 0.0150419 | 0.0718777 | 0.0815346 | 0.0462556 |
| 1,048,576 | 0.0169525 | 0.2288823 | 0.0150407 | 0.0719581 | 0.2057599 | 0.0695400 |

The aligned 1 MiB upload takes 4,581,289 edges on V2 versus 61,853,849 on V1.
Packing an unaligned source costs V2 about 3.2× at that size. The lock stretches
a four-byte aligned upload from 2,300 to 513,552 edges. Alternating page-aligned
assets avoids that wait.

### Borrow, hold and resume · `bench-lend` and `bench-lend-v2`

V1's LENDER measures from the borrower's last progress stamp to the held event and
around `GraphicsResume`. V2 runs two LIBG2 tasks at 1024 × 768. The lender resumes
immediately after restoring its session. The borrower sees LOST, restores, uploads a
1 KiB icon, fills the screen and copies eight icons. The final fence is published and
MCP reads back the icon pixels. The hold starts at the MCP clock before Ctrl+Alt+F12.

| Elapsed edges | V1 buffered | V2 |
| --- | ---: | ---: |
| Lend through lent event, including child launch | — | 3,600,140 |
| Borrower's open | — | 526,461 |
| Lend through first picture | — | 5,333,550 |
| Hold through held event | 7,853,162 | 1,513,567 |
| Lender restore before resume | — | 489,240 |
| GraphicsResume | 7,769,496 | 1,667,556 |
| Borrower's g2_restore | — | 477,980 |
| Re-upload and redraw through publication | — | 1,334,953 |
| Resume through restored picture | 7,769,496 | 3,468,513 |
| **Hold and recovery** | **15,622,658** | **5,471,320** |

V1's total adds save and restore, excluding the deliberate pause. Direct V1 measured
5,109,833 + 5,011,998. V2's total is continuous, including scheduling. The kernel
bind frame costs 1,244,547 device edges and the redraw 915,821. Recovery depends on
the borrower's assets. A larger re-upload can consume the saving.

### Raster text · `bench-gfx-text-v2` and `bench-gfx-text`

Transparent text, cached A and B glyphs, one edit at the middle. Warm both LIBG2 atlas
copies with A before measuring unchanged, then change one A to B. The V1 column times
the synchronous `gfx_text`. V2 times release `g2_submit` with flip, waiting separately
for publication before reading frame cost. The original 40-glyph V1 transparent case
in `bench-gfx-text` took 32,771 edges.

| Glyphs | Edit | V1 call | V2 submit | V1 blit work | V2 frame | V2 bytes uploaded |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | None | 6,137 | 17,812 | 368 | 4,503 | 0 |
| 1 | One | 6,143 | 46,795 | 368 | 4,503 | 64 |
| 40 | None | 32,757 | 19,485 | 14,720 | 10,805 | 0 |
| 40 | One | 32,749 | 79,825 | 14,720 | 10,805 | 640 |
| 128 | None | 90,568 | 23,274 | 47,104 | 25,061 | 0 |
| 128 | One | 90,572 | 159,561 | 47,104 | 25,061 | 2,048 |

V2 wins on long unchanged strings. One edit invalidates the whole string in both atlas
copies. The table covers the first upload. The second copy will need its own refresh on
the next submit. Inspect the 16 row uploads in `system/libg2/atlas_upload.c` for a
possible reduction in small transfers.

### GUI · `bench-gui` and `bench-gui-v2`

Same GUI image, BENCH settings and MCP input. Mean edges (maximum) over the last two
logged seconds or four keys. The GUI times drawing after the frame wait. The pixel
measurement covers taking damage and copying the surface, excluding the present wait.

| Work | V1 | V2 compatibility |
| --- | ---: | ---: |
| Idle frame | 2,882 (5,002) | 2,882 (5,005) |
| Scroll one line, 80 × 30 pane | 56,286 (83,633) | 56,208 (83,651) |
| Repaint 128 × 48 cells | 149,368 (149,369) | 149,379 (149,379) |
| Key injection through delivery | 72,883 (139,197) | 73,078 (139,392) |
| 320 × 240 pixel pane, 76,800 bytes per copy | 230,004 (233,724) | 275,555 (278,056) |
| Pixel copies in sample | 116 | 40 |

Text work scarcely changes. The V2 pixel copy alone crosses the one-blank budget.
The V2 driver uploads to staging, then schedules a copy at present. The lower copy
count includes that surrounding frame cadence.

### Emulator · `test-emulator-performance` and `bench-emulator-v2`

Median of three runs per host metric, no debugger. After 360 warm-up blanks, measure
120 one-blank steps (32,000,000 guest edges). Read the V1 scene counter or count V2
scene front-index changes once per blank outside the host timer. V2 skips GFXPANEL,
which still targets V1.

| Metric | V1 | V2 |
| --- | ---: | ---: |
| Duel guest MHz on host | 88.67 | 77.18 |
| Duel p99 host ms per blank | 3.27 | 4.22 |
| Duel scenes in 120 blanks | 115 | 56 |
| Duel scenes/s | 57.5 | 28 |
| Total FRAME_PUBLISHED delta | — | 60 |
| Panel MHz (p99 ms) | 90.41 (3.10) | Skipped |

The host emulates V2 about 13% slower. The guest loses more than half its scene rate.
A separate MCP `video_inspect` at every blank from 360 through 480 found 60 starts
alternating with 60 publications, including four raster-only flips. Scene costs
ranged from 25,799 to 84,828 edges. `soccer_pitch_draw` in
`examples/lisp/robo-soccer/pitch.c` waits for publication immediately after submitting.
V2 then needs another blank to start the next list. This serialization is the first
thing to investigate for the duel. Even the most expensive sampled scene fits one blank.

### Main bus · `bench-bus-idle` and `bench-bus-idle-v2`

The same duel, first the 32 million-edge measurement, then a separate 8 million-edge
trace. Parked edges break runs. The slot counts fit whole transactions inside idle
runs and are upper bounds. See [bus-idle method](bus-idle-2026-11-29.md).

| Metric | V1 | V2 |
| --- | ---: | ---: |
| Duel idle, 120 blanks | 18.45% | 20.18% |
| Of all edges, prefetch / empty | 9.44% / 9.01% | 9.57% / 10.62% |
| Trace idle / parked | 15.56% / 0.00% | 19.82% / 4.33% |
| Idle runs, median / longest edges | 820,680, 1 / 287 | 816,115, 1 / 287 |
| Two-edge slots | 285,822 | 290,210 |
| Three-edge slots | 112,143 | 103,311 |
| Panel idle, 120 blanks | 16.40% | Skipped |

V2's higher idle percentage coexists with fewer three-edge opportunities and fewer
published scenes. These counters describe the CPU bus only. V2 charges a fixed memory
term plus a byte count, and the upload FIFO drains at an idealized rate. There is no
realistic pool contention or SDRAM burst timing here. In particular the upload,
band-store, full-screen bind and redraw figures may be optimistic for hardware.

## Flux · native Graphics V1 and V2 demos

Measured 12 December 2026 at `a7b3eeb97400c3612ebcb300eed8cfca0b90ae61` on the
Apple M5 Max, macOS 26.6.2 arm64, default PGO build. Both machines run the 16 MHz
kernel at 60 Hz. V2 has 512/64/32 KiB input/map/output TRAM and 16 MiB VRAM.
[Boot targets, source and controls](../../examples/graphics/README.md#flux-on-the-two-graphics-devices).

### Same image, native APIs · `bench-flux` and `compare-flux`

Both programs rotate and zoom the same 256 × 256 planet across the entire 640 × 480
screen. V1 tiles it on affine BG1 through LIBGFX. V2 samples it directly with a
one-word LIBG2 pixel program (`TEX.AFF | OUT`) and flips the raster. Both use the
same fixed-point matrix, pivot, palette and wrapping rule. The separate gfxdiff
run compared every composed RGB byte at each publication for a full rotation.
**All 512 frames matched.** Interactive runs also matched across 512 consecutive
blanks aligned at the first visible planet, without the checkpoint barriers.

| Guest measurement | V1 affine | V2 affine | V2 tunnel |
| --- | ---: | ---: | ---: |
| Setup, edges once | 2,252,029 | 1,770,714 | 8,167,501 |
| Transform and submit, mean edges/frame | 3,486 | 15,702 | 15,540 |
| Device edges/frame | 38,912 | 86,143 | 233,273 |
| Device share of a 60 Hz interval | 14.6% | 32.3% | 87.5% |
| Blanks through 120 publications | 120 | 121 | 121 |
| Elapsed edges/frame including waits | 266,667 | 268,888 | 268,888 |

Run `PATH="/usr/bin:$PATH" make bench-flux` for timing and
`PATH="/usr/bin:$PATH" make compare-flux` for equality. Setup spans asset reads,
open, palette, texture preparation and upload, including the initial V2 LOAD.
It excludes launching the task. The bench drains frame zero, then times frames
1–120 with `TimeEdges`. Submit includes matrix or uniform calculation, descriptor
writes and commit. Explicit waits count only in elapsed time. Device duration
comes from V1 RENDER_EDGES or V2 FRAME_COST and overlaps the CPU.

V2 setup was 21% cheaper here. V1 has to rearrange the linear image into tiles.
Once running, V2 charged 4.50× the submission edges and 2.21× the device edges.
The monitor's `--gfx-timeline` at blank 156 attributes 39,400 edges to the ten
affine draws, 4,160 to band stores, 42,496 to memory and 87 to everything else.
V1's background formula charges 512 + 307,200 / 8. The two drawing costs are close.
The V2 memory term alone exceeds V1's whole render charge.

**Wait placement matters.** V1 waits for publication. V2 queues the next frame at
STARTED and waits for PUBLISHED only to drain. The first V2 start after a drain
takes one extra blank. In a temporary control build changing only
`flux_wait(fence, last)` to `flux_wait(fence, true)` in the timed loop, both V2
demos took **240 blanks for 120 frames** with unchanged device costs. This
reproduces the cadence penalty suspected in Robo-Soccer above. It does not
establish how much of the duel's time the game could recover.

### Programmable lookup · `demo-flux-tunnel`

The tunnel is a separate V2 workload. Two 640 × 352 byte maps hold angle and
logarithmic depth. Each pixel adds roll and travel, uses the resulting pair to
fetch a wall texel with `TEX.REG`, and selects a fog bank from the original depth.
The seven-word program changes only two uniform values per frame. V1 can change
an affine transform by scanline, but cannot feed two per-pixel fetch results back
as the next sample coordinates. Software rasterization or precomputed frames
would be different workloads.

The maps and 32 KiB wall consume 472 KiB of input TRAM. At 640 × 352 the timeline
charges 197,856 edges for eight draws, 3,072 for band stores, 32,256 for memory
and 89 for the remaining work. That leaves about 33,394 edges per interval.
The two maps alone would take 600 KiB at 640 × 480. All V2 results assume the
model's VRAM rate and latency allowance. Shared-pool contention and SDRAM bursts
could reduce that margin or increase setup time.

## Robo-Soccer · waiting for start on native V2

Measured 13 December 2026 on `codex/graphics-v2-benchmarks` at `66c3c083`
plus the [native duel](../../examples/lisp/robo-soccer/README.md#native-graphics-v2)
change (renderer blob `47955a01`). Apple M5 Max, macOS 26.6.2 arm64, 16 MHz
guest, 60 Hz display. V2 uses 512/64/32 KiB TRAM and 16 MiB VRAM.

### Same match · `test-emulator-performance` and `bench-duel-v2`

The first target supplies the V1 baseline. The second boots three V2 disks
in the order below. Each runs seed 1112 with the same programs, physics, HUD
and music. After 360 warmup blanks, count scene page changes over 120 blanks
(32,000,000 guest edges). A scene can repeat the previous image.

| Renderer | V1 scenes | V2 scenes | V1 scenes/s | V2 scenes/s |
| --- | ---: | ---: | ---: | ---: |
| LIBGFX | 115 | 56 | 57.5 | 28 |
| LIBG2 waiting for PUBLISHED | — | 60 | — | 30 |
| LIBG2 waiting for STARTED | — | 120 | — | 60 |

The two native executables differ at a single byte, the wait event. With
PUBLISHED the CPU misses the next start opportunity. At STARTED the device
has latched the list and the CPU can prepare the next bank while the pixel
processors render. A separate capture from the first pitch swap counted
300 and 600 swaps respectively over 600 refreshes.

The compatibility run published 60 frames, four of them raster only.
[LIBGFX scene admission, item 9](../../spec/abi/libgfx-v3.md) requires
`gfx_scene_submit` to return busy while a frame is in flight. Waking the
caller earlier would still leave it unable to submit. The native renderer
keeps the pitch resident, updates five sprite descriptors and includes
dirty clock, score and action boxes in the same commit as the pitch.
An intermediate STARTED build with separate HUD presents managed 116/120.

In `--gfx-timeline` on `build/bench-soccer-v2.img`, the frame at blank 400
cost 85,548 edges including the HUD. The pitch alone at blank 402 cost
16,030. Both fit within 266,667 edges in the model. Shared CPU/VRAM pool
contention and SDRAM bursts could reduce the margin on hardware.

### Visual comparison · `compare-duel-v2`

The separate comparison advances the replay clock by one physics tick per
iteration. Once each machine settles, `aevum-gfxdiff` compares the composed
RGB images. V1 and native V2 matched at all 601 checkpoints from kickoff
through both five-second halves. The timed builds use the normal game clock.

## V2 fence tracking, scene submission and batch overhead

Measured 13 December 2026 on `codex/graphics-v2-benchmarks`, baseline
`e5713a4b` plus the [scene submission change](../adr/0039-v2-scene-submission.md)
(fence source blob `f44e80bb`, scene source blob `b2c5e3f1`). Apple M5 Max,
macOS 26.6.2 arm64, default PGO build, 16 MHz guest with 60 Hz refresh.
V2 uses 512/64/32 KiB input/map/output TRAM and 16 MiB VRAM. All rates use
guest time. Bus idle includes prefetch slots and empty edges.

### Two consecutive frames

The guest submitted a small fill A, waited for STARTED, submitted a full
1024 × 768 fill B and waited for its start. At blank 2, FRAME_PUBLISHED
already equalled A's start count. The shared code compared against B's
start count instead. Both libraries reported A pending until blank 6.

| Guest observation | Before | After |
| --- | ---: | ---: |
| LIBGFX flush, wait for A returns at blank | 6 | 2 |
| LIBG2 draw list and raw list, same wait | 6 | 2 |
| Wait for B returns at blank | 6 | 6 |
| Free an asset used only by A at B's start, ONCE or REPEAT | BUSY | OK |
| Free B's asset at B's start | BUSY | BUSY |

The fix remembers which active set the new one replaced. Two commits can
merge before starting, so comparing commit numbers alone could release
both sets too early. The integration probes cover both sequences. The
kernel's publication interrupt and the hardware counters were correct.

### Scene cadence · `test-emulator-performance` and `bench-duel-v2`

The seeded duel uses the same 360 warmup and 120 measured blanks as above.
The legacy V2 control still calls `gfx_scene_wait`. Sleeping until vertical
blank freed bus time while preserving that call's publication semantics.
An intermediate experiment waiting for STARTED and accepting a new scene
then, with separate scoreboard updates, gave 110 scene swaps. The combined
raster and scene flip recovered the remaining ten.

| Path | Scenes / 120 blanks | Scenes/s | Bus idle |
| --- | ---: | ---: | ---: |
| V1 LIBGFX | 115 | 57.5 | 85.68% |
| V2 LIBGFX legacy, before fixes | 56 | 28 | 20.20% |
| V2 LIBGFX legacy, sleeping | 56 | 28 | 84.74% |
| V2 LIBGFX `gfx_scene_submit_next` | 120 | 60 | 77.30% |
| V2 LIBG2 serial | 60 | 30 | 89.20% |
| V2 LIBG2 pipelined | 120 | 60 | 85.26% |

`compare-duel-v2` matched V1 at all 601 RGB checkpoints for each pipelined
renderer. The full ROBOLISP and ROBO2 trainers also each produced 120 scene
changes in 120 refreshes after the third generation.

Railball had the same dependency. In MCP, launch `run railball` from the
V2 shell, advance 48 million guest edges, tap Enter and allow a further
16 million edges. Sampling the scene front index for the next 120 blanks
gave 60 changes before opting in and 120 after. Starting the sample three
seconds later covered active play and gave 120 again. FRAME_COST ranged
from 30,757 to 102,618 edges during that sample, with zero commit or upload
refusals. The opening frame waits for publication before reveal.

### Recording cost · `bench-libgfx`

Same mixed frame and shortest-of-five method as above. The V2 control
includes the sleeping wait and corrected fences. The final build reuses
the transfer cost computed when reserving the batch and samples both
outstanding fences together.

| Guest edges | V1 | V2 control | V2 final |
| --- | ---: | ---: | ---: |
| Queue submit, eight copies | 960 | 45,137 | 41,969 |
| Start through submit | 131,147 | 162,427 | 157,148 |
| Start through present | 531,674 | 530,801 | 531,484 |
| Device work | 39,168 | 37,513 | 37,513 |

The CPU reaches present 5,279 edges earlier. Both V2 builds cross two
blanks. The wait absorbs the saving.

### Remaining costs

| Measurement on V2 | Result | Where time goes |
| --- | ---: | --- |
| `bench-gui-v2`, 320 × 240 pixel pane | 275,106 edges/copy | Uploading to staging and recording the copy already exceed one refresh before present |
| `bench-upload-v2`, 1 MiB unlocked | 4,581,291 aligned, 14,572,052 offset by one byte | Packing the unaligned source costs about 3.2× overall |
| `bench-gfx-text-v2`, 128 glyphs | 23,846 unchanged, 160,130 with one edit | One changed glyph triggers 16 row uploads totalling 2,048 bytes to the current atlas copy |

The unchanged and edited strings both cost 25,061 device edges. Profiling
the atlas update and packed uploads is more promising than changing the
pixel program for these cases. The model still omits CPU/VRAM pool
contention and SDRAM bursts, so hardware may have less headroom.

## Graphics V2 pixel processor profile

2026-12-13 · Phase 1 · main `81f770ea` plus the local profiler. Git blobs
`a6e47b32` (C capture), `fa0c487d` (Odin scheduler), `93e9b0a5` (workloads)
and `e0c07d29` (summary).
Run `PATH="/usr/bin:$PATH" make bench-pp-v2`. The C17 model runs a 16 MHz guest with a
60 Hz display, 16 MiB VRAM and one four-lane PP. Oracle TRAM is 512/64/32 KiB and minimum
is 64/16/32 KiB for input, map and **each** output buffer. The [profile guide](../../spec/abi/gfx-profile-v1.md)
defines the counters. The [RTL map](graphics-v2-rtl-map.md) shows what each unit does.

**Start with residency.** The large two-layer scene took 6.80 times as many edges on the
minimum machine. Both runs issued exactly 686,080 PP cycles. Repeated LOADs explain the
entire difference. No frame in this capture saved even 0.4% from a second independent
whole-draw worker under the scheduling assumptions below.

### What ran

The monitor and gfxdiff captured 857 frame starts and 36,467 executed commands without
eviction, including startup, repeated sessions and restarts. `scene` is Stage 7's 17-checkpoint
identity program. `small` and `minimum` run the same 25-checkpoint `scene_small` on the two
configurations. Every checkpoint matched its V1 picture. Numbers after a slash are checkpoints.
An @ gives the starting vblank. Text uses the first session's fourth and fifth submits at each
size, after three warmups. All rows use the oracle unless labelled minimum. C is guest
FRAME_COST in edges. A 60 Hz refresh is about 266,667 edges. This excludes guest submission.

| Workload | C | PP busy / idle cycles | Busy | Lanes | FETCH | ALU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| COPBLIT2 @240 | 129,745 | 0 / 518,980 | 0% | — | — | — |
| LIBG2 TEXT 1, unchanged or edited | 4,503 | 0 / 18,012 | 0% | — | — | — |
| LIBG2 TEXT 40, unchanged or edited | 10,805 | 0 / 43,220 | 0% | — | — | — |
| LIBG2 TEXT 128, unchanged or edited | 25,061 | 0 / 100,244 | 0% | — | — | — |
| scene/2 linear tiles | 200,803 | 307,200 / 496,012 | 38.25% | 100% | 25.00% | 100% |
| scene/3 affine tiles | 243,679 | 460,800 / 513,916 | 47.28% | 100% | 25.00% | 100% |
| scene/5 warm mixed layers | 207,440 | 624,704 / 205,056 | 75.29% | 99.88% | 33.70% | 100% |
| scene/8 128 sprites | 277,411 | 819,528 / 290,116 | 73.86% | 98.60% | 38.47% | 100% |
| scene/9 affine sprites | 222,863 | 685,056 / 206,396 | 76.85% | 99.83% | 34.52% | 100% |
| small/13 large sprites | 369,151 | 686,080 / 790,524 | 46.46% | 100% | 35.58% | 100% |
| minimum/13 streamed | 2,512,051 | 686,080 / 9,362,124 | 6.83% | 100% | 35.58% | 100% |
| Flux affine @156 | 86,143 | 153,600 / 190,972 | 44.58% | 100% | 100% | 100% |
| Flux tunnel @156 | 233,273 | 788,480 / 144,612 | 84.50% | 100% | 42.86% | 100% |
| Robo-Soccer HUD @400 | 85,548 | 13,904 / 328,288 | 4.06% | 99.33% | 94.99% | 100% |
| Robo-Soccer pitch @402 | 16,030 | 13,808 / 50,312 | 21.53% | 99.70% | 95.31% | 100% |

Busy counts charged group cycles. Idle is the residual of 4C. Slot occupancy counts non-NOP
instructions issued, including predicated OUT. Lane use counts active pixels before masking.
These are analytic quantities. COPBLIT2 spent 74,492 command edges on FILL, 34,337 on KEY
and 3,356 on LINE. LIBG2 TEXT uses EXPAND. The HUD frame spent 63,222 edges on FILL and
EXPAND together. A PP change cannot accelerate those commands.

### LOAD and the working set

Sources count distinct VRAM byte addresses in LOADs within the frame. Samples count successful
input + map + ROWTAB bytes, with repeated lane reads. Reuse divides samples by distinct **TRAM**
byte locations, so overwriting the same location can raise this ratio. Reads/LOAD includes
warm data from previous frames. Neither ratio measures a cache hit rate.

| Frame | LOAD bytes | Sources | Samples | Reuse | Reads/LOAD | Charged VRAM bytes | 64 B row lines |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| scene/2 | 34,816 | 34,816 | 921,600 | 225.00 | 26.47 | 342,016 | 5,344 |
| scene/5 | 0 | 0 | 995,731 | 87.24 | — | 307,200 | 4,800 |
| small/11 | 0 | 0 | 986,515 | 93.51 | — | 307,200 | 4,800 |
| minimum/11 | 135,680 | 70,400 | 986,515 | 124.15 | 7.27 | 442,880 | 6,920 |
| small/13 | 67,072 | 67,072 | 1,119,635 | 14.67 | 16.69 | 374,272 | 5,848 |
| minimum/13 | 1,059,840 | 105,216 | 1,119,635 | 28.98 | 1.06 | 1,367,040 | 21,360 |
| minimum/21 | 773,120 | 77,312 | 981,907 | 86.03 | 1.27 | 1,080,320 | 16,880 |
| Flux affine @156 | 0 | 0 | 307,200 | 9.38 | — | 307,200 | 4,800 |
| Flux tunnel @156 | 0 | 0 | 675,840 | 1.42 | — | 225,280 | 3,520 |

Minimum/13 issued 70 LOADs versus two. It touched each VRAM source byte 10.07 times on
average. Of the 2,142,900 extra edges, 2,018,804 (94.2%) are LOAD command charges and
124,096 are the shared byte term. Removing LOAD and its byte term from each leaves 224,461
edges. That is a diagnostic lower bound. The minimum machine cannot simply omit those LOADs.
Checkpoint 21 gives the same pattern, 1,881,753 against 206,133 edges. The current
[transfer charge](../../hardware/devices/gfx2_transfer.c) uses the shared [blitter cost](../../hardware/devices/video_blit.c).
For aligned even-width LOADs that is two edges per byte for source and destination together,
plus eight per row and 33 per command, before C's byte term. Faster DDR alone cannot
remove that charge.

Row lines count only LOAD sources and ENDB destinations. Repeating minimum/13 at 60 Hz
would demand 82.0 MB/s of charged traffic, before scanout, uploads, CPU and other clients.
It already misses that cadence under C. Actual bursts, turnarounds, arbitration and shared
CPU/VRAM contention are absent. Available burst bandwidth remains unknown.

### Independent DRAWs and band costs

Replay gives each worker private state and sufficient ports, issues in order, waits for
intersecting output intervals and drains at transfers and band boundaries. Band range is the
minimum and maximum local command charge, including ENDB and one BANDS edge. The last three
columns describe the two-worker replay. Hazard is time waiting on conflicting writes.
Drain is time waiting at barriers. Residual worker capacity waits were zero in these rows.

| Frame | Bands | Band edges | One worker | Two workers | Hazard | Drain | Parallel |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| scene/2 | 10 | 3,666–8,826 | 200,683 | 200,683 | 39,240 | 39,360 | 0 |
| scene/8 | 10 | 7,505–26,708 | 273,819 | 273,819 | 204,014 | 12,933 | 0 |
| small/13 | 10 | 7,168–20,489 | 368,238 | 368,117 | 164,929 | 10,549 | 101 |
| minimum/13 | 10 | 222,679–236,000 | 2,511,496 | 2,511,375 | 37,058 | 138,778 | 101 |
| Flux affine @156 | 10 | 4,357 | 86,143 | 86,143 | 0 | 39,360 | 0 |
| Flux tunnel @156 | 8 | 9,157–27,397 | 233,273 | 233,273 | 0 | 197,824 | 0 |

Both estimates permit CP state setup during a draw. Compare their difference to isolate
the second worker. Across Robo-Soccer blanks 361–480 the sum fell from 2,199,791 to 2,196,660
edges (0.142%). The largest individual saving across all traces was 60 of 16,011 edges
(0.375%, Robo-Soccer frame 270). Flux has just one draw per band. These traces leave open
splitting one draw across workers, independent queues and cross-band overlap. None of those
is assumed here. The host estimates leave C and the guest untouched.

### What to take to RTL

- **Test a single PP's memory ports first.** With four single-read byte banks chosen by
  address mod 4 and equal addresses broadcast, Flux affine @156 needed 126,772 extra rounds
  over 76,800 FETCH groups, or 2.65 rounds per group. The charge allows two PP cycles per
  group. This candidate mapping needs work. A synchronous port schedule must also handle
  all 76,800 same-word FETCH to ALU dependencies. These port estimates depend on the mapping.
- **Keep the tunnel as the compute stress case.** It issued 394,240 ALU and 168,960 FETCH
  slots. One register-coordinate FETCH makes the whole seven-word program cost two cycles
  per word. Charging each word individually would reduce 788,480 cycles to 450,560 and C to
  148,793 edges if feasible. That sensitivity ignores dependencies and bank conflicts. Keep
  the existing charge until a pipeline demonstrates the timing.
- **Treat half of the ALMs in use as a planning assumption.** No fit report was available.
  Minimum TRAM takes 144 KiB plus 60 KiB for three bank sets before port replication and
  other clients. Oracle TRAM alone takes 640 KiB, above the [553 KiB byte-wide M10K
  budget](../../docs/fpga-and-verification.md). The oracle is a comparison point. Measure ALMs,
  M10Ks, DSPs, timing and burst service on the complete target before committing to PP1.

**Owner decision requested.** Prioritise a host experiment on repeated LOADs with bounded
residency and a single-PP port schedule. Keep explicit residency as the control. Defer a
second array until an independent workload or a split-draw trace shows enough benefit.
No changes to LIBGFX, LIBG2, guest timing, sequencer policy or the hardware contract.

### Refresh and publication during COPBLIT2 startup

2026-12-13 · Same simulator and oracle configuration as Phase 1. Boot the benchmark's
COPBLIT2 image with `--vblanks 80 --save FILE`. Restore that same snapshot with
`--vblanks N` for N from 1 through 4. The monitor's `frames` field counts vertical blanks.

| VBlank | Started | Published | FRAME_COST at observation |
| ---: | ---: | ---: | ---: |
| 80 | 2 | 1 | 399,911 |
| 81 | 2 | 1 | 399,911 |
| 82 | 3 | 2 | 399,911 |
| 83 | 3 | 2 | 399,911 |
| 84 | 4 | 3 | 129,609 |

Each of the two long frames took about 25 ms of simulated work. Blanks 81 and 83
advanced the display clock without publishing. Blanks 82 and 84 each published and
started another frame. This is a short startup interval, with no inference about
steady-state FPS, page flips or physical render time.

### Graphics V2 dispatch independent of refresh

2026-12-13 · Base `81f770ea` with the local two-slot scheduler changes. C simulator,
16 MHz, 60 Hz, oracle TRAM 512/64/32 KiB and 16 MiB VRAM. The startup trace above
records the previous scheduler. Run `PATH="/usr/bin:$PATH" make bench-pp-v2` and
read `build/pp-v2/copblit.jsonl`. The gap is the next start edge minus this start
edge and its charged cost C. The blank count is sampled at dispatch.

| COPBLIT2 start number | Refresh count | Guest start edge | C in edges | Gap to next start |
| ---: | ---: | ---: | ---: | ---: |
| 2 | 77 | 20,773,182 | 399,911 | 0 |
| 3 | 79 | 21,173,093 | 399,911 | 0 |
| 4 | 80 | 21,573,004 | 129,609 | 0 |

Both 25 ms lists handed off immediately between refreshes. A missed refresh repeats
the displayed picture without imposing another refresh boundary on dispatch. A full
presentation latch can still delay final drain. The model lets C elapse while waiting
for a protected page. That overlap is optimistic until measured with real memory
backpressure. These timestamps measure dispatch, not physical throughput.

`PATH="/usr/bin:$PATH" make test-copblit-v2` reported 120 pictures in 121 refreshes
for COPBLIT2 and 120 in 354 for COPBLIT1. The V2 counter now starts after setup
publishes and ends after the last measured publication. Earlier unbracketed counts
include different work. In the LIBG2 `submit_wait` case, 30 short blocking submissions
published in 30 refreshes. The old test allowed 59 to 62. The profiler stayed outside
the regression suite.

## Graphics V2 semi-managed TRAM — demand first, advisory prefetch

2026-12-13 · `81f770ea` plus local two-slot scheduler, profile and replay changes.
Run `PATH="/usr/bin:$PATH" make bench-tram-v2` on the 16 MHz, 60 Hz simulator.
VRAM is 16 MiB. Input/map/output sizes in KiB are 512/64/32 except for `minimum`
at 64/16/32. The [trace and replay method](../../spec/abi/gfx-profile-v1.md#offline-cache-experiment)
keeps the real lists, start edges and pixels fixed. All eight ordinary JSONL profiles
were byte-identical with and without the ordered trace. V1/V2 comparisons matched
at 17 + 25 + 25 checkpoints. Replay covered 868 effect walks and 16 configurations
per walk. Flux Tunnel snapshots at 120 blanks matched byte for byte with both
captures off and both on. No guest command encoding, driver, timing or snapshot
changes are required for the experiment.

### What repeated LOADs cost

Minimum checkpoint 13 is frame 17 of the small scene on the minimum machine.
The device charged **2,512,051 edges** including 70 explicit LOADs, 1,059,840
source bytes transferred from 105,216 distinct addresses. The traces begin at
boot. Both caches carry data across frames. This frame issued 794,210 sample
probes (468,785 input bytes and 325,425 map entries). Hit rate counts repeated
lane accesses, so use line fills and bytes to judge traffic.

| Line | Direct fills | Two-way fills | Two-way hit | Two-way bytes | Explicit at same price | Direct edges | Two-way edges | Direct / two-way metadata B |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 32 B | 2,308 | 2,173 | 99.7264% | 69,536 | 621,901 | 252,157 | 250,537 | 3,008 / 3,488 |
| 64 B | 1,157 | 1,091 | 99.8626% | 69,824 | 489,421 | 242,973 | 241,917 | 1,504 / 1,744 |
| 128 B | 582 | 552 | 99.9305% | 70,656 | 423,181 | 238,429 | 237,709 | 752 / 872 |
| 256 B | 295 | 279 | 99.9649% | 71,424 | 390,061 | 236,261 | 235,621 | 376 / 436 |

All estimates here use **8 setup edges plus L/8 per fill**. Keep the original
224,461 non-LOAD edges. Repricing the original copies alone at 128 B gets to
423,181 edges. Demand caching then saves 43.8% against that control. About 92%
of the total projected edge saving comes from changing the transfer charge.
The two-way 128 B case transfers 93.3% fewer bytes than the actual LOADs. It can
fetch fewer bytes than the distinct LOAD footprint through earlier residency
and by skipping unsampled data. The result assumes hits sustain the PP issue rate.

Metadata counts tag, valid and one LRU bit per two-way set for 24-bit byte addresses.
For 128 B direct, 512 input lines need 9 bits each and 128 map lines need 11 each.
This is raw storage. Independent ports, bank replication, fill buffers, arbitration,
comparators and routing require a synthesis trial. No ALM or M10K fit is implied.

### When hints help

Treat the old LOAD source rectangles as optional prefetch requests for the replay.
The two-way control ignores them all. The filtered trial accepts requests only
outside a band loop. A hint never pins a line. All three use identical replacement.

| 128 B two-way, checkpoint 13 | Demand misses | Prefetch fills | Total fill bytes | Projected edges |
| --- | ---: | ---: | ---: | ---: |
| Demand only | 552 | 0 | 70,656 | 237,709 |
| Accept every hint | 12 | 7,850 | 1,006,336 | 413,149 |
| Accept outside bands | 552 | 0 | 70,656 | 237,709 |

Honouring every hint bought a 99.9985% demand hit rate at **14.24×** the traffic.
Flux Tunnel illustrates a useful hint. Loading its 483,328 B at setup moves 90,624
edges off the first draw. Setup and draw go from 4,161 + 323,897 to 94,785 + 233,273.
Total work is unchanged, but the first draw fits a 266,667-edge interval.
The following sums include setup, all intermediate passes and warm frames.

| Workload | Walks | Explicit B | Demand B | Current C | Repriced explicit | Demand | Outside bands | Every hint |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Stage 7 scene | 29 | 255,232 | 16,896 | 5,464,856 | 4,961,510 | 4,916,822 | 4,928,438 | 4,928,438 |
| Small oracle | 31 | 468,480 | 156,032 | 6,018,520 | 5,092,900 | 5,034,316 | 5,050,300 | 5,050,300 |
| Small minimum | 31 | 2,830,848 | 184,064 | 11,132,737 | 5,535,844 | 5,039,572 | 5,100,820 | 5,304,268 |
| COPBLIT2 | 163 | 0 | 0 | 21,535,356 | 21,535,356 | 21,535,356 | 21,535,356 | 21,535,356 |
| LIBG2 TEXT | 32 | 0 | 0 | 412,018 | 412,018 | 412,018 | 412,018 | 412,018 |
| Flux affine | 110 | 32,768 | 32,768 | 9,381,946 | 9,317,913 | 9,317,913 | 9,317,913 | 9,317,913 |
| Flux Tunnel | 86 | 483,328 | 483,328 | 20,637,914 | 19,693,881 | 19,693,881 | 19,693,881 | 19,693,881 |
| Robo-Soccer | 386 | 7,936 | 6,784 | 9,362,267 | 9,345,609 | 9,345,393 | 9,345,609 | 9,345,609 |

### Minimum versus oracle with 128-byte cache lines

On the small scene the minimum configuration came within **0.29% of the oracle's
projected cost with 86.1% less input and map storage**. Both machines ignored
all hints. Sum `cache8` and `traffic` in `build/tram-v2/comparison.csv` for
`line=128`, grouped by case and policy. Each row includes all 31 effect walks
from boot, including setup and intermediate passes. Each fill costs 24 edges.

| Case | Policy | Input + map KiB | Fills | Fill bytes | Projected edges | Above oracle |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `small` (oracle) | Direct or two-way, each | 512 + 64 | 1,219 | 156,032 | 5,034,316 | — |
| `minimum` | Direct | 64 + 16 | 1,826 | 233,728 | 5,048,884 | 0.29% |
| `minimum` | Two-way | 64 + 16 | 1,438 | 184,064 | 5,039,572 | 0.10% |

All three have 5,005,060 edges of common work. The minimum direct cache needs
607 extra fills, so its small timing gap still represents **49.8% more fill
traffic**. Contention could widen that gap. The 496 KiB difference covers
input and map data only. Both machines keep two 32 KiB output band buffers.
Actual FPGA headroom depends on tag storage, ports and bank replication.

### Decision for the next experiment

Prototype **direct-mapped 128 B**, retain 256 B and two-way as comparisons.
On the minimum sequence, 128 B direct costs 5,048,884 edges. Two ways save
9,312 edges (0.18%) but cut traffic from 233,728 to 184,064 B. Moving direct
to 256 B saves 4,864 edges at 249,344 B. With zero setup the smallest lines
win on transferred bytes. With 32 setup edges checkpoint 13 takes 307,549
edges at 32 B direct and 243,341 at 256 B direct. The best physical choice
depends on burst service, port demand and timing closure.

Give demand priority and try optional setup prefetch. Measure tag lookup and
fill arbitration against a burst-capable explicit LOAD path before fixing an
ISA or committing FPGA resources. Replay serialises fills, assumes free hits
and omits CPU, scanout and DDR contention. It preserves old query order and
does not test a new VRAM-backed descriptor implementation or predict FPS.

## Existing programs after the V2 scheduler change

2026-12-13 · Same local build based on `81f770ea`, V1 and oracle V2, 16 MHz guest,
60 Hz. Normal guest execution with explicit TRAM. No cache projection or trace
capture. Run `PATH="/usr/bin:$PATH" make bench-libgfx bench-duel-v2 bench-flux bench-gui bench-gui-v2 bench-gfx-text-v2 test-copblit-v2`.
V1 duel counts come from `test-emulator-performance` in the full suite.

| Guest workload | V1 | V2 |
| --- | ---: | ---: |
| Mixed LIBGFX frame including present, edges | 531,674 | 264,870 |
| Mixed LIBGFX before present, edges | 129,516 | 157,021 |
| COPBLIT, refreshes for 120 pictures | 354 | 121 |
| Flux affine, refreshes for 120 publications | 120 | 120 |
| Flux affine, submit / device edges | 3,486 / 38,912 | 18,731 / 86,143 |
| Flux Tunnel, refreshes for 120 publications | — | 120 |
| Robo-Soccer LIBGFX, scenes in 120 refreshes | 115 | 120 |
| GUI scroll, mean edges | 56,285 | 55,993 |
| GUI 320 × 240 pixel pane, mean edges / copies in sample | 229,795 / 118 | 275,800 / 60 |
| 128 glyphs unchanged / one edited, V1 call vs LIBG2 submit edges | 90,568 / 90,572 | 24,193 / 160,482 |

The mixed frame wins on the wait at present. The edited LIBG2 text case
uploads 2,048 bytes. On V2 the legacy LIBGFX duel showed 110 scenes and
the serial LIBG2 duel 116 in 120 refreshes.

### Testing the earlier libraries on the current scheduler

`compare-flux` matched all 512 RGB checkpoints. `compare-duel-v2` matched
601 for each of LIBGFX and LIBG2. Repeat with the same guest objects and
V2 executables relinked to libraries rebuilt from `81f770ea`. Replace only
`/BIN/TST/GFXID2` in copies of the comparison disks. All three comparisons
still matched. These checkpoint barriers can conceal timing-dependent bugs.

For cadence, relink the normal `DUEL.o` and `DUEL2.o` in the same way and
replace `/DEMO/DUEL` on copies of the benchmark disks. Use the same current
kernel and V2 emulator for both versions, 360 warmup and 120 measured refreshes.

| Pipelined renderer | Earlier scenes / bus idle | Current scenes / bus idle |
| --- | ---: | ---: |
| LIBGFX | 120 / 77.31% | 120 / 17.61% |
| LIBG2 | 120 / 85.27% | 120 / 16.80% |

Investigate repeated STARTED and slot polling with TaskYield. The idle drop
tracks the library build. The measurements do not isolate a specific function.
Keep publication fences independent of start. An older driver can infer early
publication from a successor start. Relink V2 programs for the corrected waits.
Public library calls and record layouts remain unchanged. The scheduler adds
PUBLISHED_COMMIT and changes pending-slot semantics. The cache experiment
adds only host observation and offline replay.

## V2 Robo-Soccer bus idle and STARTED waits

2026-12-13 · Local scheduler build based on `81f770ea`, oracle V2, explicit TRAM,
16 MHz guest, 60 Hz. `PATH="/usr/bin:$PATH" make bench-duel-waits-v2` profiles
the four duel disks. After 360 warmup refreshes, step all 32,000,000 edges
of the next 120 refreshes. Count visible scenes by scene front changes.
For the earlier libraries and the temporary experiment, relink the same game
objects and substitute the executable on copied disks as above. Keep the
current kernel, model and machine sizes fixed.

| Pipelined library | Scenes | CPU bus idle | Edges in interrupt wait | TaskYield calls | WaitFrame calls | GraphicsWait calls |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| LIBGFX earlier | 120 | 77.31% | 22,993,114 | 718 | 120 | 0 |
| LIBGFX before fix | 120 | 17.61% | 0 | 23,841 | 0 | 0 |
| LIBGFX experimental | 120 | 77.35% | 23,005,412 | 720 | 0 | 120 |
| LIBG2 earlier | 120 | 85.27% | 26,040,690 | 480 | 120 | 0 |
| LIBG2 before fix | 120 | 16.80% | 0 | 20,152 | 0 | 0 |
| LIBG2 experimental | 120 | 82.79% | 25,101,739 | 459 | 0 | 120 |

Before the fix the legacy LIBGFX and serial LIBG2 controls gave 110 scenes at
76.40% idle and 116 at 82.99%. The normal batched benchmark reproduced
both experimental idle percentages and scene counts. In separate RGB
comparisons each experimental renderer matched V1 at all 601 checkpoints.

### Where the extra work goes

Classify the device before each edge. `Pending_Drain` means the next list
is validated and pending, the renderer is RUNNING with zero remaining
charged edges, and the preceding picture still occupies the presentation
latch. `Pending_Work` has charged work left. Validation takes its own bucket.
Count CPU busy edges as the complement of idle (empty plus prefetch).
Sample interrupt wait after each edge. Count native dispatches to the three
kernel exports system-wide and completed guest CPU reads of `GFX_STATUS`
and `FRAME_COMMIT`. Host peeks incur no guest transactions.

| Pipelined library before fix | Pending_Drain edges | Busy in that state | TaskYield in that state | Status / stamp reads in that state |
| --- | ---: | ---: | ---: | ---: |
| LIBGFX | 23,761,310 | 19,725,997 | 22,992 (96.4%) | 23,134 / 23,014 |
| LIBG2 | 26,753,916 | 22,478,219 | 19,584 (97.2%) | 19,720 / 19,716 |

Against the earlier libraries, total busy edges increased by 19.10M and
21.91M respectively. Within `Pending_Drain` alone the increases were
19.13M and 21.41M. Both programs spent only 614,400 edges validating.
Each pending STARTED poll yields, leaving the caller runnable. The scheduler
can immediately run it again. Before the fix the guests executed 9.03M and 9.38M
native instructions in `Pending_Drain`, including repeated scheduling and
polling. These figures measure CPU bus availability. Shared DDR contention
and burst service remain unmodelled.

### Temporary wait experiment

Change only the STARTED wait paths in `gfx2_wait` and `g2_frame_wait`
in isolated library builds. Read `FRAME_PUBLISHED` before polling the fence.
When the fence is still pending and validation has settled, check whether
`FRAME_STARTED - saved_published == 2` using unsigned 32-bit arithmetic.
At that depth one picture occupies the latch and another is in the renderer.
A third start needs a publication first. Call `GraphicsWait(saved_published)`
and recheck the original fence on wake. The kernel compares under lock so
a publication during the poll causes an immediate return. Otherwise keep
the existing yield path. Slot waits and the device scheduler stay unchanged.

This saved about 159,313 and 175,969 busy edges per scene respectively.
Keep STARTED independent of VBlank whenever the renderer can make progress.
The experiment uses the existing ABI and needs no cost prediction. Before
adopting it, test finite deadlines, disabled interrupts, ownership changes,
counter wrap and starts between refreshes. The experimental libraries are
outside the source tree.

### Implemented STARTED wait

2026-12-13 · Same local V2 build and sample. Rerun with
`PATH="/usr/bin:$PATH" make bench-duel-waits-v2 compare-duel-v2`.
The production libraries sample both counters **before** polling the fence.
This prevents a newly started target from being counted as an obstacle to
its own start. They check source 10 before sleeping and recheck access on
wake. LIBGFX falls back to yielding if the kernel lacks GraphicsWait.

| Pipelined library | Bus idle before → after | TaskYield before → after | GraphicsWait calls | Busy edges saved per scene | Scenes / refreshes |
| --- | ---: | ---: | ---: | ---: | ---: |
| LIBGFX | 17.61% → 77.22% | 23,841 → 720 | 120 | 158,967 | 120 / 120 |
| LIBG2 | 16.80% → 82.71% | 20,152 → 459 | 120 | 175,765 | 120 / 120 |

Neither renderer yielded in `Pending_Drain`. Idle time recovered without
changing the presentation cadence. Both matched V1 at all 601 RGB checkpoints.
The legacy LIBGFX control showed 110 scenes at 76.33% idle and serial LIBG2
showed 116 at 82.96%. No new ABI, device state or predictive cost check is
needed. Relink programs to pick up the library change.

## Stage 7 LIBGFX on both devices

Measured 13 December 2026 on Apple M5 Max, macOS 26.6.2 arm64, Odin
`dev-2026-06:285f6d87b`, default PGO build. The three builds are the last Stage 6
commit `9d829aa3`, main `81f770ea` (PR #64) and the Task 13 tree on `c6828ad9`
(residency blob `a9feb7c1`, scene probe `719cb62e`). The first two were clean archives.
Run each target separately from the root with `PATH="/usr/bin:$PATH"`. The guest runs
at 16 MHz with 60 blanks per second. A blank spans about 266,667 edges.

### Emulator, text and GUI

`make test-emulator-performance` on V1 and `make bench-emulator-v2` on the V2 oracle
(512/64/32 KiB input/map/output, 16 MiB VRAM) measure 120 blanks after warmup.
Each cell gives emulated MHz and p99 host milliseconds per blank from one run.
The static panel measures the loop after the draw. Its drawing cost is separate below.

| Workload | Before Stage 7 | Main | Task 13 |
| --- | ---: | ---: | ---: |
| V1 Robo-Soccer | 86.14 / 3.76 | 357.89 / 1.85 | 372.42 / 1.80 |
| V1 1024 × 768 panel | 86.58 / 3.71 | 87.06 / 3.47 | 90.46 / 3.26 |
| V2 Robo-Soccer | No driver | 148.60 / 3.67 | 101.83 / 4.39 |
| V2 1024 × 768 panel | No driver | Skipped | 78.39 / 4.03 |

The Stage 6 V2 run failed during warmup. Main measured only the duel. Both V2 runs
of the duel published 120 scenes in 120 blanks. Bus idle fell from 77.30% to 59.13%
while the host ran slower. Task 13 includes the cost of keeping a recoverable scene in
RAM. These builds also differ in scene sharing and Copper, so the comparison cannot
isolate one cause. On V1, scene counts were 116, 115 and 116 respectively. The large
host throughput change since Stage 6 coincides with the guest spending more time idle
(18.17%, 85.69%, 86.19%). The game and wait paths changed across those revisions.

Guest edges on V1 from `make bench-gfx-text` (40 glyphs) and `make bench-gui`
(mean per event or frame). No host or guest speed is a pass condition.

| Work | Before Stage 7 | Main | Task 13 |
| --- | ---: | ---: | ---: |
| Transparent text | 32,725 | 32,771 | 32,826 |
| Opaque text | 32,730 | 32,774 | 32,830 |
| Cold text | 51,781 | 51,593 | 51,648 |
| Opaque XOR text | 49,794 | 49,838 | 49,893 |
| Idle pane | 2,880 | 2,882 | 2,882 |
| Scrolling text pane | 62,952 | 56,284 | 57,221 |
| Full text repaint | 149,333 | 149,369 | 149,489 |
| Key to focused console | 72,840 | 72,883 | 72,779 |
| 320 × 240 pixel copy | 229,715 | 230,047 | 229,884 |

The V1 step probe reported batch `1500 5625 4630 1708 3439` and raster copy
`1501 3775 3199 3660 3272`. Every entry is at or below the handover baseline.

### Frame costs and streamed submission

`make bench-libgfx-scenes` reads `gfx_frame_status` in separate guest builds of the
same panel and duel. The panel's published frame cost **1,044,681 edges**. The duel's
first scene cost **112,359 edges**. The next 120 ranged from **25,799 to 84,684**,
sampled at STARTED. These are device costs. The emulator runs above omit the probes.

The scene probe warms each 640 × 480 scene once. Each cell gives elapsed guest edges
inside `gfx_scene_submit`, then device edges for the submitted frame. Unsigned
differences of `TimeEdges()` cover these intervals even across low-word wrap. Timer 0
would reload every 160,000 edges. The final publication wait is measured separately.

| Scene | Oracle, resident | Minimum 64/16/32 KiB |
| --- | ---: | ---: |
| Two layers | 101,467 / 165,235 | 101,467 / 165,235 resident |
| Plus 16 sprites, shared tiles | 112,017 / 166,913 | 156,637 / 178,613 streamed |
| Plus 128 sprites, shared tiles | 149,496 / 194,945 | 240,677 / 228,725 streamed |
| Two layers and 22 disjoint sprite runs | 315,644 / 167,537 | 745,735 / 418,007 streamed |

The last case fills all 26 transfer slots. Its streamed submit alone spans about
2.8 refresh intervals. This exercises the row splitting limit without claiming a
worst-case bound. The driver caches the machine's fixed TRAM sizes for repeated fit
checks. On larger machines, reclaiming space for a sprite no longer evicts backgrounds
above its address range. The oracle test checks the next background frame costs the
same as a warm one.

### Why thirty loads can take ten blanks

With 30 disjoint sprite rows at 320 × 240, the driver can issue 26 loads in the
first frame. After publication it plans the scene again and issues the other four.
On the minimum machine a cold submit just after a blank took 2,036,412 edges and
crossed seven blanks, followed by two more to publication. Starting 160,000 edges
later crossed eight plus two. Both cases started exactly two frames. Reusing all
30 rows took one frame and three blanks. The original residency test with clock
reads around its submit and wait also measured seven plus two on this build.

To separate the work, the probe repeats the uploads and masks interrupts for the
first admission. The driver issues a load-only frame and returns BUSY. The probe
then enables interrupts, waits for that frame and retries. Initial planning and
issue took 991,604 edges, the first wait 342,556, retry 701,090 and the final wait
365,082. The load and scene device costs were only 19,374 and 29,738. Most elapsed
time went into CPU work listing, placing and revisiting the runs. The exact blank
count depends on arrival phase and the existing residency table. On the oracle the
cold run after the resident 26-extent case took 17 blanks.

### LIBGFX bitmap uploads

The same target measures `gfx_bitmap_upload` on minimum V2 with a reusable 64 KiB
bitmap. Each 1 MiB sample starts a fresh session so all payloads fit its hold log.
Times include the RAM copy for replay. The offset is in the source buffer.

| Bytes | Aligned edges/byte | Offset one edges/byte |
| ---: | ---: | ---: |
| 1,024 | 9.1875 | 18.6338 |
| 65,536 | 6.4767 | 16.0371 |
| 1,048,576 | 6.4800 | 16.0461 |

## LIBSCENE and hand-written V2 lists

The original measurements below are from `ab2e7821`. See the
[bulk update results](#bulk-sprite-moves-and-libg2-surface-tracking) for the current paths.

13 December 2026. Run `PATH="/usr/bin:$PATH" make bench-libscene` on the V2 reference
machine with 64/16/32 KiB input/map/output TRAM and 16 MiB VRAM. The
[guest](../../tests/benchmarks/libscene/main.c) draws two wrapping 32 × 32 maps
and sixteen 16 × 16 sprites. The opaque bottom layer writes the entire raster
with a one-word TILE/OUT program. The upper layer and sprites key out zero.
The maps and eight 4 bpp tiles stay resident. Output uses 10 bands of up to
51 rows at 640 × 480 and 24 bands of 32 rows at 1024 × 768.

Three paths draw the same frames, each using the release LIBG2 guards and commit.

- **emit** reinstalls the [hand-written list](../../tests/benchmarks/libscene/raw.c),
  surfaces, programs, uniforms and all sprites each frame. The opcodes are already
  encoded. This measures the cost of resending them, without compiling a new program
  or reloading art.
- **raw** installs that list once and patches just the scroll and position words.
- **scene** uses [LIBSCENE](../../spec/abi/libscene-v1.md) to compile once, track
  edits and send a batch of changed words. Both cached paths use `g2_raw_patch`.

After a warm frame each row measures 120 submissions. Static leaves everything
unchanged. Both moving cases scroll the layers by one and three pixels per frame
and move either one or all sprites right by one pixel. Guest edges measure
`TimeEdges` around edits and submission including the commit copy window. They
exclude motion calculation, setup, the explicit fence waits and status reads.
Device edges are mean FRAME_COST at STARTED. The two timelines overlap.

| Raster | Moving sprites | Guest emit | Guest raw | Guest scene | Scene peak | Device, all paths |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 0 | 66,776 | 12,937 | 13,113 | 13,113 | 108,149 |
| 640 × 480 | 1 | 66,776 | 14,566 | 15,783 | 15,783 | 108,155 |
| 640 × 480 | 16 | 66,776 | 18,012 | 26,133 | 27,222 | 108,165 |
| 1024 × 768 | 0 | 66,776 | 12,937 | 13,113 | 13,113 | 262,935 |
| 1024 × 768 | 1 | 66,776 | 14,566 | 15,783 | 15,783 | 262,941 |
| 1024 × 768 | 16 | 66,776 | 18,012 | 26,133 | 27,222 | 262,955 |

Every row sustained 120 starts in 120 vertical blanks, with a publication
wait at the end. At 16 MHz and 60 Hz, the larger raster has about 3,712
device edges (1.4%) left per frame with all sprites moving. The smaller
one has 158,502. The 1024 result depends on the opaque base, small sprites,
resident maps and pipelining. A background clear or another full layer
can cost more than the remaining budget. These are simulated guest timings.
Physical memory stalls and host real-time throughput require separate measurements.

At either size LIBSCENE saves 60.9% of guest submission time over full
re-emission with all sprites moving. The specialized raw loop saves another
8,121 edges per frame over the individual checked setters and edit tracking.
A static LIBSCENE frame adds 176 edges over cached raw. The common commit
cost remains even with zero changes.

Setup covers opening the session, staging and loading the art, publication
waits and installing the initial list and sprites. It excludes palette writes.
It took about 1.21 million guest edges for LIBSCENE and 1.16 million for
the hand-written paths. The wait depends on the starting phase of the raster.

`make test-libscene` runs all three paths with four frames per phase. At each
of the 18 checkpoints it compares every published RGB pixel against a separate
[software reference](../../tests/benchmarks/libscene/run.py). The test also
checks rejection of invalid patches, capacity errors, clipping, palette banks,
flips, negative scrolling, coalesced moves, replacement and hiding.

### Bulk sprite moves and LIBG2 surface tracking

13 December 2026. `PATH="/usr/bin:$PATH" make bench-libscene` now measures four
paths on the same fixture and timing boundaries as above. **Bulk** packs the
positions inside the timed section and passes one array to `scene_move_many`.
**Scalar** calls `scene_move` once per moving sprite. Both use the same
queue and two individual scroll calls when moving. **Raw** patches the cached
hand-written list. **Emit** resends it. The table gives mean guest submission
edges and mean device edges over 120 frames.

| Raster | Moving sprites | Raw | Scalar | Bulk | Emit | Device, all paths |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 0 | 8,394 | 8,563 | 8,563 | 62,734 | 108,149 |
| 640 × 480 | 1 | 9,925 | 11,174 | 11,137 | 62,735 | 108,155 |
| 640 × 480 | 16 | 12,909 | 21,272 | 15,277 | 62,735 | 108,165 |
| 1024 × 768 | 0 | 8,394 | 8,563 | 8,563 | 62,734 | 262,935 |
| 1024 × 768 | 1 | 9,925 | 11,174 | 11,137 | 62,735 | 262,941 |
| 1024 × 768 | 16 | 12,909 | 21,272 | 15,277 | 62,735 | 262,955 |

With all 16 moving, bulk saves 5,995 guest edges (28.2%) over scalar on
the same LIBG2 build and peaks at 15,413. It costs 2,368 more than cached
raw, or 0.89% of a 60 Hz frame interval. For one sprite the difference
between the two LIBSCENE paths is just 37 edges. All four paths started
120 frames in 120 blanks with the same device costs. The full-screen
1024 × 768 case still uses 98.6% of the device interval.

To isolate LIBG2, a second run linked the same benchmark and LIBSCENE
objects with `build/libg2.o` from `ab2e7821`. Both resolutions yielded
the following mean guest edges for 16 movers.

| Path | Earlier LIBG2 | Updated LIBG2 |
| --- | ---: | ---: |
| Cached raw | 18,033 | 12,909 |
| Scalar LIBSCENE | 26,397 | 21,272 |
| Bulk LIBSCENE | 20,947 | 15,277 |

A raw commit now shares the surface snapshot between consecutive accepted
lists until a surface slot is written. This removes two table copies on a
typical frame. The patch loop also computes each guarded run length once.
An unchanged cached raw frame fell from 12,958 to 8,394 edges in the
controlled run. The original benchmark above used a different guest binary.

`make test-libscene` compares 24 full published images against the independent
RGB reference and checks that 16 bulk moves cost less than 16 scalar calls.
`make test-libg2` checks that prior and current assets remain protected
when a reused snapshot is replaced, including after a repeating list.

## Managed LIBSCENE v2 and cached raw lists

13 December 2026. Run `PATH="/usr/bin:$PATH" make bench-scene2` on the
minimum V2. The [fixture](../../tests/benchmarks/libscene/fixture.c) times
the same two resident maps and 16 sprites through the [managed stack](../../spec/abi/libgfxcore-v1.md)
and the [raw list](../../tests/benchmarks/libscene/raw.c). A moving frame
updates both scrolls and a packed range of positions. An unchanged frame
edits neither. Warm the pipeline once before each 120-frame phase.

Each guest interval covers edits, recording and submission through commit
acceptance. The world simulation and waits for STARTED and PUBLISHED fall
outside it. Device edges come from FRAME_COST after STARTED. Both paths use
the same measurement code in this run. This changes the guest binary and
slightly shifts the raw baseline relative to earlier measurements.

| Raster | Movers | Raw guest mean | Managed guest mean | Managed guest peak | Raw device mean | Managed device mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 0 | 8,404 | 49,908 | 50,997 | 108,149 | 108,357 |
| 640 × 480 | 1 | 9,951 | 53,886 | 54,976 | 108,155 | 108,363 |
| 640 × 480 | 16 | 12,901 | 84,016 | 84,562 | 108,165 | 108,373 |
| 1024 × 768 | 0 | 8,404 | 51,777 | 52,867 | 262,935 | 263,451 |
| 1024 × 768 | 1 | 9,951 | 55,755 | 56,844 | 262,941 | 263,457 |
| 1024 × 768 | 16 | 12,901 | 86,243 | 86,789 | 262,955 | 263,471 |

All 12 phases took 120 blanks apiece. The runner compared every published
pixel at the end of each phase to an independent RGB reference. The raw
list binds three surfaces once before BANDS. Managed draws re-establish
five surface bindings per band and load one additional uniform per layer.
This adds `22 × bands − 12` device edges, or 208 and 516 respectively.
With 16 movers the managed guest takes 6.51 and 6.68 times the raw CPU
interval. Dirty sprite records and changed-word submission limit bank
writes. The CPU still records and budgets each contribution each frame.

### Scene submission profile

13 December 2026, before the [compiled list changes](#compiled-core-lists).
Run `PATH="/usr/bin:$PATH" make profile-scene2` to profile the current build. The
[profiler](../../tests/benchmarks/libscene/phases.py) uses the existing
guest binaries and simulator dispatch breakpoints. It resolves the loaded
task entry and ELF symbols, skips setup and each warm-up, and measures
120 frames per row. Each interval starts at a named function entry and
ends at the next marker. It includes callees, intervening caller work,
stalls and interrupts. Repeated phases are summed. The totals between
`TimeEdges` shim entries match the guest's integer means in all 12 cases.

| Raster | Movers | Standalone bulk | Managed | Extra guest edges |
| --- | ---: | ---: | ---: | ---: |
| 640 × 480 | 0 | 8,573 | 49,908 | 41,335 |
| 640 × 480 | 1 | 11,166 | 53,886 | 42,720 |
| 640 × 480 | 16 | 15,272 | 84,016 | 68,744 |
| 1024 × 768 | 0 | 8,573 | 51,777 | 43,204 |
| 1024 × 768 | 1 | 11,166 | 55,755 | 44,589 |
| 1024 × 768 | 16 | 15,272 | 86,243 | 70,971 |

Managed phases in mean guest edges per frame, rounded independently.

| Phase | 640 unchanged | 640 moving 16 | 1024 unchanged | 1024 moving 16 |
| --- | ---: | ---: | ---: | ---: |
| Entry, scrolls and packed XY edits | 176 | 4,754 | 176 | 4,754 |
| Frame begin and scene setup through first `gc_ready` | 6,568 | 6,568 | 6,561 | 6,561 |
| Binding checks and draw setup from `gc_ready` | 5,020 | 5,020 | 5,020 | 5,020 |
| Emit surfaces, programs and uniforms | 13,905 | 13,905 | 14,450 | 13,905 |
| Tile rectangles, band costs and transition to next draw | 5,680 | 5,681 | 7,012 | 7,556 |
| Sprite clipping and cost accounting | 444 | 15,847 | 444 | 16,204 |
| Reserve sprite range and finish recording | 1,130 | 1,130 | 1,130 | 1,130 |
| Submit checks, compare list, surfaces and ordinary descriptors | 7,379 | 7,503 | 7,379 | 7,503 |
| Prepare sprite descriptors | 317 | 11,853 | 317 | 12,398 |
| Flush queued patches | 47 | 2,514 | 47 | 1,970 |
| Driver commit through entry to retirement | 7,914 | 7,914 | 7,914 | 7,914 |
| Retirement and return | 1,328 | 1,328 | 1,328 | 1,328 |

The unchanged-frame gap already accounts for 60% of the 640 moving
gap. [Standalone LIBSCENE](../../system/libscene/scene.c) keeps the
compiled list and queues word-zero patches. The [managed recorder](../../system/libscene2/render.c)
walks both tile layers and the sprite binding again on every frame.
It [emits state](../../system/libgfxcore/state.c) into a new draft before
the backend compares that draft with the installed bank. A second trace
at the G2 driver entries saw zero list writes and zero whole-slot writes
in every measured frame. Moving frames sent one patch batch of 3 or 18
words including both scrolls. Unchanged frames sent none.

Compare one and 16 movers to keep both scrolls active. At 640 each
additional mover takes about 2,009 guest edges in the managed path and
274 in the standalone path. Of the managed increment, 964 go to
[clipping and recomputing per-band costs](../../system/libgfxcore/bands.c)
and 721 to [copying and comparing a four-word record](../../system/libgfxcore/backend.c).
Only XY changed. The two phases account for 84% of the increment at 640
and 86% at 1024. Cost accounting runs during recording even when the
caller never asks for `core_measure`.

The first optimization to test is reuse of a prepared scene when the
target, resource versions, bindings and slot layout remain valid. For
position-only edits, track the dirty word and reuse a cost only when
clipping, covered four-pixel groups and per-band row counts still give
the same charge. Keep the general recorder for changed layouts and mixed
frames. These are candidates for measurement.

### Compiled CORE lists

13 December 2026. The [managed guest](../../tests/benchmarks/libscene/managed/main.c)
now offers two paths. `core` records the scene each frame. `list` calls
[`core_compile`](../../spec/abi/libgfxcore-v1.md#optional-compiled-lists)
in setup, discards the original draft and passes the resulting CoreList
to `core_submit_list` each frame. Both use the same edits and driver.
The ordinary path also benefits from faster bulk updates and single-word
position patches. These numbers supersede the earlier managed timing.

Run `PATH="/usr/bin:$PATH" make bench-scene2 profile-scene2`. Mean guest
edges include position packing, scroll edits, submission and commit settlement.
Setup and waiting for the next free bank are outside the interval.

| Raster | Movers | Cached raw | Standalone bulk | CORE recorder | CORE list | List peak | Device, both CORE paths |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 640 × 480 | 0 | 8,404 | 8,573 | 50,767 | 10,994 | 10,994 | 108,357 |
| 640 × 480 | 1 | 9,951 | 11,166 | 54,261 | 13,428 | 13,430 | 108,363 |
| 640 × 480 | 16 | 12,901 | 15,272 | 75,930 | 19,896 | 21,881 | 108,373 |
| 1024 × 768 | 0 | 8,404 | 8,573 | 52,636 | 10,994 | 10,994 | 263,451 |
| 1024 × 768 | 1 | 9,951 | 11,166 | 56,130 | 13,428 | 13,430 | 263,457 |
| 1024 × 768 | 16 | 12,901 | 15,272 | 77,735 | 19,730 | 21,880 | 263,471 |

Every row ran 120 frames in 120 blanks. All four paths matched the independent
pixel reference after each phase. The managed paths also checked predicted
cost against FRAME_COST at every STARTED fence. Preparing the list added
60,369 and 62,593 guest edges to setup respectively. With 16 movers the
second measured frame has recovered that cost at either resolution.

The 640 list profile with 16 movers attributed 3,402 edges to entry and
edits, 1,728 to list submission setup, 3,945 to updating costs and queuing
patches, 1,970 to flushing them, 8,081 to driver commit and 770 to fence
issuance and return. The previous 84,016-edge managed path spent most
of its time rebuilding static state and processing each dirty record
several times. Direct replay now takes 4,624 more edges than standalone
bulk and retains CORE's resource, cost and fence tracking.

### Mixed frame

`make test-gfxcore` also runs a [different workload](../../tests/graphics/mixed.c).
It combines two maps, one remapped sprite, a glyph mask expanded and loaded
into TRAM, two uniform captures, a two-slot program using eight texture
inputs plus a row table and DST, a panel and ordinary text. One commit
publishes each frame. The guest interval includes recording, `core_measure`
and submission. The test waits for publication between frames and checks
RGB samples, device counters and predictions. It does not measure continuous
frame cadence.

| Raster | First guest | Second guest | Third guest | Device per frame |
| --- | ---: | ---: | ---: | ---: |
| 640 × 480 | 291,603 | 224,375 | 187,227 | 110,159 |
| 1024 × 768 | 295,175 | 228,478 | 189,100 | 266,062 |

The first two frames each uploaded 64 glyph bytes to populate the alternating
atlas copies. The third uploaded zero. `core_measure` matched the device on
all six frames. At 16 MHz the first guest interval exceeds one 60 Hz blank
interval at both sizes. The larger raster leaves about 605 device edges
per interval. CPU and device work can overlap.

## Compiled scene throughput

13 December 2026. Run `PATH="/usr/bin:$PATH" make bench-scene2 profile-scene2 bench-scene2-pp`.
The baseline below includes the main merge at `42c8ecdc` and the local
graphics libraries before this optimisation. Earlier tables used a different
scheduler. Each row measures two scrolling maps and 16 moving sprites over
120 frames. Guest edges cover edits through commit settlement with the bank
already free. Device edges are a separate, overlapping cost.

| Raster | Path | Guest mean before | Guest mean now | Guest peak now | Device mean |
| --- | --- | ---: | ---: | ---: | ---: |
| 640 × 480 | Cached raw | 13,591 | 12,745 | 12,748 | 108,165 |
| 640 × 480 | Standalone bulk | 15,962 | 15,117 | 15,256 | 108,165 |
| 640 × 480 | CORE recorder | 76,672 | 74,945 | 75,488 | 108,373 |
| 640 × 480 | CORE list | 20,649 | 17,496 | 18,389 | 108,373 |
| 1024 × 768 | Cached raw | 13,627 | 12,781 | 14,379 | 262,955 |
| 1024 × 768 | Standalone bulk | 16,008 | 15,143 | 16,750 | 262,955 |
| 1024 × 768 | CORE recorder | 78,695 | 77,078 | 78,395 | 263,471 |
| 1024 × 768 | CORE list | 20,263 | 17,428 | 19,960 | 263,471 |

G2 skips the full slot poll when the previous commit has started and the
working bank is free. The driver can apply up to 13 trailing patches inside
the commit guard. Each span still checks ownership and epoch and writes at
most 16 words. CORE caches the fixed part of the cost and recalculates the
charge for edited sprites. LIBSCENE keeps contiguous position edits together.

Compiled submission saves 15.27% and 13.99% respectively. It costs 2,379 and
2,285 more guest edges than standalone bulk. In the separate 640 profile,
the interval from commit start through settlement still costs about 7,229
edges. Each of the eight runs above published 120 frames in 120 refreshes
with no gaps or refusals, checked independently with FRAME_PUBLISHED.
The final pixels matched the reference for all 24 phases including zero
and one mover. Mean device cost was unchanged in every phase.

### Where the 1024 × 768 frame goes

The [trace benchmark](../../tests/benchmarks/libscene/pp.py) saves
`build/scene2-pp.jsonl`. It skips one warm-up frame and reconciles the next
32 frames against FRAME_COST. At 16 MHz the average 60 Hz interval is
266,666.67 edges. The mean charge was 263,467 and the maximum was 263,485,
leaving 1.19% at the peak.

| Component | Mean device edges |
| --- | ---: |
| Two tile layers | 150,720 |
| Sprite draws | 2,650 |
| Band store commands | 6,912 |
| State and flow | 721 |
| Fixed setup | 4,160 |
| VRAM traffic, 786,432 output bytes | 98,304 |

The assets stayed resident, with zero LOAD bytes. Of the 384 sprite draws
across 24 bands, 360 were empty after clipping. The full-width layers
overlap. The [whole-draw scheduling model](../../spec/abi/gfx-profile-v1.md#host-scheduling-experiment)
gave both one and two workers 261,752.5 edges per frame, with zero edges
of simultaneous execution. Both estimates include command processor overlap.

An ideal doubling of group throughput within tile draws alone would save
73,728 edges per frame and bring the mean to 189,739. This keeps row,
setup, sprite and memory charges fixed. The hypothetical single map port
already needs 147,456 extra service rounds on average. Those rounds are a
port sensitivity metric, outside FRAME_COST. Test map bandwidth alongside
any wider issue experiment. The hardware timing model is unchanged.

## Live managed TRAM against the oracle

13 December 2026. Local branch `codex/graphics-v2-tram` from `2f46d22f`.
I captured the explicit baseline on that revision after correcting the Stage 7
scene checkpoint count to 18. The live runs use the same 16 MHz, 60 Hz C17
machine, 16 MiB VRAM and 32 KiB per output band. Input/map capacity is
64/16 KiB on minimum and 512/64 KiB on oracle. Both use direct-mapped
128-byte lines. Run `PATH="/usr/bin:$PATH" make TRAM_WAYS=1 bench-pp-v2 bench-tram-v2`.
The [earlier replay](#minimum-versus-oracle-with-128-byte-cache-lines) projected
cost from a fixed trace. The [live implementation](../adr/0041-managed-tram.md)
changes FRAME_COST during execution. Measurements stay outside the test gate.

### Same small scene as the earlier replay

Sum all 31 effect walks from boot including setup and intermediate passes.
Both machines matched all 25 V1 image checkpoints. The separate Stage 7
scene matched another 18. Numbers are simulated edges, lower is faster.

| Machine | Explicit baseline | Earlier demand-only replay | Live managed | Change vs explicit | Live fill bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Oracle | 6,018,520 | 5,034,316 | 5,034,488 | −16.35% | 156,416 |
| Minimum | 11,132,737 | 5,048,884 | 5,049,625 | −54.64% | 233,856 |

The minimum result is **0.015% above the earlier direct-cache projection**.
The **live gap is 0.301%**, close to the projected 0.29%. Minimum uses
86.1% less input and map capacity but moves **49.5% more fill bytes**.
Checkpoint 21 has the largest relative gap, 207,689 versus 206,133 edges
(+0.755%). There are no changes to PP issue width or overlap credit.

The demand-only projection reproduces exactly from the fresh trace. Oracle
executes 100 hint decodes and fills 1,222 lines, three more than projected.
Minimum executes 717 hint decodes and fills 1,827 lines, one more than
projected. That explains the entire 172 and 741 extra edges respectively.
A setup hint fills at most one empty slot. Band hints are dropped.

| Checkpoint 13 | Explicit edges | Live edges | Explicit bytes | Live fill bytes |
| --- | ---: | ---: | ---: | ---: |
| Oracle | 369,151 | 236,871 | 67,072 | 66,176 |
| Minimum | 2,512,051 | 238,499 | 1,059,840 | 74,496 |

Minimum now spends 224,461 common edges, 70 hint decodes and 582 × 24
fill edges. This is a 10.53× device speedup for that checkpoint. The
compatibility planner still builds and budgets the hints. LIBG2 users
can bind managed assets without submitting any LOAD.

### Working sets beyond cache capacity

Flux Tunnel uses LIBG2 to bind a 483,328-byte texture and two-field asset
directly. The old guest rejected minimum at open. The new guest runs at
both sizes. Compare the first 60 rendered frames in 180 refreshes, including
cold fills and excluding setup-only lists. Replay alternatives use the same
minimum addresses in the same order. Each fill costs 8 + line bytes / 8.

| Machine and policy | Fills | Fill bytes | Mean simulated edges per draw frame |
| --- | ---: | ---: | ---: |
| Oracle 128 B direct, live | 3,776 | 483,328 | 234,783.4 |
| Minimum 128 B direct, live | 387,712 | 49,627,136 | 388,357.8 |
| Minimum 128 B two-way, replay | 222,877 | 28,528,256 | 322,423.8 |
| Minimum 256 B direct, replay | 354,046 | 90,635,776 | 469,303.7 |
| Minimum 256 B two-way, replay | 111,326 | 28,499,456 | 307,490.3 |

Here minimum costs **65.41% more** than oracle. Two ways at 128 B reduce
traffic by 42.5% on the same trace. Doubling line size alone makes this
case worse. Test associativity and burst service before sizing another PP.
The model gives hits zero latency, grants scratch and managed views independent
capacity and omits DDR arbitration with CPU, uploads and scanout. These
projections give no board timing or ALM guarantee.

COPBLIT2 and LIBG2 TEXT each retain their explicit totals of 21,276,146
and 412,018 edges on this baseline. Neither issues managed samples. The V1 stepped probes match the
existing main results, batch `1500 5625 4630 1708 3439` and raster copy
`1501 3775 3199 3660 3272`. These supersede the original handover figures.
The minimum Tunnel snapshot after 150 refreshes and another 30 after restore
matched the uninterrupted 180-refresh image byte for byte, including warm tags.

## Two-way managed TRAM

13 December 2026. Local changes on `codex/graphics-v2-tram` from `2f46d22f`.
Same 16 MHz C17 model, 60 Hz display, 16 MiB VRAM and 32 KiB output bands
as the [direct baseline](#live-managed-tram-against-the-oracle). Both live
policies use 128-byte lines, 24 simulated edges per charged fill, free hits
and the same advisory setup hints. Minimum has 64/16 KiB input/map, oracle
512/64 KiB. The simulator now defaults to two-way LRU. Reproduce with
`PATH="/usr/bin:$PATH" make bench-pp-v2 bench-tram-v2` and add `TRAM_WAYS=1`
for direct mapping. Both write their results to the same directories.

| Workload and machine | Direct fill bytes | Two-way fill bytes | Direct edges | Two-way edges |
| --- | ---: | ---: | ---: | ---: |
| Small scene minimum, 31 walks | 233,856 | 184,064 | 5,049,625 | 5,040,289 |
| Small scene oracle, 31 walks | 156,416 | 156,416 | 5,034,488 | 5,034,488 |
| Small scene minimum, checkpoint 13 alone | 74,496 | 70,656 | 238,499 | 237,779 |
| Flux Tunnel minimum, first 60 drawn frames, mean edges | 49,627,136 | 28,528,256 | 388,357.8 | 322,423.8 |
| Flux Tunnel oracle, same window and mean | 483,328 | 483,328 | 234,783.4 | 234,783.4 |

Fill bytes are totals. Small scene includes setup. All 25 small checkpoints
at each size and 18 full scene checkpoints matched V1. Minimum is **0.115%**
above oracle overall, down from 0.301%. The worst checkpoint is 21 at
+0.499%. Live two-way matches the 1,438 fills of demand-only replay. Its
717 hint decodes account for all 717 edges above the projected 5,039,572.

Flux Tunnel is a LIBG2 managed workload with no hints. Compare the first
60 frames containing DRAWs, including cold fills. The live minimum matches
the replay's 222,877 fills and 322,423.8 mean edges exactly. Two ways cut
traffic by **42.5%** and cost by **17.0%**. Minimum still costs **37.33%**
more than oracle. Over 180 refreshes from boot the minimum published count
rose from 60 to 72. At publication 60 (refresh 180 direct, 165 two-way),
the monitor RGB exports matched byte for byte. Both policies resumed at
refresh 150 and reached the identical snapshot as their uninterrupted run
at 180. COPBLIT2, TEXT, affine, the full scene and Robo-Soccer had unchanged
totals between policies at oracle size.

The [logical tag budget](graphics-v2-rtl-map.md#tram-cache-prototype-for-one-pp)
rises by 120 bytes on minimum and 864 bytes on oracle. Data capacity stays
fixed. Snapshot words encode recency by position. A physical cache can keep
one replacement bit per pair. Measure tag comparison, RAM packing, access
ports and selection delay in synthesis before choosing a board policy. This
experiment omits DDR arbitration, hit latency and contention with scratch.
It establishes neither ALM use nor achievable clock frequency.

## Native V2 GUI transfers

13 December 2026. Baseline `c2eec74e`. Run
`PATH="/usr/bin:$PATH" make GFX_ORACLE="--graphics v2" bench-gui-v2` for
64/16/32 KiB TRAM and `make bench-gui-v2` for 512/64/32 KiB. The updated
driver returned the same measurements on both. The guest clock is 16 MHz
and the desktop is 1024 × 768 at 60 Hz.

| Guest benchmark | Before | After |
| --- | ---: | ---: |
| Idle, edges per frame | 4,002 | 4,002 |
| FLOOD 80 × 30, edges per drawn frame | 69,550 | 64,206 |
| Forced 128 × 48 text repaint, edges | 176,762 | 163,568 |
| Key to console, edges | 71,924 | 71,924 |
| PAINTER F 320 × 240, edges per copy | 355,960 | 291,106 |
| Copies in the last two guest reports | 40 | 60 |

The copy timer includes damage handling, upload and recording. It ends
before submission and the publication wait. The FLOOD windows include
initial output before the first scroll. In two reports after warmup,
118 scrolling frames averaged 78,371 edges before and 71,371 after.
A scroll of 29 rows now takes ten guarded groups at 80 columns. RAM
rectangles use MOVER and overlapping scrolls keep directional MOVEW.
The remaining guard and descriptor work still costs more than the
compatibility compositor's 64,034 edges per steady scrolling frame.

### Where the pixel deadline went

In a separate fixed window, start PAINTER F with the benchmark command,
allow its 10 million command clocks and another 32 million for warmup,
then capture 32 million clocks with MCP `gfx_profile`. Use the default
V2 sizes. Sample the guest IR every edge and resolve the raw addresses
against the GUI executable's ELF symbols before grouping them. The
following medians include preemption. Device execution overlaps CPU work.

| Measurement | LIBGFX on V2 | Native before | Native after |
| --- | ---: | ---: | ---: |
| Upload API, edges | 298,795 | 344,888 | 280,086 |
| ScreenCopy entry to dispatch, edges | 317,901 | 366,395 | 301,204 |
| Dispatch since previous blank, edges | 60,579 | 107,659 | 42,468 |
| Device list cost, edges | 178,917 | 178,914 | 178,914 |
| Margin to following blank, edges | +27,171 | −19,906 | +45,285 |
| Device starts within budget / total | 56/58 | 0/40 | 59/59 |

Each upload moved 76,800 bytes with 75 block stores costing a total
of 220,875 edges. Direct G2 uploads check source suitability once per
range, down from 150 checks per image. The 75 ownership and epoch guards
remain. The earlier dispatch lets the same device COPY publish one
refresh sooner. Median copy spacing fell from 800,000 to 533,333 edges.
The fixed trace and guest counters have different window boundaries.

## Native V2 GUI text

13 December 2026. Baseline `e515765f`. Build both images and run both
compositors on the V2 machine at 16 MHz with 64/16/32 KiB TRAM.

```sh
PATH="/usr/bin:$PATH" make build/gui.img build/gui-v2.img build/aevum-mcp build/kernel.c32n build/aevum-disk
for image in build/gui.img build/gui-v2.img; do
    GRAPHICS_ARGS="--graphics v2" sh tests/gui/bench.sh build/aevum-mcp build/kernel.c32n build/aevum-disk "$image"
done
```

Both columns include the shared chrome row clear and the replay of
unchanged console shadows. Values are mean guest CPU edges per drawn
frame or per forced repaint, including scheduling during the interval.

| Workload | LIBGFX on V2 | Native V2 | Fewer edges |
| --- | ---: | ---: | ---: |
| 80 × 30 FLOOD, original window | 59,876 | 42,479 | 29.1% |
| 80 × 30 FLOOD, steady scroll | 63,808 | 37,954 | 40.5% |
| Forced repaint with populated 80 × 30 pane | 84,559 | 83,615 | 1.1% |
| Forced 128 × 48 repaint with shell prompt | 117,794 | 105,182 | 10.7% |

The original window includes output before scrolling. The steady window
uses the last two reports after four seconds of `FLOOD 300 1` (118 drawn
frames with LIBGFX and 120 native). Each repaint mean covers two draws.
The small lead on the populated repaint is sensitive to scheduling.

In a separate per-edge guest PC trace, a representative steady frame
spent 29,752 edges in the native `move_rows` loop before this change.
It now spends 3,993 there and 1,838 in `ScrollWidth`. The old loop moved
29 whole rows. With matching trailing cells the new loop moves the
changing columns and the cursor across 28 rows. The former bottom row
is rewritten because it loses its transparent bottom edge.

The native compositor caches the packed title, five bytes of suffix
metadata per possible pane row and the existing ring of converted cells.
Solid rows use guarded FILLW. Repaints still write all visible cells.
Dense lines or different trailing colours can require full-width moves,
so the scrolling reduction depends on the console content.

## PP TRAM banking

13 December 2026, host experiment on `4097b2ac` with grouped capture added locally.
Run `PATH="/usr/bin:$PATH" make bench-banks-v2`. The [host trace](../../spec/abi/gfx-profile-v1.md#optional-grouped-pp-bank-trace-v1)
and [replay](../../tools/bankbench/layout.odin) leave the guest and FRAME_COST unchanged.
The 16 MHz guest uses one four-lane PP array, 16 MiB VRAM, 128-byte lines and two ways.
Oracle input/map sizes are 512/64 KiB. Minimum uses 64/16 KiB. Both use 32 KiB per output band.

**Recommendation for the next simulation.** Compare a split bank with a dedicated fill port
against two read ports sharing the refill duty. The split layout cut read rounds by 25.52%
and came within 1.54% of the minimum observed rounds. Each aligned 64-bit return beat
can place one byte in each of its eight slices. The next question is whether the tag and
routing paths can sustain that schedule within the Cyclone V budget.

### What a round measures

One request here is a group of up to four lanes at one FETCH word accessing one memory.
Only groups with a successful read in that memory enter its mean. TEX and SPR can read
input. TILE can read the map, then input. Collect both separately. Drop duplicate aligned
words within each request and steer bytes to their consumers. Split a map pair straddling
a word. Service time is the largest number of distinct words in any bank, divided by
the number of available read ports and rounded up. No cross-group combining is assumed.

For byte address A, B banks, W bytes per word and tap S, select
`((A / W) XOR (A >> S)) & (B - 1)` with integer division. Omit XOR for tap zero.
The high word bits above the bank selector still address the row. Taps stay below the
minimum cache way boundary and never overlap the bank bits. Coalescing uses complete
addresses. Physical bank select never truncates a system address before decode.

Sweep 1, 2, 4, 8 or 16 banks, 1–16 bytes per word (map ≥2), plain or XOR taps 5–11
and one or two reads per bank. All sizes are powers of two. Limit a stripe to one
128-byte line. These 300 input and 214 map configurations describe physical partitions
of fixed data capacity. Eight input slices can be arranged as four pairs. Neither port
replication nor a change in visible bank count is assumed to be free.

### Input and map results

All 936 recorded starts count, including 708 with input reads. Totals are request-weighted,
including both runs of the small scene and tunnel. The two tunnel runs account for 59.3%
of the 45,029,232 input requests. Read width below is per bank. A retry is any request
taking more than one round. A tap of 6 on eight byte slices means `A[2:0] XOR A[8:6]`.

| Input banks × bits | Tap | Read ports per bank | Mean rounds | Retry | Flux affine | Tunnel oracle | Scene | Soccer |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4 × 8 | — | 1 | 1.408742 | 30.127% | 1.9923 | 1.3680 | 1.1064 | 1.0000 |
| 4 × 32 | — | 1 | 1.516677 | 33.458% | 2.3880 | 1.4012 | 1.2422 | 1.0107 |
| 4 × 8 | 6 | 1 | 1.115704 | 10.858% | 1.2906 | 1.0803 | 1.1441 | 1.0037 |
| 4 × 16 | 7 | 1 | 1.071827 | 7.172% | 1.2591 | 1.0274 | 1.0753 | 1.0021 |
| 4 × 32 | 7 | 1 | 1.044849 | 4.479% | 1.1723 | 1.0190 | 1.0275 | 1.0070 |
| 4 × 64 | 7 | 1 | 1.034250 | 3.420% | 1.1290 | 1.0148 | 1.0251 | 1.0070 |
| 8 × 8 | 6 | 1 | 1.018589 | 1.857% | 1.0344 | 1.0075 | 1.0682 | 1.0021 |
| 4 × 8 | 7 | 2 | 1.000472 | 0.047% | 1.0000 | 1.0005 | 1.0036 | 1.0000 |
| 16 × 8 | 6 | 2 | 1.000000 | 0% | 1.0000 | 1.0000 | 1.0000 | 1.0000 |

Wider words alone made the control worse. Equal low bits repeat down a texture column.
For instance byte offsets 0, 128, 256 and 384 all hit plain bank 0 and reach four
different banks with four byte banks and tap 7. The diagonal 0, 129, 258, 387 does the
reverse. A conflict-free trace cannot guarantee conflict-free programs.

The [previous affine example](#what-to-take-to-rtl) recurs at frame 82, start blank 154
on this build. The control exactly reproduces 203,572 rounds for 76,800 requests,
including 126,772 extra rounds. The split input uses 77,636 and the dual-read input
76,800. At blank 156 the control instead needs 208,936. Treat the animation phase
as part of a comparison.

| Map banks × bits | Tap | Reads per bank | Requests | Extra rounds | Mean rounds |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 × 16 | — | 1 | 9,535,064 | 1,411,842 | 1.148068 |
| 2 × 16 | 7 | 1 | 9,535,064 | 24,636 | 1.002584 |
| 4 × 16 | 6 | 1 | 9,535,064 | 561 | 1.000059 |
| 2 × 16 | — | 2 | 9,535,064 | 0 | 1.000000 |

### Combined read demand and the refill tradeoff

Sum dependent map and input rounds with no overlap between requests. The control pairs
plain four-byte banking with a single map port. Split pairs eight byte slices and four
16-bit map banks, each with tap 6 and one read. Dual pairs four byte banks at tap 7
with two plain 16-bit map banks, all dual-read. Wide-dual changes the input to sixteen
dual-read byte slices at tap 6. The latter reaches the one-round floor on this sample.

| Run | Charged fill bytes | Control rounds | Split | Dual | Wide-dual |
| --- | ---: | ---: | ---: | ---: | ---: |
| Scene | 64,896 | 3,350,855 | 2,902,427 | 2,805,068 | 2,799,640 |
| Small oracle | 156,416 | 4,275,512 | 3,715,814 | 3,594,841 | 3,593,740 |
| Small minimum | 184,064 | 4,275,512 | 3,715,814 | 3,594,841 | 3,593,740 |
| Flux affine | 32,768 | 16,219,115 | 8,420,799 | 8,140,800 | 8,140,800 |
| Flux tunnel oracle | 483,328 | 19,877,840 | 14,639,586 | 14,537,976 | 14,530,560 |
| Flux tunnel minimum | 34,219,136 | 16,641,936 | 12,256,146 | 12,171,344 | 12,165,120 |
| Robo-Soccer | 6,784 | 9,740,696 | 9,751,328 | 9,740,696 | 9,740,696 |
| COPBLIT2 and LIBG2 TEXT | 0 | 0 | 0 | 0 | 0 |
| Pooled | 35,147,392 | 74,381,466 | 55,401,914 | 54,585,566 | 54,564,296 |

At equal clock the split design offers **1.343× read-service throughput** versus
the control. Adding one serial execution round per issued word (101,522,836 words,
including ALU-only words) reduces that sensitivity to **1.121×**. This simple schedule
assumes the ALU can consume the final read on the next cycle. It omits pipeline overlap,
tag lookup, setup, ROWTAB, remap reads, DST, output and DDR time. It cannot predict FPS.
Soccer already uses one round in the control. Splitting costs it 0.11% more reads.

The minimum tunnel issued 72 sampled frames and the oracle 86. Minimum charged fills
on all 72. Oracle charged only the first. On minimum, dual saves 84,802 read rounds
over split but must accommodate 4,277,392 incoming 64-bit beats. If even 2% of those
beats impose one **additional** blocked round on dual relative to split, the read advantage
disappears. This is a crossover calculation. Neither timing nor overlap was measured.
Even split can stall on the requested line or a read/write collision. Test with burst
gaps and conflicting reads before accepting either design. Budget tags, way selection,
bank arbitration, byte steering, RAM packing, ALMs and timing in that comparison.

`build/banks-v2/summary.csv` holds all layouts by workload and `pairs.csv` the totals.
Two complete sweeps gave identical summaries. Sample counts, group counts and control
conflicts reconciled with the existing profiler. All 68 gfxdiff checkpoints matched.
An affine run through blank 158 gave byte-identical guest snapshots, logs and JSONL
with profile alone, ordered trace or grouped trace. No RTL or guest behaviour changed.

## PP bank refill schedules

13 December 2026. Branch `codex/pp-tram-banks` at `bcbdaa17` plus the refill capture and
offline simulator. Run `PATH="/usr/bin:$PATH" make bench-refills-v2`. The same nine cases,
guest configurations and 936 starts as the [banking sweep](#pp-tram-banking) produced
101,522,836 issued words, 54,564,296 active memory stages and 274,589 charged 128-byte fills.
Of those fills, 177 were hints or ROWTAB, 274,244 input and 168 map. The new [trace
format](../../spec/abi/gfx-profile-v1.md#optional-pp-refill-trace-v1) captures the live
model's miss decisions. Each layout receives identical work. No guest timing changes.

**Keep split with early restart as the simulation baseline.** Wide used 0.49% fewer
clocks overall. A clock frequency loss of that size would consume its entire advantage.
The next useful comparison is whether independent groups can hide a synchronous read
stage while preserving forwarding and ordered band writes. No second PP is assumed.

### Port and timing assumptions

- Split uses eight byte slices and four 16-bit map banks, tap 6 for both. Each slice
  supports one read plus one write. The independent write path accepts an aligned
  64-bit beat without consuming a read port.
- Dual uses four byte banks at tap 7 and two plain 16-bit map banks. Each bank has two
  shared ports. One beat occupies both ports of every bank in the selected memory.
- Wide uses four 16-bit banks in each memory, tap 7 input and tap 6 map. It also has two
  shared ports, so a beat leaves one read per bank available. The second read path costs
  extra steering. All selectors are permutations within each aligned beat.
- [Service](../../tools/bankbench/service.odin) uses a common illustrative 100 MHz port
  and PP clock. One 128-byte line can be outstanding. Wait 25 clocks (250 ns), then
  write 16 aligned beats in ascending order. Each beat becomes readable the following
  clock. Blocking waits until all 16 writes complete. Early restart waits until the
  last byte required by the whole request is visible, including any split map entry.
  Subsequent reads to an unfinished line check readiness again. Drain before a new
  miss, at DRAW, DRAWD and LOAD ends, and at frame end. Setup fills are blocking.
- Serial issue orders map before input before one execution clock per word, including
  NOP and DST. A synchronous read returns on the next clock. Extra conflicts issue on
  consecutive available clocks. Registered reads add one clock after the last request
  of each active memory stage. No other group can hide this dependency here.

### Clocks for the PP and its fills

These are replay clocks, excluding other machine and renderer work. Totals pool all
starts rather than weighting programs equally. The minimum tunnel has 72 active starts
versus 86 on the oracle. Compare columns within a row.

| Early restart, 25 clocks to first beat | Split | Dual | Wide |
| --- | ---: | ---: | ---: |
| Scene | 10,250,016 | 10,158,787 | 10,147,235 |
| Small oracle | 13,001,904 | 12,896,911 | 12,879,841 |
| Small minimum | 13,009,477 | 12,905,767 | 12,887,481 |
| Flux affine | 16,571,780 | 16,292,096 | 16,291,783 |
| Flux tunnel oracle | 48,668,363 | 48,597,432 | 48,562,265 |
| Flux tunnel minimum | 49,428,018 | 51,517,441 | 49,355,859 |
| Robo-Soccer | 15,008,036 | 14,998,117 | 14,997,406 |
| COPBLIT2 and LIBG2 TEXT | 0 | 0 | 0 |
| Pooled | **165,937,594** | 167,366,551 | 165,121,870 |

Minimum tunnel accounts for 267,337 input fills. Dual saves 84,802 ideal read clocks
over split but loses 3,830,978 clocks directly to returning beats. Split instead has
651,526 clocks reading concurrently with writes. The pending line must still drain
before another fill. Accounting for those drains, split saves 2,089,423 clocks against
dual. On this trace, early restart without a free read port saves nothing for contiguous
bursts. Wide spends only 16,625 extra clocks in port contention.

| Minimum tunnel sensitivity | Split | Dual | Wide |
| --- | ---: | ---: | ---: |
| Blocking, 25 | 51,602,243 | 51,517,441 | 51,513,459 |
| Early, 10 | 45,417,963 | 47,507,386 | 45,345,804 |
| Early, 25 | 49,428,018 | 51,517,441 | 49,355,859 |
| Early, 60 | 58,784,813 | 60,874,236 | 58,712,654 |
| Early, 25 with gaps | 50,273,992 | 51,600,939 | 50,201,790 |
| Early, variable with gaps | 50,898,381 | 52,225,328 | 50,826,179 |
| Early, 25 with registered reads | 61,465,477 | 63,682,561 | 61,393,318 |

Gaps insert two idle clocks between each four-beat run. Variable wait is a synthetic
stress pattern. For zero-based fill ordinal n in each frame, wait 10 + ((17n + 3) mod 31)
clocks and add 75 every 32nd fill. Across all traces, registering reads changes split
from 165,937,594 to 220,372,139 clocks (+32.8%) with serial issue. Compare clocks and
attainable frequency together before placing registers.

The experiment holds the functional model's lane-order cache decisions fixed while
issuing the recorded requests in word order. It does not recompute LRU in hardware
order or model tag bandwidth, address generation, scratch transfers, remap and band
ports, DDR arbitration, clock crossings, scanout or the memory controller's actual
latency distribution. Keep the results separate from FRAME_COST, delivered FPS and
post-fit figures. No fit or board measurement was made.

The replay reconciles the issued words, barriers and fill bytes of every frame against
the JSONL profile. On the same build, Flux affine snapshots and logs through blank 158
were byte-identical across profile-only, ordered, grouped and refill capture. The two
older binary trace formats still match their earlier captures.

## PP groups in flight

13 December 2026. `codex/pp-tram-banks` at `a7bee818` plus the offline group replay.
Run `PATH="/usr/bin:$PATH" make bench-pp-groups-v2`. The nine cases and configurations
from the [refill benchmark](#pp-bank-refill-schedules) produced 936 frame starts and
34,956,442 four-pixel groups. The one-group control reproduced the split schedule's
elapsed clocks, dependencies, drain and overlap for every frame under all three policies.
All variants replayed 101,522,836 words, 55,401,914 read rounds and 274,589 fills.

**Try two groups for a one-cycle TRAM hit and three for a registered two-cycle hit.**
At equal clock the registered three-group schedule uses 44.44% fewer PP clocks than
registered serial issue, or 26.21% fewer than the original one-cycle serial baseline.
Four groups save a further 0.40% over three with registered reads. Keep one array for
the next experiment. The replay gives no area or throughput measurement for a second.

### Schedule and controls

Each [schedule](../../tools/bankbench/interleave.odin) has a single TRAM launch path,
one four-lane ALU, split input and map banks and one outstanding 128-byte DDR line
with early restart. A bank conflict consumes extra launch rounds. The ALU can retire
one word per clock in issue order while a different group launches a read. A word
without a TRAM read takes one launch slot and can use the ALU that same clock.
Each group waits for its previous word to retire before issuing again.

Ordered 3 rotates three register sets but issues all words of A before starting B.
The other multi-group schedules issue word 0 across adjacent groups, then word 1,
and so on. TILE launches map reads first, then dependent input reads. No command
overlaps the next. The [replay](../../spec/abi/gfx-profile-v1.md#offline-pp-group-replay)
isolates 220,041 groups containing fills or belonging to a draw with ROWTAB reads.
It lets earlier writes finish in the background and waits for requested beats.

| Pooled PP clocks | Serial | Ordered 3 | 2 groups | 3 groups | 4 groups | 8 groups |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| One-cycle hit | 165,937,594 | 153,057,157 | 121,739,853 | 121,737,880 | 121,498,578 | 121,495,245 |
| Two-cycle hit | 220,372,139 | 194,611,240 | 144,447,793 | 122,446,713 | 121,960,432 | 121,946,656 |
| One-cycle hit, variable DDR and gaps | 167,440,495 | 154,560,088 | 123,256,556 | 123,254,523 | 123,010,888 | 123,011,936 |

Totals weight each captured start once. The first two rows use 25 clocks to the first
beat and 16 consecutive 64-bit beats. The third repeats the earlier synthetic jitter
and gap pattern. With three groups, adding a read register costs 708,833 clocks instead
of 54,434,545, hiding 98.70% of the extra latency. Against two groups with one-cycle
reads, three with registered reads need only 0.58% more clocks. Compare fitted clocks
and rerun with DDR latency in real time before choosing between them.

| Two-cycle hit, clocks | Serial | Ordered 3 | 2 groups | 3 groups | 4 groups | Serial / 3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Scene | 13,049,617 | 13,049,617 | 9,501,338 | 8,749,125 | 8,749,193 | 1.49× |
| Small oracle | 16,595,593 | 16,595,593 | 12,085,411 | 11,165,398 | 11,165,823 | 1.49× |
| Small minimum | 16,603,023 | 16,603,023 | 12,093,917 | 11,173,882 | 11,174,854 | 1.49× |
| Flux affine | 24,712,547 | 8,434,066 | 12,415,216 | 8,434,066 | 8,434,066 | 2.93× |
| Flux tunnel oracle | 63,197,158 | 63,197,158 | 41,419,056 | 34,160,596 | 34,153,618 | 1.85× |
| Flux tunnel minimum | 61,465,477 | 61,465,477 | 44,420,868 | 38,747,371 | 38,267,353 | 1.59× |
| Robo-Soccer | 24,748,724 | 15,266,306 | 12,511,987 | 10,016,275 | 10,015,525 | 2.47× |
| COPBLIT2 and LIBG2 TEXT | 0 | 0 | 0 | 0 | 0 | No PP work |

Affine's single-word program gets the full gain from ordered issue. The seven-word
minimum tunnel gains nothing from ordered issue. With three interleaved groups it
still spends 7,060,180 clocks waiting for needed beats and 1,598,751 draining fills,
22.3% of its time. Compare a second outstanding line here before adding more groups.
Changing batch size shifts fill alignment and partial batches, so a larger batch
can occasionally take more clocks.

### What to budget

One extra full copy of [lane state](../../spec/graphics/pixel-processor-v1.md#lane-state)
uses 4 × (8 × 32 + 1 + 2 × 52) = 1,444 bits for registers, predicates and affine
numerators. Adding four active bits, a packed OUT and four enables gives 1,484 bits
per extra group, or 2,968 extra bits for three groups over serial. This illustrative
count excludes coordinates, reply tags, operand and result queues, steering and
ports. Affine state could be derived from shared row seeds. These bits do not predict
ALMs, RAM blocks or fitted frequency.

This is a fixed-trace scheduling estimate. It assumes the controller can isolate misses
in advance, holds replacement decisions fixed despite reordered hits and gives no
overlap credit across miss groups. Tag lookup, forwarding paths, band and REMAP ports,
address setup, SDRAM contention and other renderer work remain unpriced. Test actual
backpressure and same-word forwarding before relying on the gain. No RTL, guest
timing, ABI, snapshot or replay format changed. These ratios apply to PP service only.

## LIBKIT whole glyphs

2026-12-17. CREATE's code view draws about 900 characters of the C starter with
`kit_text`, which wrote each glyph pixel through a clip test. A glyph wholly inside the
clip and the buffer now writes its 16 rows straight; a cut glyph keeps the per-pixel
path, and the `text_cut` LIBKIT probe checks that both draw the same pixels. Measured
from `create studio` in the shell to the first frame with the project tree drawn, on
the V2 desktop: 96M to 112M cycles with the code view before the change (16M-cycle
steps), 48M after and 40M for the placeholder label it replaces (1M-cycle steps). No ISA, ABI or
format changed.

## CREATE keystrokes

2026-12-17. Typing into CREATE's code view lost characters at ordinary rates: with a key
press, its character and the release for each of 12 letters, 4 were lost at 4 characters a
second and 5 at 8. LIBKIT redrew and presented the whole 1024 × 688 window after every event
it handled, and the desktop dropped whatever its 8-word event port could not take. Now the
desktop keeps up to 64 key, character, button and menu words per pixel window in order until
the port drains, and a keystroke in the code view damages only the rows from the caret's old
line to its new one and the status line (`kit_window_scoped`, with up to 4 separate damage
rectangles). Scrolling, a change of line count, Select All, the error line or a change of
syntax colour after the line still redraws the code view; layouts still redraw everything.

Measured on the V2 desktop in `create test`, from pushing a letter's three words to the
letter showing on screen, in 250K-cycle steps, 8 letters typed one at a time into line 10:

| Case | Before | After |
| --- | ---: | ---: |
| Cycles from key to letter shown, mean of 8 | 28,000,000 | 2,437,500 |
| Without damaging the status line (experiment) | | 2,312,500 |
| Letters lost of 12 at 4, 8 and 16 a second | 4, 5, not run | 0, 0, 0 |

The remaining 2.4M cycles are mostly the path through the desktop: the frame that routes the
key, CREATE's 10 ms sleep between steps, the present's reply and the next composed frame.
`make test-create-input` types 12 letters at 6 a second and checks each arrives in order. No
ISA, image or file format changed.

## Desktop menu rebuild

PR #103's System Settings commit made `MenuCheck`, which runs every GUI frame, rebuild the
Desktop menu (its records, label copies and a compare against the shown tree) to notice a new
frame. That per-frame work pushed the desktop's frame just past one refresh, so a flooding
console updated on every other refresh. Frames are only ever added, never renamed or removed,
so `MenuDesktopUpdate` now rebuilds only when the frame count changes.

Measured with `tests/gui/compact_bench.py` on `default.img` (changes per second over 5 s at
60 Hz; guest-clock runs, repeatable to the change):

| Case | Before #103 (22973e49) | After #103 (72917f52) | Fixed |
| --- | ---: | ---: | ---: |
| pointer | 60.0 | 59.8 | 60.0 |
| drag | 29.2 | 29.2 | 29.2 |
| numbers (FLOOD 600 1 in a shell) | 57.8 | 30.0 | 56.2 |
| dense | 29.0 | 28.8 | 29.0 |
| ls and prompt, first move, letter, minimise, restore (ms) | 183, 133, 33, 117, 117 | 167, 133, 33, 117, 117 | 183, 133, 33, 117, 117 |

Bisecting the branch put the halving at a0eefb3c; the commit before it measured 57.8. The
fixed build stays 1.6 changes/s short of the base. Gating the call at its site instead, and
counting menu-bar redraws (fewer than 30 in 11 s, so the bar is not redrawn per frame), did
not move it, so it is not the menu rebuild; the desktop's frame sits at the edge of a refresh,
where small timing shifts decide which refreshes it makes. No ISA, image or file format changed.

## Desktop menu items

Stage 1 of the desktop's bottom-rows work (archive/designs/2026-12-20-desktop-bottom-rows-design.md)
added New Frame and Close Pane to the Desktop menu, and for a while Resume and End items for held
programs, which made the menu depend on more than the frame count. Measured with
`tests/gui/compact_bench.py` on `build/term-off/default.img` against main's GUI (97c7255e), rebuilt
the same way:

| Case | main | Key built in a local and memcmp'd | Close Pane following the focus | Shipped |
| --- | ---: | ---: | ---: | ---: |
| pointer | 60.0 | 60.0 | 60.0 | 60.0 |
| drag | 44.4 | 29.2 | 44.4 | 44.4 |
| numbers | 58.0 | 58.0 | 58.0 | 58.0 |
| dense | 29.4 | 29.4 | 29.4 | 29.4 |
| ls and prompt, first move, letter, minimise, restore (ms) | 167, 117, 33, 100, 117 | 167, 117, 33, 117, 117 | 167, 117, 33, 117, 117 | 167, 117, 33, 100, 117 |

Building a rebuild key (frame count, held list, waiting End/Keep question) in a local, a memset,
field copies and a memcmp, every frame halved the drag rate with no rebuild at all, which a log
line on each rebuild confirmed: the desktop's frame sits at the edge of a refresh. Comparing the
fields in place restored it. A Close Pane disabled with nothing focused rebuilt the menu and redrew
the bar whenever the focus came or went, a refresh on a minimise, so Close Pane stays enabled and,
like `close`, does nothing with nothing focused. The held items were then dropped (no display both
holds and has a menu bar), so the menu is again rebuilt only when the frame count changes, as
before. No ISA, image or file format changed.

## Desktop bottom rows

Stage 2 of the desktop's bottom-rows work (archive/designs/2026-12-20-desktop-bottom-rows-design.md)
removed rows 45 to 47 on the V2 display: the command line became the Run box, messages moved to the
bar, the taskbar's window buttons moved to the System corner, and the panes and wallpaper reach the
foot of the screen. Measured with `tests/gui/compact_bench.py` on `build/term-off/default.img`
against the branch before it (61ed4c0a, the same numbers as main), rebuilt the same way:

| Case | before | first version | shipped |
| --- | ---: | ---: | ---: |
| pointer | 60.0 | 60.0 | 60.0 |
| drag | 44.4 | 38.4 | 44.4 |
| numbers | 58.0 | 59.6 | 59.6 |
| dense | 29.4 | 29.8 | 29.8 |
| ls and prompt, first move, letter, minimise, restore (ms) | 167, 117, 33, 100, 117 | 167, 117, 67, 100, 117 | 167, 117, 50, 100, 117 |

The restore case now chooses the shell in the System corner's open menu, where it pressed the
taskbar button before. The first version's drag lost 6 changes/s to calls that the desktop's frame
made every frame with the Run box shut: the desktop's bottom had become a function call, which the
shadows ask for many times a frame, and the box's checks were calls too. The bottom is now a
variable set at start, as is `rows_gone`, and the box's checks are guarded inline.

The letter case doubled because the who line's redraws in the seconds after a change had been
paying the text copy that a frame leaves owed to the next output page; without them the first
keystroke after a window move paid it. Now, after a second with no change, the compositor marks one
cell changed, once, so that an idle compose pays the debt. That brings the letter back to 50 ms, not
33. Asking for the compose with `compact_present` alone, in the next frame or once a second, brought
it to 33 ms but had a new window's upload refused in `tests/gui/shadows.py`'s six-shell stack, and
marking the cell every second while busy cost numbers 5 changes/s. The frame rate and free disk,
which only the who line showed, are no longer measured on V2, which saves a `DiskFree` a second.
No ISA, image or file format changed; the largest desktop window body, `GUI_KIT_H_MAX`, grew from
688 to 736 pixels.

## Desktop taskbar restored

2026-12-20. The V2 DESKTOP's taskbar came back as one row at the foot of the screen (row 47, in
every theme; see the design doc's "taskbar restored" revision): desktop windows, the wallpaper and
shadows stop above it, while MAIN keeps the full height. Measured with `tests/gui/compact_bench.py`
on `build/term-off/default.img`, main (48577dc7, with its bench, whose restore chooses the shell in
the System corner's open menu) against the branch, whose restore presses the shell's taskbar button
again as before Stage 2; each run twice, with the same numbers:

| Case | main | taskbar |
| --- | ---: | ---: |
| pointer | 60.0 | 60.0 |
| drag | 43.2 | 43.6 |
| numbers | 59.6 | 59.6 |
| dense | 29.8 | 29.8 |
| ls and prompt, first move, letter, minimise, restore (ms) | 167, 117, 50, 100, 117 | 167, 117, 50, 100, 117 |

Nothing moved but the drag, by two changes in 300 frames, the better way and not investigated.
Main measures 43.2 today, under the 44.4 the bottom-rows entry logged for its branch before the
merge; that gap is not investigated here either. Minimising redraws the taskbar row again and
restoring from the taskbar costs what restoring from the corner's menu did. No ISA, image or file
format changed, and `GUI_KIT_H_MAX` stays 736.

## CREATE partial redraws

2026-12-17. Outside the code view's keystrokes, every event a LIBKIT object consumed redrew and
presented the whole 1024 x 688 studio, which costs CREATE 22M to 28M cycles: a pointer move onto a
toolbar button, a wheel notch, a press in the project tree or a dab on the map each kept the studio
busy for about 1.5 s of the 16 MHz clock. Now an object says what it changed with `kit_damage`,
and the window draws only that when every object that consumed the event, and every owner it
notified, has said so; anything that says nothing still redraws the whole window. IconBar marks
the bar and the tooltip's place as it shows or hides (it no longer follows the pointer once shown),
Tree and List the rows of the old and new selection or their area after a scroll, ScrollBar,
Button and Split their areas. In CREATE the map marks the cells it painted, the code view its area
on a wheel notch or a press, the status line when the caret's report or a toolbar hint changes,
and the tree, tab and Output owners mark nothing for a selection. Menus, layouts, opening a
document and dialogs still redraw everything.

Measured with `make bench-create` (`tests/gui/create_bench.py`) in `create test`: latency is the
cycles from the event to the region showing its result, in 250K-cycle steps, the mean of 3 and
repeatable; work is the cycles a task other than idle ran in the 30M after the event, less an
event-free window, sampled every 100K cycles and good to about 3M:

| Case | Before (75bbdea5) | After |
| --- | ---: | ---: |
| Toolbar hover, work | 25,000,000 | 5,800,000 |
| Toolbar hover to the next button, work | 27,800,000 | 9,000,000 |
| Code wheel notch, latency | 26,250,000 | 15,000,000 |
| Tree selection, latency | 30,666,666 | 4,666,666 |
| Map press, latency | 35,166,666 | 3,583,333 |

A wheel notch still redraws the whole code view, whose glyphs are most of its cost; scrolling by
moving the drawn rows would need a way to present pixels without drawing them. The `damage_exact`
LIBKIT probe checks that each partial redraw of a toolbar, tree, list, bar and split matches a full
one, and a replay of CREATE through hover, tooltip, code, tree, map and tabs drew the same 13
screens before and after. LIBKIT gains `kit_damage`; no ISA, gui.v1 protocol or file format
changed.

## CREATE code scrolling by moving pixels

2026-12-18. A wheel notch, the code view's scroll bar, or a key that takes the caret out of view
now moves the rows already drawn with `kit_scroll` (LIBKIT's `kit_window_scroll`): the code view's
text moves within the writable page, only the rows that come into view and the scroll bar are
drawn, and the view is presented without drawing the rest. Damage marked before the move moves
with its pixels; under the modal object or an overlay, or for a move as tall as the view, the
rows are redrawn instead.

The first measurement showed no gain. The new rows and the scroll bar beside them touched, and
damage that touched joined into its bounds, which is the whole view, so every glyph was still
drawn. Rectangles now join only when their bounds cover no more pixels than the two apart (one
holds the other, or they meet along a whole side), and a step presents what it drew and what moved
as one set, so no part is copied twice.

Cycles per notch in `create test`, from sampled profiles (`profile_start`, period 1,000) over four
notches, and `make bench-create`'s latency:

| Per wheel notch | main (99147f69) | After |
| --- | ---: | ---: |
| CREATE | 8,800,000 | 4,800,000 |
| Desktop (GUI2) | 5,200,000 | 5,200,000 |
| Latency, bench | 15,000,000 | 13,500,000 |

What is left is moving and copying the view, not drawing it. CREATE moves 343 KB of rows (0.8M)
and draws an 800 x 48 band and the 16 x 477 bar; the desktop copies the presented 816 x 477 into
its surface (`ClientPatch`, 0.9M) and uploads it to video memory (`push_words`, 1.3M, plus the
upload's bookkeeping). Moving the pixels on the desktop's side too, with a gui.v1 request and a
copy in video memory, would leave it only the band to upload. Two tries that did not help: filling
rows under 24 pixels in place rather than through `memset` was slower, and widening presents to
whole words changed nothing, as the desktop's copy was already word-aligned.

The `scroll_exact` and `scroll_band` LIBKIT probes check that a scrolled image equals a full redraw,
with damage marked before the move and under an overlay, and that a plain notch draws only the rows
it uncovers. A replay of a 120-line file through wheel notches, arrow keys past the foot, Page
Down and the bar's arrow and track drew the same 13 screens as main, and so did the 13 of the
earlier partial-redraw replay. LIBKIT gains `kit_window_scroll` and `kit_scroll`; no ISA, gui.v1
protocol or file format changed.

## Draw-command spike

A throwaway spike for the LIBKIT draw-command plan
(`archive/designs/2026-12-18-libkit-draw-commands-design.md`): can the desktop draw a
100-glyph text row with V2's PP tile program (`tile_text.HC`) into a window's
texture cheaply? A scratch GUI2, driven from a poked control block, wrote the tile-map entries for
the row, uploaded them with `core_upload`, loaded the colour pairs with `core_bind_remap` and drew
the row in a band target over a `core_subview` of CREATE's texture (`p->image`), at texture
(208, 96), then marked the screen area damaged. The code was not kept.

Two profiles: V2 is `--graphics v2` (what `make bench-create` and the CREATE tests run), and
`--graphics emulator_2` is obsolete (older entries call it full V2). Desktop cycles are sampled
profiles (`profile_start`, period 200) of GUI2 over 30 to 60 trigger frames, less the same frames
with the same damage but no drawing. GPU cost is `core_measure` around the draws; a frame interval
is about 266,700 edges.

| Per 100-glyph row | Compact | Full V2 |
| --- | ---: | ---: |
| Desktop, one row a frame, its own band | 49,000 | 103,000 |
| Desktop, 10 rows a frame, a band each | 47,000 | 45,000 |
| Desktop, 10 rows a frame in one band | 13,800 | 14,800 |
| of which building the map entries | 9,800 | 9,900 |
| GPU, the row's draw (edges) | 5,848 | 5,848 |
| Frame with the one row, without it (edges) | 50,700, 44,900 | 39,000, 33,100 |
| Pixels against `kit_text`, 28 code lines | identical | identical |

LIBKIT's software glyphs cost about 200,000 cycles for the same row, so every variant is cheaper,
but only the batched one is under the 20,000-cycle go line. A band of its own costs about 35,000
cycles a draw in LIBGFXCORE: band recording, descriptor flushes and, for each draw, `gc_constant`
comparing the 64-word remap table with every constant already in the draft (`memcmp`, about
11,000 by the tenth draw). On `emulator_2` the first tile draw in a frame also adds about 55,000 of
LIBG2 list and slot writes (`g2_copy_words`, `forward`, `ordinary_range`). Building the entries
in HolyC costs about 100 cycles a glyph. The GPU side is small: one row is 2 % of a frame, and
the frames stayed well inside one interval.

Verdict, per profile, against the 20,000-cycle line:

- **Full V2: no-go as specified** (one row, one draw: 103,000), **go when batched** (14,800 a row
  with 10 rows in one band). Per the plan this goes back to the owner.
- **Compact: no-go as specified** (49,000), **go when batched** (13,800).

The pixels matched exactly on both profiles: each of code lines 2 to 29 was read back, redrawn
with the tile program from the decoded glyphs and colour pairs, and compared, after a draw with
the pairs swapped had first visibly changed the row.

## LIBKIT windows drawn with draw lists

2026-12-18. LIBKIT windows now record each step as gui.v1 draw lists (type 17) and the desktop
runs them, still in software (`dl_run` into its copy of the window). A scroll goes as a COPY in
the list instead of moving the client's page, and nothing is presented. `create -pixels` keeps a
window in pixels, so the two modes run the same build.

`make bench-create` in `create test`, same build, pixels against lists:

| Case | Pixels | Lists |
| --- | ---: | ---: |
| Toolbar hover, latency / work | 750,000 / 6,200,000 | 500,000 / 7,900,000 |
| Next button, latency / work | 833,333 / 8,000,000 | 750,000 / 7,100,000 |
| Code wheel notch, latency / work | 13,416,666 / 13,700,000 | 9,333,333 / 7,600,000 |
| Tree selection, latency / work | 4,666,666 / 4,600,000 | 1,666,666 / 1,700,000 |
| Map press, latency / work | 3,416,666 / 2,800,000 | 3,666,666 / 3,100,000 |

No gain was expected yet, as the desktop still draws in software, but a wheel notch and a tree
selection are already cheaper: the client no longer moves the page's rows or presents, and the
desktop no longer copies a presented rectangle out of the client's page. Work is good to about 3M.
`tests/gui/create_replay.py` (`make test-create-replay`, in `make test-slow`) checks that 30 screens
of two CREATE replays are equal in both modes; a whole view of its 120-line file takes two or three
16 KiB lists.

## Draw lists on the V2 GPU

2026-12-18. GUI2 now records a LIBKIT window's lists into its texture (`system/gui/draw_gpu.HC`):
FILL and COPY become `draw_fill` and `draw_copy`, PIXELS and KEYED go through a packed staging ring
of scratch VRAM, and TEXT still runs in software into the desktop's copy, whose glyph cells then go
the way of PIXELS until the tile program draws them. A lost texture posts the expose event.

`make bench-create` in `create test`, lists before and after:

| Case | Software lists | GPU lists |
| --- | ---: | ---: |
| Toolbar hover, latency / work | 500,000 / 7,900,000 | 666,666 / 5,500,000 |
| Next button, latency / work | 750,000 / 7,100,000 | 750,000 / 4,800,000 |
| Code wheel notch, latency / work | 9,333,333 / 7,600,000 | 3,666,666 / 2,900,000 |
| Tree selection, latency / work | 1,666,666 / 1,700,000 | 1,666,666 / 1,500,000 |
| Map press, latency / work | 3,666,666 / 3,100,000 | 3,500,000 / 2,400,000 |

A sampled profile of four notches (period 200, GUI2 at 0x66000 and CREATE at 0x182000 by
`task_list`) puts GUI2 at 1.83M a notch, against about 5.2M when it ran lists in software and
uploaded the patch, and CREATE at 0.91M. The software glyphs are now most of GUI2's share
(`glyph_whole` 0.68M), which is what GPU TEXT is for. Recording the lists in a draft of their own,
submitted ahead of each frame's, cost nothing measurable against sharing the frame's draft once
the lists use less than half of it, so the simpler rule stays.

## GPU text in draw lists

2026-12-18. GUI2 now draws a LIBKIT list's TEXT on V2 with the tile program
(`system/gui/dl_text.HC`, `dl_text_band.HC`) instead of software glyphs staged through the ring. Runs
wait in a batch, grouped by their place on the 8-pixel tile grid and their clip, and a batch is one
band: a pass that copies the texture's own pixels as the backdrop, since a band's output starts
undefined and is stored whole, then one tile draw per group. The batch is flushed before a command
that touches one of its runs, before a STYLE that changes a slot one of them uses, and when full. The
staged map goes up with the ring's drain, into the same pool slot. A whole code view is one band.

`make bench-create` in `create test`, before and after:

| Case | Software TEXT | GPU TEXT |
| --- | ---: | ---: |
| Toolbar hover, latency / work | 666,666 / 5,500,000 | 750,000 / 4,100,000 |
| Next button, latency / work | 750,000 / 4,800,000 | 750,000 / 5,100,000 |
| Code wheel notch, latency / work | 3,666,666 / 3,000,000 | 2,833,333 / 2,100,000 |
| Tree selection, latency / work | 1,666,666 / 1,500,000 | 1,666,666 / 1,600,000 |
| Map press, latency / work | 3,500,000 / 2,400,000 | 3,416,666 / 2,500,000 |

Sampled profiles (period 200, four actions of 40M cycles each, less four idle windows of the same
length), CREATE plus GUI2 cycles per action:

| Action | Software TEXT | GPU TEXT |
| --- | ---: | ---: |
| Code wheel notch | 0.55M + 1.07M = 1.62M | 0.61M + 0.66M = 1.27M |
| Whole code view, Page Down or Up | 0.92M + 7.14M = 8.06M | 1.13M + 0.76M = 1.88M |
| Select All, then a click that clears it | 2.32M + 5.81M = 8.14M | 2.51M + 0.94M = 3.45M |

`glyph_whole` (4.6M of a whole view) is gone. GUI2's share of a whole view is now spread over
the batch (`TextEntries` 0.09M, `TextAdd`, `TextGroupFor` and `BoxJoin` about 0.06M each), the map
upload through LIBG2 (`forward`, `can_copy`, `ordinary_range`, copies: about 0.3M) and LIBGFXCORE.
Select All stays above 3M because of CREATE's side: it redraws the toolbar, whose `kit_icon` writes
each pixel through `put` and `visible` (about 1.5M together). Tracking the batch's extent per pixel
row cost 0.31M a whole view; a list of rows sorted by y replaced it.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

## LIBKIT draw commands

2026-12-18. Summary of the series in the design
(`archive/designs/2026-12-18-libkit-draw-commands-design.md`, decision in
[ADR 0067](../adr/0067-libkit-draw-commands.md)). LIBKIT records each step as gui.v1 draw lists
and GUI2 runs them on the V2 GPU: fills and copies as `draw_fill` and `draw_copy`, pixels through a
staging ring, text as batched tile-program bands. V2 (`--graphics v2`) is the only hardware, and
every figure here is from it. The per-task sections above give the detail; this one consolidates
them. Every column but the first is the same `create test` build's `make bench-create`, and the
last was measured again on the branch head.

| Code wheel notch | main 99147f69 | Pixel scrolling | Lists, software | GPU fills and copies | GPU text | Final |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Latency, bench | 15,000,000 | 13,500,000 | 9,333,333 | 3,666,666 | 2,833,333 | 2,833,333 |
| Work, bench | | 13,700,000 | 7,600,000 | 2,900,000 | 2,100,000 | 2,100,000 |
| CREATE, sampled | 8,800,000 | 4,800,000 | | 910,000 | 610,000 | 550,000 |
| GUI2, sampled | 5,200,000 | 5,200,000 | | 1,830,000 | 660,000 | 530,000 |

The sampled figures are cycles a notch by profile (period 200 over four notches, less four idle
windows of the same length). The final re-measure came out 0.19M under Task 7's, 1.08M against
1.27M, which is run-to-run variation in what the idle windows take away, so read the two as one
result, about 1.1 to 1.3M. The software-lists column was not sampled for CREATE and GUI2 apart.

Whole-view work, CREATE plus GUI2 cycles, from Task 7's profiles (not measured again):

| Action | Software TEXT | GPU TEXT |
| --- | ---: | ---: |
| Whole code view, Page Down or Up | 8.06M | 1.88M |
| Select All, then a click that clears it | 8.14M | 3.45M |

Both targets of the design hold: a wheel notch is at most 3M (1.1 to 1.3M by profile, 2.83M by
bench latency) and a whole code view is at most 3M (1.88M). Select All is above 3M on CREATE's
side: it redraws the toolbar, and LIBKIT's `kit_icon` writes each icon pixel through `put` and
`visible` (about 1.5M together). Drawing icons with a keyed pixel run, or a list command, is the
next free win. The GPU frame cost of a whole code view (`core_measure`) was not measured: it
needs a hook in GUI2, and the estimate of about one frame interval (266,700 edges) is unchecked.

## TERM

2026-12-19. TERM (`system/term/`, the LIBKIT terminal) against the text pane it replaces for
console windows. Every figure is from V2 (`--graphics v2`). The window is DESKTOP's boot console
window, dragged to (160, 16) and sized to a full-height 80 x 42 cells. It is a TERM on
`build/compat/default.img` (TERM=ON) and a text pane on its TERM=OFF copy
(`build/term-off/compat/default.img`), in the same place and with the same console size.

**Method.** `make bench-term` (`tests/gui/term_bench.py`, in no test target) measures two things:

- **Latency:** the cycles from pushing the input to the window's region last changing to the
  image it settles at, in 50K-cycle steps (about 3 ms).
- **Work:** sampled profiles (period 200) of a window after each input, less the same window with
  no input, after the input's undo has settled. Work is split by program symbol into GUI2, TERM,
  SHELL and kernel. It is good to about 0.1M a window.

The cases are:

- **Echo:** a key press, its character and the release at the prompt, rubbed out again. 16 runs
  for latency (mean and worst) and 8 for work. A busy run waits 0.2 s before the key, which
  keeps TERM at its 10 ms turn. An after-idle run waits 1.2 s, past TERM's back-off to 40 ms
  (ruling R19). Both waits get a 0 to 40 ms jitter so the key lands at different phases.
- **Scrolled line:** Return at the bottom prompt, with `ls` output on screen.
- **Whole redraw:** Page Up and Page Down through history (Shift+Page Up in the text pane, a
  click in TERM's scroll-bar trough, which pages as it should), and a resize by one row and back.
- **Flood:** `cat` of a 2,000-line file holding `ls /BIN`'s 80-column output, repeated. Its time
  is to the window's bottom four rows settling, read every 1M cycles. Its work is a profile of a
  second flood over the same length.
- **Idle:** 10 s with no input on the boot desktop, with two boot TERMs (MAIN's tile and
  DESKTOP's window) against two text panes.

Function-level splits of GUI2 come from a raw-PC build of the emulator, with GUI2's functions
taken from its ELF symbols at its load base (0x7f000, from `task_list`). That build is a local
tool, not in the tree, and it reports TERM as one program total. Figures from it are marked
"(raw-PC profiler)" below: they are not reproducible with `make bench-term`.

| Case | Target | Text pane | TERM | Held? |
| --- | --- | ---: | ---: | --- |
| Echo latency, busy, mean (worst) | no later than a text pane | 703,125 (800,000) | 1,503,125 (2,000,000) | **Missed** |
| Echo latency after 1.2 s idle, mean (worst) | no later than a text pane | 693,750 (800,000) | 1,700,000 (2,150,000) | **Missed** |
| Echo work, busy | no more than a text pane | 0.20M | 0.61M | **Missed** |
| Echo work after idle | no more than a text pane | 0.23M | 0.60M | **Missed** |
| One scrolled line, history filling: latency / work | work ≤ 1M | 650,000 / 0.20M | 1,325,000 / 0.72M | Held |
| One scrolled line, history full: latency / work | work ≤ 1M | 1,212,500 / 0.36M | 1,912,500 / 0.65M | Held |
| Page Up in history: latency / work | work ≤ 3M | 1,850,000 / 1.02M | 5,000,000 / 2.77M (was 5,850,000 / 3.30M) | Held after the draw_row fix below |
| Resize by a row: latency / work | work ≤ 3M | 2,950,000 / 1.78M | 3,200,000 / 4.33M | **Missed** |
| Flood of 2,000 lines: to the last line / work | measured | 118M / 110M | 141M / 115M | Logged |
| Idle desktop, 10 s, two boot consoles | (R19) | 8.3 % | 13.3 % | Logged |

Work splits, where they matter:

- **Echo, busy:** GUI2 0.48M, TERM 0.08M, kernel 0.05M. The text pane is GUI2 0.17M and kernel
  0.03M.
- **Scrolled line, filling:** GUI2 0.51M, TERM 0.13M.
- **Page Up:** GUI2 0.96M, TERM 2.41M. The text pane's is all GUI2.
- **Resize:** GUI2 3.27M, kernel 1.17M. TERM's own share came out at zero within noise in the
  500 ms window, so the GUI side dominates: a new texture and the whole surface uploaded again.
- **Flood:**
  - TERM: GUI2 18.9M, TERM 24.9M, SHELL 6.1M, kernel 65.2M.
  - Text pane: GUI2 36.8M, SHELL 6.2M, kernel 66.6M.
  - Kernel time is about the same in both, and is likely mostly `cat`'s file and console path; it
    was not split further.
- **Idle, 10 s:**
  - TERM: GUI2 9.33M, the two TERMs 1.60M, kernel 10.30M.
  - Text pane: GUI2 7.82M, kernel 5.51M.
  - Most of the difference is in the kernel. It was not split further; TERM's timed sleeps and
    `ConChanged` polls are the likely part.

**Echo is the plain miss.** A key's echo in TERM reaches the screen about twice as late as in a
text pane and costs about three times the cycles, busy or idle. The back-off of ruling R19 is not
the cause: it adds about 0.2M to the mean. Lowering its ceiling cannot close a gap that is already
0.8M with TERM at its 10 ms turn, so the back-off stays at 10 to 40 ms (ruling R21).

Traced at 50K-cycle steps:

- **Key to console:**
  - TERM: 0.2M to 0.6M. TERM must wake from its turn's sleep, read the event and call `ConPush`.
  - Text pane: 0.05M to 0.3M. The text pane's GUI pushes the key itself.
- **Console to screen:**
  - TERM: 1.0M to 1.3M. TERM's next poll, its step, then GUI2 running the list with no break for
    about 0.45M, then the next composed frame.
  - Text pane: about 0.5M.

GUI2's cycles for one echo, by sampled PCs over 16 keys less 16 empty windows (raw-PC profiler):

| GUI2 per echo | Text pane | TERM |
| --- | ---: | ---: |
| LIBGFXCORE list recording and submit (`gc_words`, `dispatch_cost`, `gc_charge`, `flush_descriptor`, ...) | 0.083M | 0.165M |
| Memory copies and fills (`aevum_scalar_copy`, `forward`, `memset`, `memcpy`, ...) | 0.024M | 0.089M |
| LIBG2 driver (`g2_copy_words` 0.038M, `check_owner`, `g2_raw_named_write`, ...) | 0.015M | 0.084M |
| `memcmp`: `gc_constant`'s constant search and the text band's remap check | 0.009M | 0.050M |
| Text batching and tile drawing (`TextEntries`, `TextFlush`, `SmoothRamp`, `TileUpload`, ...) | 0.008M | 0.037M |
| List intake and GPU path (`core_drop_view` 0.013M, `styles_ok`, ...) | | 0.024M |
| Text pane rows (`PaneRows`, `RowPrefix`) | 0.013M | |
| Compose and present (`CompactCompose`, `DisplayRows`) | 0.017M | about 0 |
| Other functions, each under 0.005M, and rounding | 0.011M | about 0 (the rows above sum to 0.449M) |
| **GUI2 in all** | **0.180M** | **0.447M** |

The same overhead comes with every list a TERM step sends. A scrolled line costs GUI2 0.46M to
0.47M by the same profile (raw-PC profiler), as much as one echoed letter. So the cost is per list, not per glyph.

**What cutting it would buy.** Bring GUI2's share of a TERM list down to the text pane's 0.18M
and TERM's echo would cost about 0.31M, against the pane's 0.20M, and land about 0.27M (17 ms)
sooner. That is a third of the 0.8M gap. The rest is TERM's key path: a timed sleep before it
reads the key, and a 10 ms poll before it sees the echo. Waking TERM on its event port and its
console's change, instead of on a timer, would need a kernel wait with a timeout or a console
event, which `MsgReceive` does not give today. The candidates, largest first:

1. LIBGFXCORE's fixed recording and submit per list (0.165M): a draft, a band and its descriptors
   for a few glyphs.
2. Block copies and fills (0.089M). Their callers were not traced; `dl_text.HC` clears its colour
   arrays with `memset` for each batch.
3. LIBG2's `g2_copy_words` (0.038M) and its guards.
4. `memcmp` in `gc_constant`, which compares the 64-word remap with every constant in the draft
   (0.050M). An earlier entry, the draw-command spike, saw the same.
5. `core_drop_view` (0.013M): a staging view dropped and made again per list.

**Whole redraws miss as well.** Page Up costs TERM itself 2.41M: LIBKIT recording 42 rows of runs
into lists. A resize is mostly the desktop's: a fresh texture and the surface uploaded again.
With the whole screen selected, a Page Up costs 6.56M (TERM 6.57M): the selection doubles TERM's
side; the reason was not traced. Selecting the whole screen by a drag costs 6.08M (TERM 5.94M).

**The selection cost, traced and fixed (final review M6).** `draw_row` (`system/term/view.c`) asked
`term_select_has` twice for every cell, and each call worked out the selection's ends again, six
`row_of`s. It now asks once per row for the selected column span (`term_select_span`) and compares
columns. The redraw cases of `make bench-term` (`tests/gui/term_bench.py redraw`), before and after, TERM
side:

| Case | Before: TERM / total | After: TERM / total |
| --- | ---: | ---: |
| Page Up | 2.42M / 3.28M | 1.85M / 2.77M |
| Whole screen selected by a drag | 5.71M / 5.94M | 1.32M / 2.46M |
| Page Up with the whole screen selected | 6.52M / 6.43M | 1.91M / 2.73M |
| Scrolled line, history filling | 0.14M / 0.67M | 0.12M / 0.74M |

Page Up's latency went from 5,550,000 to 5,000,000 in the same runs. The resize case is unchanged
(4.66M and 4.38M, within its noise) and still missed: its cost is the desktop's. The drag case's GUI2
share rose from 0.31M to 1.23M: with TERM's side cheap, more of its lists land inside the 500 ms
window. The figures are one run each, good to about 0.1M.

**Other items the reviews asked for:**

- **A click in TERM's scroll-bar trough pages through history.** It was checked on screen; the
  bench's Page Up uses it.
- **One scrolled line costs the same with history filling as with it full.** GUI2 is 0.469M
  against 0.460M, and TERM 0.131M against 0.132M, by sampled PCs over 8 Returns each (raw-PC
  profiler). So the extra
  row and the scroll bar that a line damages until history's 128 rows fill cost nothing
  measurable. Latency after the flood is higher in both kinds of window (TERM 1.91M, the pane
  1.21M) though the work is the same; the reason was not traced.
- **`TileBegin` in the tiled MAIN frame, by sampled PCs over 2 s (raw-PC profiler).** The tiled pane was getting a
  letter or a rub-out every 0.1 s.
  - `core_view_info` costs about 210 cycles per published frame with a TERM tile (0.016M over
    2 s idle) and 160 with a text pane.
  - `TileBegin`, `DrawHold` and `TexturesRelease` run every GUI turn, not every published frame,
    with or without TERM: 0.25M to 0.28M a second in an idle MAIN frame. That cost is the turn's, not
    TERM's.
- **`TileUpload`'s `ListWait` (raw-PC profiler).** It costs 4 cycles a frame with TERM's tile, where no text rows
  change, so `TileUpload` does nothing. With a text pane it costs 73 cycles a frame, plus
  `core_wait` at 945: about 1K a published frame.

No ISA, gui.v1 protocol or file format changed with this bench, so `spec/abi/libgui-v1.md` is
unchanged.

### Echo

2026-12-19. Work to bring TERM's echo to a text pane's latency. Same method: `make bench-term echo`
(16 runs, mean and worst cycles), and GUI2's turn timed with `TimeEdges` stamps in a local build.
Each row is measured on top of the one before it.

| Change | Busy, mean (worst) | After idle, mean (worst) | GUI2 echo work |
| --- | ---: | ---: | ---: |
| Before | 1,453,125 (1,600,000) | 1,765,625 (2,150,000) | 0.51M |
| TERM yields to SHELL after pushing a key and draws the echo in that turn | 1,381,250 (1,600,000) | 1,643,750 (2,100,000) | 0.49M |
| `memcmp` compares aligned words a word at a time (`gc_constant`) | 1,278,125 (1,500,000) | 1,465,625 (1,950,000) | 0.45M |
| TERM blocks on its window's port; a watcher thread wakes it for console output (`gui_receive`, `gui_wake`) | 1,231,250 (1,350,000) | 1,462,500 (1,850,000) | 0.46M |
| The staging ring waits only for the draft that last read a slot, not a frame every fourth list | 1,231,250 (1,350,000) | 1,400,000 (1,600,000) | 0.38M |
| GUI2 lets the window it posted input to run in the same turn (`InputFollow`, at most 10 ms) | 965,625 (1,100,000) | 962,500 (1,050,000) | 0.39M |
| TERM marks only the cells that changed in a row | 965,625 (1,100,000) | 981,250 (1,250,000) | 0.35M |
| Text pane | 703,125 (800,000) | 693,750 (800,000) | 0.15M to 0.20M |

Still one frame behind. The echo is now drawn in the turn that takes the key: TERM about 124K
(SHELL's echo 15K, `ConRows` 24K, LIBKIT recording 61K), GUI2's list about 118K, the list's submit
about 78K, compose about 75K and the frame's submit about 92K. Over 16 echoes the frame's submit
lands 6K to 99K after the frame boundary, so it publishes a frame after a text pane's. A text pane's
frame submit costs 20K to 40K: TERM's costs more because the list draft submitted ahead of the
frame (`DeskBegin`) and the frame's draft rewrite each other's descriptors. One draft for both on
DESKTOP would save about 130K and close the gap, but compose-time uploads into resources an open
draft uses are refused (ruling R18); that is left for a decision.

Other targets with all of it: one scrolled line 912,500 cycles and 0.56M of work (was 1,325,000 and
0.72M), Page Up 2.48M of work (was 2.77M). The idle desktop with two boot TERMs is 12.8% busy (was
13.3%, text panes 8.4%); TERM's main tasks spend 0.22M in 10 s (was 1.60M), not counting their
watcher threads. The resize case's 500 ms window sometimes sees a second whole redraw about 4.5M
cycles after the first; it happens at the previous commit too.

**Fix round (review).** `InputFollow` is dropped. Its 10 ms bound cannot be kept by yielding: a
yield lets every ready task at the GUI's priority run first, each up to a slice. A version that
yielded only with one other task ready, before the next tick, read the ready count from the task
table, and the GUI trapped on that read after a full-screen loan (`compact_handoff.py`). Counting
with `TaskInfo` instead costs about as much as the follow saved. TERM yields for its program's echo
again. TERM no longer stays awake for a console change since its last read: its watcher wakes it at
its next poll, so output that changes no cell cannot make it spin. Final figures, same method:

| Case | Text pane | TERM before this work | TERM now |
| --- | ---: | ---: | ---: |
| Echo busy, mean (worst) | 703,125 (800,000) | 1,453,125 (1,600,000) | 1,015,625 (1,600,000) |
| Echo after idle, mean (worst) | 693,750 (800,000) | 1,765,625 (2,150,000) | 1,115,625 (1,500,000) |
| Echo work | 0.18M to 0.23M | 0.64M | 0.51M (GUI2 0.37M to 0.39M) |
| One scrolled line: latency / work | 650,000 / 0.20M | 1,325,000 / 0.72M | 1,250,000 / 0.55M |
| Page Up work | 1.02M | 2.77M | 2.44M |
| Idle desktop, 10 s | 8.4 % | 13.3 % | 12.5 % |

The scrolled line and Page Up were measured with the bounded follow in place; neither depends on it.
In the idle case the two watcher threads spend 0.42M in 10 s and TERM's main tasks 0.26M, 0.68M
together against the 1.60M the polling main tasks spent. TERM's echo is still about 0.3M, one
frame, behind a text pane's.

## Logo sends only the rows that changed

2026-12-24. Logo drew its page and sent all 480 x 448 pixels of it on every input event. It now compares the page
with what is shown and sends the bands of rows that differ, and a key's release no longer repaints. Busy guest
clocks in the 8,000,000 that follow each input, main (9a4c6c5f) against the branch, mean of 8, on a loaded host:

| Input | full screen, before | full screen, after | desktop, before | desktop, after |
| --- | ---: | ---: | ---: | ---: |
| none | 500,000 | 500,000 | 2,140,000 | 2,170,000 |
| Tab | 5,030,000 | 3,480,000 | 5,100,000 | 4,590,000 |
| a letter | 3,660,000 | 2,650,000 | 4,870,000 | 4,180,000 |

In `logo.py` the Stop button changes 3,875,000 clocks after Esc full screen, from 5,125,000, and 7,750,000 on
the desktop, from 11,875,000. Drawing and comparing the page take about 2,000,000 clocks of what is left.

The Logo suites took 820 s of host CPU in `make test-all`, from 883 s, one run each. The other suites took
more in the second run, so the host was not equally quiet. About a quarter of the suites' CPU is booting.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

## Icons clipped once

2026-12-19. LIBKIT's `kit_icon` wrote each of an icon's 256 pixels through `put`, which clipped
every pixel with `visible`. It now clips the icon once and writes each visible row of the bitmap
straight into the canvas, with separate loops for enabled and disabled icons. The image is
unchanged; probe `icon_clipped` pins icons cut by the clip and the canvas edges.

Sampled profile on V2 in `create test` (period 200), four rounds of Select All by Ctrl+A and a
click that clears it, 40M cycles each, cycles a round. The idle windows are not taken away, so
compare the columns with each other, not with the tables above.

| Cycles a round | main 3294c165 | Icons clipped once |
| --- | ---: | ---: |
| CREATE | 4.87M | 2.47M |
| of which `kit_icon`, `put` and `visible` | 2.84M | 0.49M |
| GUI2 | 1.32M | 1.37M |

`kit_icon` itself is 0.30M; the `visible` left (0.19M) is the other canvas calls' clipping.

## TERM while the display is lent

2026-12-22. PR #111 dropped Robo Maze below the limits of `make test-gui-demo-rates` (250 flips
and 75 decisions in 600 refreshes, seed 217, `--graphics emulator_2`). The emulator is
deterministic, so each count is exact for its tree:

| Tree | Flips | Decisions |
| --- | ---: | ---: |
| main before #111, b96986ae: new TERM desktop, no user mode | 269 | 79 |
| feat/user-mode before it merged main, 17dc73e5: user mode, old desktop | 264 | 77 |
| that merge, 3069bf83, and main 3e64ceb2: both | 261 | 74 |

The 64-bit timebase is not the cause: `TimeMs` is `ticks * MS_PER_TICK`, and its samples are the
trap of each call. The cost is the desktop's two TERMs. While the game holds the display, each
TERM's watcher thread still polls its console every 40 ms (ruling R19) and posts the 250 ms LIBKIT
timer, whose theme check is a call to the desktop. Under user mode every wake and kernel call
traps. Changes tried on main, one at a time:

| Change | Flips | Decisions |
| --- | ---: | ---: |
| none | 261 | 74 |
| watcher's back-off ceiling 4,000 ms instead of 40 ms | 269 | 79 |
| no 250 ms timer post | 265 | 77 |
| watcher polls `ConChanged` only, no timer post | 265 | 77 |
| both of the first two | 270 | 80 |
| GUI's sleep while lent 2,000 ms instead of 125 ms, which delays the TERMs' desktop calls | 268 | 79 |

**Owner ruling, 2026-12-22.** The watcher backs off further only while a full-screen program holds
the display. The prompt keeps the 10 to 40 ms back-off of rulings R19 and R21.

`system/term/wait.c` counts the display as lent while `GraphicsEpoch` differs from its value at
the desktop's last word to the window. The watcher checks it every fourth poll, and every poll
once lent. While lent it sleeps 1,000 ms and skips the timer post. A console change or the
program's end still wakes TERM, at most a second late. Every desktop word moves the epoch TERM
holds. The first word after a loan is the expose (libgui-v1), so it comes before any key. A key
typed before the watcher's next poll notices makes the main task sleep its own 10 to 40 ms turns
until then. An echo therefore never waits for the watcher's long sleep. Other desktop words, such
as a focus change, leave the main task waiting as before.

| Measure | main + test fix, 9e7dae07 | Lent back-off |
| --- | ---: | ---: |
| Robo Maze, 600 refreshes | 261 flips, 74 decisions | 269 flips, 79 decisions |
| TERM echo busy, mean (worst), cycles | 1,365,625 (1,600,000) | 1,365,625 (1,600,000) |
| TERM echo after idle, mean (worst) | 1,446,875 (1,800,000) | 1,446,875 (1,800,000) |
| TERM echo work, busy / after idle | 0.32M / 0.31M | 0.32M / 0.31M |
| Idle desktop with TERM, 10 s | 63.6 % busy, kernel 12.30M | 64.3 % busy, kernel 12.80M |

The echo and idle rows are `PYTHONPATH=tests/integration python3 -B tests/gui/term_bench.py echo
idle` on V2, where the desktop does not lend the display: the prompt's timing is unchanged.
Checking the epoch on every poll gave the idle desktop 64.9 %. Checking every fourth poll gives
64.3 %, about 0.5M of kernel cycles in 10 s. Checking every 2nd, 4th or 16th poll all gave Robo
Maze 269 or 270 flips and 79 decisions. Every 8th gave 265 and 78, a phase effect of when the check
falls.

**Compact Music bounds.** The change made `make test-compact-gui` fail. `music()` in
`tests/gui/compact_handoff.py` saw the Play button change after 9 frames (`live`) against a limit
of 7, and the first step header after 9 (`seen[0]`) against 6. That is timing phase, not this
policy: an unrelated extra `TimeMs` call every fourth watcher poll also gave 9. The same check
was started a few clocks later, on main plus the test fix (9e7dae07, TERM unchanged) and with the
lent back-off. Each value is frames after the click:

| Start shift, clocks | main: heard, live, seen[0] | Lent back-off: heard, live, seen[0] |
| ---: | ---: | ---: |
| 0 | 1, 6, 6 | 1, 9, 9 |
| 100,000 | 2, 7, 7 | 4, 9, 9 |
| 250,000 | 2, 7, 7 | 3, 9, 9 |
| 500,000 | 1, 8, 8 | 2, 8, 8 |
| 1,000,000 | 2, 10, 10 | 2, 7, 7 |

`seen[16]` stayed within 137 to 140 and the largest gap between headers within 18 to 19 in every
run. Main passes the old bounds only at the test's own phase. By owner ruling (2026-12-22) the bounds
follow main's measured spread: `live <= 10` and `seen[0] <= 10`. `heard <= 2` is unchanged: the test's
own phase hears the first sound in frame 1 with or without the change. The lent back-off moves
first sound to frame 3 or 4 at two of the shifted phases, where main stayed at 1 or 2.

The idle desktop with TERM, about 63 % busy, is far above the 13.3 % logged under "TERM". Neither
the cause nor the bench changes in between were investigated here.

## Class registry

2026-12-23, b7e9928e. `make bench-classes` (`tests/gui/class_bench.py`) on `--graphics v2`: the scan of
`/SYS/CLASSES` when the desktop starts, then on the idle desktop a rescan and a lookup of the last
class in the table. Edges are at 16 MHz.

| Classes | Scan at start | `gui_class_rescan` | `gui_class_find` |
| ---: | ---: | ---: | ---: |
| 21, as shipped | 5,062,508 edges, 316.41 ms | 2,819,735 edges, 176.23 ms | 259,779 edges, 16.24 ms |
| 64, the limit | 10,488,686 edges, 655.54 ms | 8,349,557 edges, 521.85 ms | 336,949 edges, 21.06 ms |

The plan asked for the owner to be told when a scan of 21 classes takes more than 250 ms. The scan at
start is over that line, at 316 ms. The rescan is under it, at 176 ms. With 64 classes both are over.
No cache was added.

The scan at start is timed inside the GUI, around `ClassesLoad` in `GuiStart`, by a build of the GUI
that only this bench boots (`tests/gui/scan_bench.HC`). It includes whatever other tasks run
meanwhile, but no wait for the desktop. Why it takes longer than a rescan was not investigated. The
other two are the call as a program sees it, so they include the wait for the desktop to take the
request. The desktop takes requests once a turn of its loop, and a turn waits for a frame (16.7 ms)
unless the last draw presented. Those figures are therefore good to about one frame, and a lookup,
at about one frame, is mostly that wait and says little about the search itself.

Each figure is one sample. A second run gave the same edges, as the simulated machine is
deterministic, so it says nothing about the spread.

An earlier entry, measured at 1045be8d, had 172.19 ms and 552.73 ms for the rescan and 16.05 ms and
14.72 ms for the lookup. It put the scan at start at about 320 ms for 21 classes. That was no timing
of the scan: it was how much later MAIN's shell reached its prompt with the scan than without,
sampled every 0.1 s.

The registry has since moved out of the GUI, and its figures are under [Object server](#object-server).

## About window

2026-12-23. The System corner's About became the LIBKIT program `/BIN/ABOUT`, and the V2 GUI keeps
the frame count of the last second for its new status request. Measured with About closed by
`tests/gui/compact_bench.py` on `build/term-off/default.img`, main (bdb51029) against the branch,
one run each on the deterministic guest clock:

| Case | main | branch |
| --- | ---: | ---: |
| pointer | 60.0 | 60.0 |
| drag | 29.2 | 29.2 |
| numbers | 30.0 | 30.0 |
| dense | 20.0 | 20.0 |
| ls and prompt, first move, letter, minimise, restore (ms) | 267, 117, 50, 117, 117 | 267, 117, 50, 117, 117 |

The idle desktop of `build/default.img`, by `idle_cpu` of `tests/gui/term_bench.py` over 10 s, is
12.1 % busy on both, and 14.6 % with the About window open, about 0.31M cycles a second for its
polls, its readings and its one frame. Main is slower than the "Desktop taskbar restored" entry logged (drag 43.6,
numbers 59.6, dense 29.8, ls 167 ms). That came before this branch and was not investigated here.
No ISA, image or file format changed.

## Twelve windows on DESKTOP

2026-12-23. DESKTOP's limit went from 6 windows to 12, a window's texture can be given up when VRAM is
short, and the desktop's other VRAM is allocated when it starts. `tests/gui/compact_bench.py` on
`build/term-off/default.img`, the About branch (a66538c9) against this one, one run each on the
deterministic guest clock:

| Case | before | after |
| --- | ---: | ---: |
| pointer | 60.0 | 60.0 |
| drag | 29.2 | 29.2 |
| numbers | 30.0 | 30.0 |
| dense | 20.0 | 20.0 |
| ls and prompt, first move, letter, minimise, restore (ms) | 267, 117, 50, 117, 117 | 250, 117, 50, 117, 117 |

The bench's new `--windows N` drags the front one of N overlapping 560 x 336 shells across the others, in
changes a second. On `build/default.img` the shells are TERM windows with a texture each, and on
`build/term-off/default.img` they are text panes with none:

| Windows | TERM, before | TERM, after | text panes, before | text panes, after |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 24.4 | 24.4 | | |
| 3 | 26.0 | 26.2 | | |
| 6 | 21.6 | 21.6 | 26.4 | 26.4 |
| 12 | refused | 13.2 | refused | 21.2 |

After the review fixes of the same day, which ask first whether room can be made and draw a first list into the
texture a window has, one run: pointer 60.0, drag 29.2, numbers 29.8, dense 20.0, and 267, 117, 50, 117 and 133 ms.
Dragging over 0, 2, 5 and 11 TERM shells gives 24.4, 25.8, 21.8 and 13.2, and over 5 and 11 text panes 26.4 and 21.4.
Restore is 117 or 133 ms by when it falls in a refresh: started at four different phases, a66538c9 gives 117, 133, 133
and 133 and this 133 four times, with every other step the same. Three shells at the same four phases gave 26.6, 25.8,
25.0 and 25.0 before the fixes and 25.4, 25.6, 24.8 and 24.8 after.

On `emulator_2` an outline drag (`tests/gui/drag.py`) had fallen from 12 of 12 positions a refresh to none, by the
layout of the GUI's static data alone: the rows saved under the outline crossed a page, and the kernel reads the glyph
map at once only into one page. The GUI before this branch does the same with 2384 bytes put before them. They are now
kept in one aligned block.

VRAM for twelve TERM shells and MAIN's tiled one, with nothing given up: 36 handles of 64 and 7,554,560 of 8,388,608
bytes. The desktop itself keeps 4,542,976 bytes, which leaves about 3.7 MiB for windows. No ISA, image or
file format changed.

## Object server

2026-12-23, 924f3bd6. The class registry moved from the GUI to its own program, `/BIN/OBJSERV`, which the
kernel starts beside the session. `make bench-classes` (`tests/gui/class_bench.py`) on `--graphics v2` and
`build/default.img`, three runs of each case. Edges are at 16 MHz. The machine is deterministic, so each run
boots with a comment of another length in `BOOT.CFG` and starts its timed calls at another point of a frame.
Runs that still agree say little about the spread.

| Classes | Run | First scan | `obj_class_rescan` | `obj_class_find` |
| ---: | ---: | ---: | ---: | ---: |
| 21, as shipped | 1 | 4,442,415 edges, 277.65 ms | 3,164,611 edges, 197.79 ms | 94,094 edges, 5.88 ms |
| | 2 | 4,442,464 edges, 277.65 ms | 3,164,611 edges, 197.79 ms | 94,094 edges, 5.88 ms |
| | 3 | 4,442,330 edges, 277.65 ms | 3,288,213 edges, 205.51 ms | 94,068 edges, 5.88 ms |
| 64, the limit | 1 | 15,140,351 edges, 946.27 ms | 10,364,106 edges, 647.76 ms | 140,021 edges, 8.75 ms |
| | 2 | 16,631,614 edges, 1039.48 ms | 10,286,475 edges, 642.90 ms | 210,065 edges, 13.13 ms |
| | 3 | 13,988,560 edges, 874.28 ms | 10,281,779 edges, 642.61 ms | 102,496 edges, 6.41 ms |

Against the GUI's registry ([Class registry](#class-registry), one sample each):

| Measure | GUI | Object server | |
| --- | ---: | ---: | --- |
| First scan, 21 | 316 ms | 278 ms | 12 % faster |
| First scan, 64 | 656 ms | 874 to 1039 ms | 33 to 59 % slower |
| Rescan, 21 | 176 ms | 198 to 206 ms | 12 to 17 % slower |
| Rescan, 64 | 522 ms | 643 to 648 ms | 23 to 24 % slower |
| Find, 21 and 64 | 16 and 21 ms | 6, and 6 to 13 ms | faster: no wait for the desktop's turn |

The desktop's start, in milliseconds from power on, stepped by one, and the page pool once it is idle:

| `SERVICE=/BIN/OBJSERV` | Run | Task GUI | First frame | Pool used |
| --- | ---: | ---: | ---: | ---: |
| Yes | 1 | 2731 | 4817 | 5036 KiB |
| | 2 | 2731 | 4800 | 5036 KiB |
| | 3 | 2731 | 4817 | 5036 KiB |
| No | 1 | 2644 | 4534 | 4876 KiB |
| | 2 | 2644 | 4534 | 4876 KiB |
| | 3 | 2644 | 4550 | 4876 KiB |

**The desktop's first frame comes 266 to 283 ms later with the service**, which is over the 100 ms at which
the plan wants the owner told. Of that, 87 ms pass before the task GUI is there. The server and its
supervisor hold 160 KiB of the page pool.

A quick look at why, not an investigation: the same server on the shell image, where nothing else starts,
scans 21 classes in 173 ms and 64 in 504 ms, and a rescan there takes 163 and 513 ms (one run each). That
suggests that the scan itself is not slower. The rest is probably time that the server and the starting or idle desktop take
from each other, on the processor and the disk. The GUI used to scan inside its own start, so that desktop
paid for a scan too. How its first frame compares with these was not measured.

## Surfaces and shared toolbar icons

2026-12-23. Toolbar icons became one surface the GUI holds in video memory and every program draws by
handle, where LIBKIT had drawn each into its page in RAM and sent it as a KEYED command. Draw lists also
gained lines and shapes. `make bench-create`, main (b7a177b4) against the branch, one run each on the
deterministic guest clock, in cycles:

| Case | latency, before | latency, after | work, before | work, after |
| --- | ---: | ---: | ---: | ---: |
| toolbar hover | 1,083,333 | 1,083,333 | 1,600,000 | 1,400,000 |
| toolbar hover to the next button | 750,000 | 750,000 | 3,100,000 | 2,600,000 |
| code wheel notch | 3,083,333 | 2,916,666 | 1,200,000 | 1,000,000 |
| tree selection | 1,916,666 | 1,666,666 | 1,300,000 | 600,000 |
| map press | 3,333,333 | 3,333,333 | 2,300,000 | 1,400,000 |

`tests/gui/term_bench.py` for TERM, which draws few icons, in cycles of latency:

| Case | before | after |
| --- | ---: | ---: |
| echo busy, mean | 1,328,125 | 1,362,500 |
| echo after idle, mean | 1,400,000 | 1,365,625 |
| scrolled line, history filling | 1,925,000 | 1,725,000 |
| Page Up | 7,300,000 | 6,550,000 |
| resize by a row | 3,550,000 | 3,600,000 |
| flood of 2000 lines | 877,000,000 | 884,000,000 |

The idle desktop of that bench was 67.4 % busy before and 70.5 % after. The runs before took every case in one
session and those after ran idle and echo, redraw and flood in three, so small differences mean little. On
main its last case, a scrolled line with the history full, stopped with "the region was still changing at the
end", and its split of the work by task reads 0.00M for GUI2, TERM and SHELL in both. Neither was
investigated here.

From power on, the two shells of `build/compat/default.img` had their prompts after 7.7 and 7.8 s before,
and 7.6 and 8.2 s after. Tests that typed into the second at 8 s now wait for its prompt. The stock icons keep
16,384 more bytes of VRAM. No ISA, image or file format changed.

## CREATE's art as surfaces

2026-12-23. CREATE's tiles, at each scale it shows them, its sprite banks and a picture of its map became
surfaces, where every draw had enlarged them into its page and sent the pixels. `make bench-create`, which
gained the last two cases, main (7f4f6402) against the branch, one run each, in cycles:

| Case | latency, before | latency, after | work, before | work, after |
| --- | ---: | ---: | ---: | ---: |
| map press | 3,333,333 | 1,500,000 | 1,400,000 | 1,100,000 |
| map redrawn whole | 14,166,666 | 10,000,000 | 7,600,000 | 6,700,000 |
| tiles redrawn | 8,416,666 | 6,666,666 | 5,500,000 | 4,000,000 |

Drawing the whole map as one command for each of its 300 cells took 24,000,000 cycles and 13,700,000 of work, so
the map has a picture of its own, and only the cells painted since are drawn over it.

The cases without art did not change. The same build measured from three start moments, 1 to 4.4M cycles
apart, gave a toolbar hover 1.7 to 2.3M cycles of work, the next button 2.0 to 2.5M and a tree selection 0.3 to
1.1M, with latencies within 0.1M. So single runs that differ by less than about 0.8M of work show nothing,
which goes for most of the work savings in the table of the entry above. Its latencies stand.

## Windows without pictures in RAM

2026-12-24. A LIBKIT window's only image is its texture in video memory, where it also shared two whole pictures
with the desktop. Main (4c270140) against the branch, on the deterministic guest clock. `make bench-windows`,
new here, opens TERM at 800 x 640, zooms it to the whole desktop and back three times, then opens CREATE:

| Case | before | after |
| --- | ---: | ---: |
| RAM in use, desktop with its shells | 4,848 KiB | 3,028 KiB |
| with that TERM | 6,476 KiB | 3,660 KiB |
| with CREATE too | 8,340 KiB | 4,164 KiB |
| TERM opened, cycles to the last change | 37,500,000 | 31,500,000 |
| zoomed | 21,583,333 | 12,416,666 |
| restored | 17,500,000 | 11,333,333 |

`make bench-create`, in cycles:

| Case | latency, before | latency, after | work, before | work, after |
| --- | ---: | ---: | ---: | ---: |
| toolbar hover | 1,083,333 | 1,083,333 | 1,600,000 | 1,600,000 |
| toolbar hover to the next button | 750,000 | 750,000 | 2,700,000 | 2,400,000 |
| code wheel notch | 3,000,000 | 3,000,000 | 1,500,000 | 1,100,000 |
| tree selection | 1,833,333 | 1,750,000 | 900,000 | 900,000 |
| map press | 1,500,000 | 1,333,333 | 1,100,000 | 700,000 |
| map redrawn whole | 10,000,000 | 10,000,000 | 6,700,000 | 4,700,000 |
| tiles redrawn | 6,666,666 | 6,666,666 | 4,000,000 | 2,900,000 |

`make bench-term` for TERM, in cycles of latency, each case in a session of its own:

| Case | before | after |
| --- | ---: | ---: |
| echo busy, mean | 1,362,500 | 1,315,625 |
| echo after idle, mean | 1,365,625 | 1,334,375 |
| scrolled line, history filling | 2,187,500 | 1,925,000 |
| Page Up | 6,800,000 | 6,550,000 |
| flood of 2000 lines | 879,000,000 | 874,000,000 |

Its idle case, one second taken from 8 s after power on, was 69.9 % busy before and 11.6 % after. That says
the desktop finishes its boot sooner, not that a settled one idles better, which was not measured.

The bench's "resize by a row" watched for 8M cycles, which ends before the redraw, so the figures for it in the
entries above are not the redraw's. It now watches for 19M. Traced in steps of 0.1M over eight resizes, the text
was back after 15.6 to 16.6M cycles before and 7.1 to 10.7M after, blank for the last 4.6 to 4.8M before and 3.0 to
4.8M after. The bench's split of the work by task still reads 0.00M for GUI2, TERM and SHELL.

CREATE draws its map and art as fills when the desktop refuses it a surface, as it has no picture to paint in.
With every surface refused, all 49 screens of the CREATE replay are right, but the map drawn whole is not complete
within 30M cycles, where it took a third of that from its surface. No ISA, image or file format changed.

## The object menu and the Properties window

2026-12-24, on top of 1801e5a5. `make bench-object-menu` on `--graphics v2`, `build/default.img`, the mean of
three, in cycles from the input to the last change on the screen, in steps of 50,000. Before, a right press
opened a card of text cells.

| Case | before | after |
| --- | ---: | ---: |
| right press to the card or menu | 1,100,000 | 2,066,666 |
| the next item highlighted | not applicable | 1,400,000 |
| Properties... to the finished window | not applicable | 14,116,666 |
| a picture chosen in the window | not applicable | 2,300,000 |
| RAM in use, desktop with its shells | 3,024 KiB | 3,120 KiB |
| with a Properties window | not applicable | 3,472 KiB |

The menu is slower than the card because its image, 176 by 112 pixels of smooth text and icons, is drawn by
the CPU. Its first opening also reads the toolbar icons and took 2,400,000. Opening the window includes loading
the program. The 96 KiB are the menu's image, the shared object pictures and code. No ISA, image or file format
changed.

### A redraw request during a loan

2026-12-24. `make test-gui-demo-rates` fell from 1,470 flips of the AV workers in 1,800 refreshes to 1,341. The cause was
older than the menu and depended on when the demo took the display. The desktop lost a frame with TERM's last
list in it to the loan and asked TERM to redraw at once. TERM takes any word from the desktop for the loan's end,
so both TERM tasks polled for as long as the demo ran. The desktop now keeps such a request until it has the
display back. Flips in 600 refreshes, with the key that starts the demo moved by 0 to 750 ms:

| | flips | TERM and its watcher |
| --- | ---: | ---: |
| 1801e5a5, 0 to 330 ms | 496 to 503 | 0.1 % |
| 1801e5a5, 500 ms | 472 | 4.0 % |
| the menu, 0 to 330 ms | 456 to 464 | 3.7 to 4.2 % |
| the menu, 500 ms | 496 | 0.1 % |
| with the fix, all nine | 491 to 497 | 0.0 to 0.1 % |

The test reads 1,460 with the fix.

## MUSIC's playhead at a change of bar

2026-12-24, on b6fa8465 with the fix. MUSIC (`system/music`) was started at 48 times, 170,000 clocks
apart, on `build/default.img` with `--graphics v2`, and the step headers were read from the raster at
each refresh. A second set of 48 times, 90,000 clocks later, ran on the fixed build only.

| | Before | Fixed |
| --- | ---: | ---: |
| Start times with a skipped step | 8 of 48 | 0 of 96 |
| Longest time between two steps shown | 28 frames | 19 frames |

There were three causes:

- **Patches merged.** The change of bar uploads 218,624 bytes, which keeps the desktop busy for about 14
  frames, nearly two steps. MUSIC then had two steps to send, and the desktop could take both patches in
  one turn, so only the second was seen. TERM's half-second request made that turn longer. MUSIC now
  sleeps 10 ms after each picture it sends while it plays. That alone left 1 of 48.
- **A patch just too large.** Two merged steps are 80 x 412 pixels, 32,960 bytes, and the packed upload
  holds 32,768. The desktop then sent 412 rows, each its own guarded upload, in about 27 frames. Now only
  the rows that do not fit go that way (`UploadParts`, `system/gui/staging.HC`).
- **An upload refused.** Patches that did not fit together were sent one by one. The first was packed,
  which pins the window's texture until the frame ends, so the next was refused with -6 and the window was
  uploaded again whole. What does not fit now goes before the packed upload.

`make bench-compact-music`, one run each: first sound 1 frame before and 2 after, LIVE button and first
step 6 and 7, second bar 138 and 138, longest step gap 18 and 18. A change of bar still takes about 18
frames, longer than two steps, because of its upload. That was not changed.

## The file explorer

2026-12-24, on 1559bc00 with `/BIN/FILES`. `make bench-files` on `build/default.img` with `--graphics v2`
and an empty second disk. A time runs from the input to the last change in the window.

| | Cycles | Time at 16 MHz |
| --- | ---: | ---: |
| Window opened, all sizes and tree marks shown | 63,600,000 | 4.0 s |
| `/DEMO` shown, 47 items with their kinds and sizes | 36,683,333 | 2.3 s |
| The next row chosen | 2,550,000 | 0.16 s |
| A page further | 6,350,000 | 0.40 s |
| 2 MB copied on the same disk | | 1.1 s |
| 2 MB copied to another disk | | 2.8 s |

RAM in use rises from 3,240 to 3,876 KiB with the window. With one disk the window is complete after
2.9 s. The names are there after 1.55 s, of which about 0.6 s pass before the program runs, while the
desktop starts it. PIXEL, with 62 KB in place of 220, takes 0.2 s there.

What was changed on the way, measured by sampling the running task:

- **One row, not the list.** Each kind and size found redrew the whole list. The first 21 rows of `/DEMO`
  took over 3 s, and 1.75 s with only the row redrawn.
- **The check once a second.** Files used 26 % of the processor at rest in `/` and 17 % in `/DEMO`. It now
  counts again only for about 8 ms, as a folder must be listed to be counted, and works out the menus and
  the status line only after something happened: 9 % and 8 %.
- **One pass for a key.** The row, the buttons and the status line are drawn together, and a changed menu
  goes to the desktop when the keys pause. In `/`, where each row changes the menus, a key took 300 to
  370 ms to show in full and now takes 200 to 235.
- **Another disk.** The kernel keeps the allocation table of one disk and reads it anew at each turn to
  another. Copies go in blocks of 64 KB in place of 16, and 200 KB to another disk took 1.0 s in place of
  1.3 or more. The check visits each disk once.

## Damaged names left out by the kernel

2026-12-24, on d5ed6208. The kernel now checks each stored name before it lists it. `make bench-files` as
above, one run for each kernel. As a kernel's layout alone moves these times, each was also built with 256
bytes of padding, and the new one with 768.

| | Before | After |
| --- | ---: | ---: |
| Window opened, all sizes and tree marks shown | 62,800,000 to 63,600,000 | 66,400,000 |
| `/DEMO` shown, 47 items with their kinds and sizes | 35,683,333 to 36,683,333 | 35,816,666 to 36,966,666 |

The window is complete about 0.2 s later, 5 %, as it lists every folder in `/` for the tree marks and counts.
`/DEMO` does not change beyond its spread. Looking at each name once in place of twice brought the opening
from 66,400,000 to 67,200,000 cycles to 66,400,000.
