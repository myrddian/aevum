<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 on MiSTer · build 51

[Full-size diagram](compact-graphics.svg) · [Whole machine](compact-v2.svg) ·
[Inside the CP](compact-cp.md) · [Inside the PP](compact-pp.md) ·
[Compact profile](../../../spec/devices/mister-compact-v2.md) ·
[RTL connections](../../../fpga/graphic/compact/v2_review.sv)

![Control, local memory and DDR3 connections of the compact V2 graphics core](compact-graphics.svg)

At RTL checkpoint `33b5caff`, **the CP schedules work, the PP shades pixels in local
memory and the blitter moves completed bands to VRAM**. A managed texture miss takes
a separate path through the input refill unit. Neither the CP nor the PP has a direct
DDR3 port. All graphics blocks after the registered guest interface run at 64 MHz.

## Follow a textured draw

1. **Submit.** The 16 MHz CPU or a DMA list writes the free descriptor bank at
   `0xF0260000` and command bank at `0xF0264000`. Each of the two
   [slots](../../../fpga/graphic/compact/cp_store.sv) holds 16 KiB of descriptors and
   4 KiB of commands. A write of 1 to `0xF005C30C` commits the slot.
   The [controller](../../../fpga/graphic/compact/vr_control.sv) manages ownership
   and publication. The [CP](../../../fpga/graphic/compact/cons32_cp.sv) checks
   metadata for upload conflicts, then checks commands as it executes them.
2. **Issue.** The [CP adapter](../../../fpga/graphic/compact/vr_cp.sv) broadcasts
   one registered word to both engines. Only the selected engine accepts it.
   Operations 0, 1 and 2 configure the PP, launch a pixel group or fetch a row word.
   Operation 3 sends a blitter packet, one 32-bit word per acceptance, six in total.
   A blocked issue stays in the register. The [scoreboard](../../../fpga/graphic/compact/cp_score.sv)
   tracks up to eight outstanding groups and checks dependencies before allowing overlap.
3. **Sample.** One [four-lane PP](compact-pp.md) runs a
   [pixel program](../../../spec/graphics/pixel-processor-v1.md) for adjacent x coordinates.
   An explicit lookup uses the local input or map store. A managed lookup sends up to
   four 24-bit VRAM byte addresses to the input cache. A miss requests a 128-byte
   sector from the fabric. A tile lookup can need a map read before its texel address
   is known.
4. **Shade.** The [PP adapter](../../../fpga/graphic/compact/vr_pp.sv) can fetch the
   old destination with `DST`. It writes `OUT` as four indexed bytes with a lane mask.
   All these destination accesses stay in the selected output band.
5. **Export.** At `ENDB`, the [CP](../../../fpga/graphic/compact/cp_draw.svh) selects
   the bank, target, pitches and visible extent. The
   [blitter](../../../fpga/graphic/compact/vr_blitter.sv) queues four 32-bit words,
   aligns pairs into masked 64-bit writes and waits for the final reply. The compact
   profile [rejects explicit STORE](../../adr/0058-compact-band-output.md).
   `LOAD` moves VRAM into input or map TRAM. `MOVE` stays in local memory. Ordinary
   VRAM blits use the fabric directly.
6. **Present.** At guest blank the controller can publish a finished result.
   [Scanout](../../../fpga/graphic/compact/vr_scanout.sv) reads an indexed raster,
   [applies Copper palette changes by row](../../../fpga/graphic/compact/linear_display.sv)
   and packs 32 XRGB8888 pixels at a time into the alternate framebuffer. The MiSTer
   scaler reads that buffer after a switch at scaler blank. The CP can start another
   list before the scaler switches.

## What can run together

The two command slots, two local bands and two scaler framebuffers have separate owners.
A command slot holds work, a band holds a few rows and a framebuffer holds a complete
expanded image. Raster pages in VRAM are separate again.

| Local storage | Physical organization | Access |
| --- | --- | --- |
| [Input](../../../fpga/graphic/compact/cons32_input_tram.sv) | 64 KiB, eight byte slices | Explicit scratch and the managed cache share the same bytes. |
| [Map](../../../fpga/graphic/compact/risk_mapram.sv) | 16 KiB, four 16-bit banks | Independent lane lookups. A partial blitter write preserves the untouched byte. |
| [Bands](../../../fpga/graphic/compact/risk_bands.sv) | Two 32 KiB banks, four byte lanes per word | One shared read port and one shared write port. |

The [scratch arbiter](../../../fpga/graphic/compact/vr_scratch.sv) can accept a PP
write to B while the blitter reads A. Two band reads still contend for the read port.
The CP also checks memory dependencies. For example, the
[hazard test](../../../fpga/test/compact/band_hazard_test.sv) holds an export at
VRAM offset zero in flight. The next band can use a managed texture at `0x800000`
and a row table at `0x801000` with the test's four-byte target stride. Moving the
texture to zero makes the draw wait. Moving the row table to zero stalls the row fetch.

The [refill unit](../../../fpga/graphic/compact/vr_refill.sv) uses 64 two-way sets,
512 bytes per line and four independently valid sectors per line. An explicit write
reserves its physical line until reset. With both ways reserved, the refill unit
extracts the requested bytes directly from the returning burst. A completed blitter
or upload write invalidates the matching managed sector.

## Four clients share the DDR3 bridge

The [fabric](../../../fpga/graphic/compact/vr_fabric.sv) grants requests in round-robin
order. It tracks one outstanding transaction. A display-protected write yields its
turn. Read data fans out on one 64-bit bus and only the owner receives a valid beat.

| Client | Reads | Writes |
| --- | --- | --- |
| VIDEO | 128-byte indexed raster lines | 16 single-beat writes per framebuffer packet |
| FILL | 128-byte managed sectors | None |
| BLIT | Aligned 128-byte VRAM bursts | Masked 64-bit beats, including band export |
| DRAIN | None | One aligned 32-bit half of a 64-bit beat |

The [upload drain](../../../fpga/graphic/compact/vr_drain.sv) has a physical
256-word queue. The controller tracks a separate guest-visible level capped at
16 words. Zero level alone does not establish completion. Poll for `IDLE`.

The [bridge](../../../fpga/graphic/compact/vr_ddr_bridge.sv) issues a 16-beat read
or a single-beat write on the MiSTer DDRAM interface. A write reply records port
acceptance, with one reply after the last beat of a framebuffer packet. The
interface has no separate physical write confirmation. VRAM starts at physical
byte address `0x30000000`. The scaler buffers start at `0x31000000` and `0x31400000`.
These addresses belong to the DDR bridge and scaler, outside the guest memory map.

## Worked example · one aligned 640 × 480 frame

At 640 indexed bytes per row, a 32 KiB band holds 51 complete rows. Nine full
bands and a final 21-row band cover the frame. Assuming aligned contiguous rows
and one export and scanout per frame, the payload is as follows.

| Operation | Transfer count | Bytes |
| --- | ---: | ---: |
| Blitter reads local band RAM | 76,800 × 32-bit words | 307,200 |
| Blitter writes VRAM | 38,400 × 64-bit beats | 307,200 |
| Scanout reads VRAM | 2,400 × 128-byte bursts | 307,200 |
| Scanout writes the scaler buffer | 9,600 × 128-byte packets | 1,228,800 |

The last three rows total **1,843,200 bytes per frame** on the core's DDR port,
or **110.592 MB/s** at 60 such frames per second. This excludes the scaler's own
reads, texture misses, uploads, additional blits and protocol overhead. It is a
payload calculation. See the [isolated band export measurements](../compact-v2-band-pipeline.md)
for the narrower blitter test.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
