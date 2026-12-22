<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact managed texture pipeline

Clock transfers at the rising 64 MHz graphics edge. Synchronous reset
cancels pending requests, replies and group results. All external port
widths and directions in the [port list](../../fpga/mister/compact-ports.md)
stay unchanged. The private PP input texture_mode selects ordered
prefetch of managed TEX instructions. The adapter holds this selection
through the last group. Local fetches, DST, maps, sprites, REMAP and
multiple exports continue through the original ordered path.

Each demand valid and ready edge transfers one masked vector of four
24-bit byte addresses. A done edge returns exactly one in-order vector
or a fault. Consecutive transfers and replies are permitted. No tags
cross the device boundary. The cache may accept a younger request while
an older hit advances to the banks. It drains earlier reads before a
miss, split, disabled request or scratch operation can take over. Each
conflicting vector owns its banks until its final lane has returned.
Invalidation has priority over tag comparison. A hit is ordered at that
comparison. Later invalidations affect later comparisons.

Inside the engine, preserve instruction and group order. Texture requests
may lead execution while coordinates are independent. Register-relative
coordinates wait for older writers. Every accepted texture consumes one
reserved reply slot. A fault retires after older results, suppresses
younger writes and parks the adapter until reset. A blocked output holds
its address, mask and data. Setup and band changes drain outstanding
groups. The CP and guest ISA need no new instructions.

## Implementation and verification

One registered vector can wait at the cache input. Its first live lane
selects a sector. Both tags are read together. A single-sector hit
advances to a separate register feeding the TRAM banks, freeing tag
lookup for the next vector. Returned data is latched before leaving
the cache. A split vector uses the original per-sector accumulator.
Bank conflicts still cost extra clocks. Unallocated scratch bytes stay
zero, and explicit scratch reservations still occupy their physical ways.

The [PP adapter](../../fpga/graphic/compact/pp_texture.svh) tracks
binding changes against each loaded instruction. Up to four groups can
be in flight. The [engine](../../fpga/graphic/compact/pp_prefetch.svh)
queues eight instruction pairs with their coordinates, lane enables,
format, nibble selectors and register destinations. Eight reply slots
cover the worst case of one TEX per pair. Replies have no separate
ready wire. Each request already has a slot when accepted. The sampler
reuses the current fixed-point affine seed for repeated lookups within a
group and advances it for an adjacent group on the same row. Configuration
writes invalidate the seed. Register-relative loads wait for older pairs.

The [cache test](../../fpga/test/compact/input_cache_test.sv) checks
192 consecutive resident requests with one response per clock after
startup and another 256 vectors mixing conflicts, split sectors, partial
coverage and empty masks. The [PP test](../../fpga/test/compact/pp_pipeline_test.sv)
withholds all responses until four groups have requested samples. It
then returns all four in consecutive cycles against a stalled writer.
Injecting a fault on the third returns two successful groups and one
terminal error. The fourth never writes. The [band tests](compact-v2-band-pipeline.md)
cover export in isolation and arbitration with the PP.

A separate differential replay compared 1,776 generated programs of
1 to 16 pairs at 95,181 groups with build 50e. The 61,440 packed writes
matched exactly. All 180 COPBLIT frames matched in ordered reads and
ordered writes, as did the four demo captures with and without added
DDR stalls. The table uses 64 MHz, no injected DDR stalls and times
from CP dispatch through retirement. The demo replays exclude guest
setup, display cadence and other DDR clients.

| List | 50e ms | 51 ms |
| --- | ---: | ---: |
| 640×480 OUT including export | 3.765 | 1.388 |
| 640×480 LDX then OUT including export | 3.765 | 1.388 |
| AFTERGLOW opening | 40.81 | 22.63 |
| AFTERGLOW Velvet | 49.88 | 38.02 |
| COPBLIT mean over 180 frames | 5.29 | 4.20 |
| COPBLIT2 wire | 5.82 | 5.82 |

The opening still issues 140,928 texture requests and 1,147 refills.
The title program takes 887,167 clocks compared with 1,613,969 on 50e.
The 640×480 fill still occupies the PP for 76,840 clocks. Its 38,400
packed writes were checked pixel by pixel with no DDR readbacks.
The two banks can render and export concurrently. Each export now
takes one scratch word per clock and one packed write per two clocks
within aligned rows with no stalls. The pipelined hit rate applies to
independent conflict-free requests. Address generation, instruction
dependencies and the execution back end still limit shader throughput.

## Full board fit

Quartus 23.1std.1, standard fit, seed 7, unchanged 128 MHz SDRAM
and 64 MHz graphics clocks. Build 51 passed all corners. Worst paths
to or from the PP had +0.375 ns setup slack and +0.121 ns hold slack.
The board passed the pin audit (145 physical, zero virtual), 1,240
isolation report rows and 408 SDRAM pin checks. All 46 compact checks,
the integrated software probe and cold boot through the shell passed.

| Metric | 50e | 51 |
| --- | ---: | ---: |
| ALMs required out of 41,910 | 30,672 | 31,018 |
| ALMs in final placement | 33,924 | 34,319 |
| Graphics placed ALMs | 15,350.8 | 15,869.8 |
| PP including adapter, placed ALMs | 5,262.4 | 5,656.0 |
| Blitter placed ALMs | 647.0 | 607.1 |
| Input store placed ALMs | 1,508.2 | 1,494.6 |
| Registers | 28,866 | 29,635 |
| M10Ks out of 553 | 374 | 372 |
| DSP blocks out of 112 | 60 | 60 |
| Worst setup slack in ns | +0.286 | +0.223 |
| Worst hold slack in ns | +0.076 | +0.078 |

## Live demo

The physical MiSTer ran the normal `run afterglow` command on 50e
and then on 51 with the same demo disk. Both returned to the shell
with exit code 0. Framebuffer samples changed during playback.
This run does not give a measured application FPS for build 51.
The demo disk and launcher reside under /tmp on the board and will
need to be restored after a reboot. The core is saved on the SD card.
