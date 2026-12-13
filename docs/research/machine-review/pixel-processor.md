<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->
# Graphics V2 pixel processor · implementation references

[Machine review](README.md) · [Trace one group](index.html#pixel) ·
[PP ISA](../../../spec/graphics/pixel-processor-v1.md) ·
[Command list](../../../spec/graphics/command-list-v1.md) · [Managed TRAM](../../adr/0041-managed-tram.md)

Start with **one four-lane array**. The GBA drawer has the closest match for the tiled
address calculations. PSX shows how a pixel pipeline handles a texture miss. Vortex shows
how to split shared instruction control from repeated integer logic. None of these cores
implements the CONS-32 word. Keep the issue, forwarding and band commit rules local.

## First experiment

Replay **Flux affine @156** through a proposed synchronous memory schedule before sizing
the arithmetic. The [software study](../perf-log.md#what-to-take-to-rtl) counted 76,800
FETCH groups and a same-word dependency in every group. With four single-read byte banks
selected by address modulo four and identical addresses broadcast, it estimated 126,772
extra read rounds, or **2.65 rounds per group** including the first. This estimate belongs
to that bank mapping. The simulator charges two PP cycles per group for this program.
Neither figure establishes FPGA timing.

Compare that baseline with fetching aligned words and steering their bytes to the lanes.
Count unique words, collisions, returned bytes used, cycles waiting for fills, cycles waiting
for operands and completed groups. Repeat with the **Flux tunnel** register reads, affine
tiles and overlapping sprites. COPBLIT2 and LIBG2 TEXT exercise the CP and cannot measure PP
throughput. Record the clock, RAM ports and replication, ALMs, M10Ks, DSPs and slack before
choosing a layout. A second array remains an open question.

## Where to look for each function

### Sampling and memory

| Function | Pinned circuit to inspect | CONS-32 implementation boundary |
| --- | --- | --- |
| `LIN`, `AFF` | GBA [mode 2 stepping and bounds](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_mode2.vhd#L117-L175) and [its caller](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_gpu_drawer.vhd#L1129-L1157) | Compute the signed 52-bit AX and AY seeds at row setup. Lane k adds 2k × (PA, PC). Step groups by 8 × (PA, PC). Floor by 2¹⁷ only at sampling. Recompute for ROWTAB changes and respect the sprite origin. |
| `TILE` | GBA [mode 0 map and flips](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_mode0.vhd#L175-L211) and [nibble selection](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_mode0.vhd#L285-L306) | The 16-bit entry has a 10-bit tile, two flips and a four-bit bank. Read the map before the 4 bpp tile. Keep the 13-bit tile wrap and transparent zero. Return an index before RGB palette lookup. |
| `SPR` | GBA [object row offsets](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_obj.vhd#L485-L523) and [tile and column offsets](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_obj.vhd#L584-L626) | Use U24–U27 and the CONS-32 matrix. Clip the source point, flip across the full sprite, then address the tile and nibble. The CP already supplies the descriptor. Omit GBA object scanning and priority logic. |
| `TEX`, `REG` | PSX [tag comparison and packed texels](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/gpu_pixelpipeline.vhd#L380-L429) and [stall and miss handling](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/gpu_pixelpipeline.vhd#L530-L570) | Read a byte or the even-low / odd-high nibble. Only TEX accepts signed register coordinates. Check wrap, negative coordinates and extent bounds. PSX filter taps have different semantics from four independent lanes. |
| Managed miss | Vortex [request context and reply ID](https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/hw/rtl/tex/VX_tex_fetch.sv#L78-L133) | Start with one outstanding group. Hold its mask, word and lane destinations until replies arrive. Add tags only for concurrent work. A valid miss waits for data. Ignore a hint without changing output. Explicit scratch LOAD still copies. |
| `DST`, `OUT` | CONS-32 [group tests](../../../tests/components/gfx2_pp_run_test.c) | Retain the pre-run band word for DST. Accumulate the last enabled OUT byte per lane. Write one aligned 32-bit group with four byte enables. A later draw observes committed bytes in list order. |

### Program and integer lanes

| Function | Starting circuit | What to keep small |
| --- | --- | --- |
| FETCH / ALU `NOP`, `LDI`, `LDU`, `LDX`, `LDY` | [Program layout](../../../spec/graphics/pixel-processor-v1.md#program-words) and [Vortex lane instantiation](https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/hw/rtl/core/VX_alu_int.sv#L185-L213) | One shared sequencer for 1–16 words. Decode the two 32-bit slots once. Broadcast immediates and selected uniforms. Derive x from group and lane. Each NOP leaves its slot idle. No warp scheduler is needed. |
| `ADD SUB AND OR XOR SHL SHR SAR` | [Local CPU ALU](../../../fpga/processor/cons32_alu.sv) and [Vortex shifts and logic](https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/hw/rtl/core/VX_alu_int_lane.sv#L51-L80) | Compare a 32-bit adder and logic path with a shared shifter. Use only five shift bits. Drop CPU flags, bitfields and full-width multiplication. |
| `MUL16` | [Vortex parameterised multiplier](https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/hw/rtl/libs/VX_multiplier.sv#L16-L49) | Unsigned low 16 × 16 → 32. Compare a time-shared multiplier with lane-local products. Include pipeline stalls and check DSP inference. Measure row setup separately. |
| `MIN MAX CMPEQ CMPLT CMPGE KEY SEL` | [Lane arithmetic tests](../../../tests/components/gfx2_pp_alu_test.c) | Share equality and signed comparison results. KEY tests inequality. SEL reads P. Each lane starts with P set and eight 32-bit registers zeroed logically. FETCH leaves P unchanged. |
| `BANK REMAP` | GBA nibble selection above and the [PP ALU contract](../../../spec/graphics/pixel-processor-v1.md#alu-slot) | BANK preserves zero, otherwise adds 16 × (b & 15) to a. Concatenation only works for a nibble. REMAP selects one of four 256-byte tables using the low byte of a. Budget four unrelated indices, including collisions. |

## Trace before fitting

Clip the first and last lanes of group x = 4…7. Start with `LDX R1` and `LDY R2` paired
with FETCH NOP. Active lanes 1 and 2 now hold x coordinates 5 and 6 in R1 and a valid y
in R2. Arrange an 8 bpp texture so those pixels read 7 and 0.

1. Pair `TEX.REG R1 ← (R1,R2)` with `KEY R1,0`. Capture the old coordinates. Delay
   one reply. Keep the word associated with its group until both active values are available.
   KEY sees 7 and 0, so only lane 1 has P set. An ALU reading old R1 would enable both lanes.
2. Pair FETCH NOP with `OUT R1`. Only byte enable `0010` (lane 0 at bit 0) may assert.
   A band word of `0x44332211` becomes `0x44330711`. Verify no double issue under backpressure.
3. In a separate run append `DST R3` with `OUT R3`. The second enabled OUT restores
   lane 1 to `0x22`. Reading the pending output instead would leave `0x07` there.

Also run [negative affine cases](../../../tests/components/gfx2_pp_affine_test.c),
[exact numerators](../../../tests/components/gfx2_pp_numerator_test.c),
[tiles](../../../tests/components/gfx2_pp_tile_test.c),
[sprites](../../../tests/components/gfx2_pp_sprite_test.c) and
[cache coherence](../../../tests/components/gfx2_cache_test.c).
Use the resulting pixel values for correctness. Keep throughput observations separate.

## Source status

These are study links. No HDL has been imported or fitted. The
[GBA](https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/LICENSE) and [PSX](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/LICENSE) repositories contain GPLv2 text.
The cited VHDL files lack an explicit file-level grant for later versions. Keep them for
study pending provenance review. [Vortex](https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/LICENSE) carries Apache-2.0 notices.
Check its includes, configuration and dependent modules before considering reuse.
Record exact sources, terms and notices in [provenance](../../provenance/sources.md)
before incorporating any external code.
<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
