<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2

Graphics V2 is the only graphics hardware in ÆVUM 32. The CPU never writes pixels into video memory. It writes command lists, and a command processor runs each list against a 16 MiB video memory (VRAM). A programmable four-lane pixel processor draws into small on-chip band buffers, and each finished band goes to VRAM. The display shows one indexed raster from VRAM through a 256-colour palette, which a Copper list can change per row, or a 32-bit true-colour raster that the scaler reads directly. The MiSTer board's RTL defines the contract, and the C17 model in `hardware/devices/gfx2_*.c` follows it ([V2 is the only graphics hardware](../decisions.md#v2-is-the-only-graphics-hardware-owner)).

![Graphics V2 data flow: the CPU writes lists, uploads and Copper banks over the guest bus; the command processor drives the pixel processor and blitter; the pixel processor samples on-chip TRAM, which caches VRAM, and writes output bands that ENDB exports to DDR3 VRAM; the display reads one indexed raster, applies the palette and Copper, and feeds the MiSTer scaler, beside a separate startup text console](../diagrams/graphics-dataflow.svg)

The diagram shows the four ways data moves. Assets go from RAM to VRAM through the upload window. Lists go from RAM to the command processor through the list windows. Pixels go from TRAM through the pixel processor into output bands and then to VRAM. The display reads the finished raster from VRAM. A compute result can also come back to the CPU through the download FIFO.

## Parts and sizes

| Part | Size | What it holds |
| --- | --- | --- |
| VRAM | 16 MiB, in the board's DDR3 | Surfaces, rasters, tables, palettes and numerical results |
| Input TRAM (tile RAM) | 64 KiB | Explicit scratch, and the managed cache of VRAM |
| Map RAM | 16 KiB | Explicit tile-map entries for `TILE` fetches |
| Output TRAM | Two 32 KiB band buffers | The band being drawn and the band being exported |
| List slots | Two, A and B | Each holds 1,024 command words and 256 descriptor slots of 16 words |
| Display Copper | Two 8 KiB banks of 1,024 pairs | Per-row palette changes |
| Palette | 256 entries of 24-bit RGB | The colours of the raster's 8-bit indices |
| Upload FIFO | 16 words architectural, 256 physical | Words on their way from the CPU to VRAM |
| Download FIFO | 16 words | Words of a compute result on their way to the CPU |

Software reads the memory sizes from `TRAM_INPUT_SIZE`, `TRAM_MAP_SIZE`, `TRAM_OUTPUT_SIZE` and `VRAM_SIZE` at `F005C360` to `F005C36C`. `TRAM_OUTPUT_SIZE` reports one bank, 32,768 bytes. Sizes are fixed for the life of a machine.

| Clock | Rate | Domain |
| --- | --- | --- |
| Graphics | 64 MHz | Command processor, pixel processor, blitter, TRAM, display |
| CPU and CSC (the central system controller that owns the bus) | 32 MHz | Register and window accesses |
| Display blank | 60 Hz of guest time | IRQ 6, Copper latch, flips |

The reference emulator times the CPU at 16 MHz and models the graphics work with a cost formula. The board needs no cost model: it runs each list until it finishes.

## Finding the device

Probe before touching any register. `SYSTEM_FEATURES` reads 24 (bit 3 selects V2, bit 4 reports the I/O adapter), `GFX_VERSION` at `F005C300` reads 2, and `GFX_STATUS` bit 10 marks the inline command processor. The pair of `SYSTEM_FEATURES` = 24 and STATUS bit 10 identifies the board layout. The capability word at `F005C370` advertises optional features. The board and the model both read 63, all six bits set:

| Bit | Feature |
| --- | --- |
| 0 | Long programs (up to 256 pairs), loops and numerical bands |
| 1 | One-shot compute job and the download FIFO |
| 2 | `VTAB` and `VPAL`: load tables and palettes from VRAM |
| 3 | DMA list `COPY` may hold its source or destination fixed, so a list can drain the download FIFO or fill the upload window |
| 4 | Signed and wide `TEX` inputs: signed byte, halfword or word |
| 5 | The true-colour raster: `RASTER` bit 1 selects 32-bit XRGB8888 raster pages |

The `emulator_1` and `emulator_2` profiles survive only as compatibility builds for old programs and benchmarks. No test runs on them.

## Registers and windows

| Address | What it is |
| --- | --- |
| `F005C300–F005C36C` | Graphics V2 registers: version, control, status, commit, frame counters, upload and sizes ([mmio-v14](../../spec/devices/mmio-v14.md#register-page)) |
| `F005C370–F005C38C` | Capability word, compute job and download FIFO ([pp-compute](../../spec/graphics/pp-compute.md#one-shot-compute-and-readback)) |
| `F005C09C` | `DISPLAY_COPPER`: bit 0 enables, bit 1 selects the bank |
| `F005C010` | `RASTER`: bit 0 selects 640 × 480 or 1024 × 768, bit 1 the true-colour raster |
| `F005C0B0` | `GRAPHICS_RELEASE`: stop, discard queued work and abort an upload |
| `F0258000–F025BFFF` | Display Copper banks 0 and 1 |
| `F0260000–F0263FFF` | Descriptor bank, the producer slot: 256 slots of 16 words |
| `F0264000–F0264FFF` | Command-list bank, the producer slot: 1,024 words |
| `F0270000–F027FFFF` | Upload window, write-only. The address within it is ignored |

All registers take aligned full-word accesses. The address map is in [bus memory v9](../../spec/bus/memory-v9.md#graphics-block-ram-window).

## The frame model

Command lists run freely. Software decides how much work a frame holds, and nothing promises that it fits in one blank ([free-running command lists](../decisions.md#free-running-command-lists)).

1. The CPU fills the producer slot with commands and descriptors, then writes 1 to `COMMIT` at `F005C30C`. The slot freezes until the command processor takes it.
2. When the renderer is free, it starts the committed list on any edge. `FRAME_STARTED` counts up and IRQ 9 rises. The CPU gets back a writable slot holding the bytes it just submitted, so it can edit descriptors in place. On the board the device copies the running bank into the released one after each start, 5,120 words at two graphics clocks each, and a queued commit starts only when that copy has ended.
3. The list runs to `END`. The frame state becomes COMPLETE only when the PP and blitter have finished and every write is visible to later readers.
4. At the next blank the display takes the finished result once, flips the raster pair if the frame asked for it, increments `FRAME_PUBLISHED` and raises IRQ 10. A frame with no flip still counts as published.
5. IRQ 6 rises at every blank, whether or not anything changed.

There are two list slots: one runs while the CPU fills the other. The display never shows a partial frame, because the flip waits for completion and happens only at blank. A slow frame keeps the previous picture on screen. `FRAME_STARTED` may run two ahead of `FRAME_PUBLISHED`, so wait for a particular frame by comparing `PUBLISHED_COMMIT` with its commit stamp. Upload, display and command processing make progress independently, so a full upload FIFO never freezes the display ([separate graphics MMIO, presentation and dispatch](../decisions.md#separate-graphics-mmio-presentation-and-dispatch)).

**Errors.** The board checks each command as it executes rather than before the list starts. Software therefore checks lists and descriptor ranges before it commits. A list error stops that frame. Status bit 9 is set, `COMMIT_RESULT` holds the error code and the list word index, and the frame is not published, though VRAM writes made before the error stay. `GRAPHICS_RELEASE` or a new commit clears a list error.

**Device LOST.** A severe fault on the board, an engine memory error (code 10, ENGINE), an upload drain fault or a scanout fault, loses the device's state instead of needing a machine reset. The device sets `GFX_STATUS` bit 11 (LOST), resets its engines without clearing VRAM, drops the running list, any open upload and replay, and raises IRQ 10 once without a publication. `COMMIT` and an upload open are refused while LOST. Software rebuilds its surfaces, writes `GFX_CONTROL` bit 2 to clear LOST and commits again. The C model never loses the device by itself, but a write of `GFX_CONTROL` bit 3 sets LOST for tests ([mmio-v14](../../spec/devices/mmio-v14.md#compact-prototype-device-lost), [kernel v15](../../spec/abi/kernel-v15.md#device-lost)).

**Stopping.** `GFX_CONTROL` bit 0 (STOP) prevents new starts. Bit 1 (ONCE) makes the next start set STOP, so the list runs exactly once. `GRAPHICS_RELEASE` sets STOP, discards queued work, disables the Copper and aborts an open upload. Work already accepted still completes.

## The command processor

The command processor (CP) walks one list, binds state, dispatches rectangles to the pixel processor (PP) and sends transfers to the blitter. It never touches pixels itself. A scoreboard lets later work overlap earlier work only when their memory ranges do not conflict, so the result always equals running the commands one at a time.

A command is a header word (opcode in bits 31:24, argument count in 23:16, immediate in 15:0) followed by its arguments. Descriptor slots have fixed classes: slot 0 is the frame descriptor (raster pages and flip flags), slots 1–31 are surface descriptors, and slots 32–255 hold programs, tables, uniforms and transfer descriptors.

| Group | Commands |
| --- | --- |
| Flow | `END`, `JUMP`, `CALL`, `RET`, `LOOP`, `ENDL`, `SKIPZ`. Jumps and calls only go forward, calls nest 4 deep and loops 2 deep |
| State | `SURF` binds a surface to S0–S7, `PROG` selects a program, `UNI` and `UNIL` set uniforms, `ROWTAB` binds a per-row uniform table, `RTAB` binds a remap table |
| Dispatch | `BANDS` opens a band target, `DRAW` and `DRAWD` run the program over a rectangle or a sprite's box, `ENDB` closes the band |
| Transfers | `LOAD` (VRAM to TRAM, or a hint), `MOVE` (TRAM to TRAM), `COPY`, `KEY`, `FILL`, `EXPAND` and `LINE` (VRAM to VRAM) |
| Tables | `VTAB` loads a table T0–T3 from VRAM, `VPAL` stages 16 or 256 palette entries for the next blank |
| Sync | `FENCE` finishes all earlier work before later work starts |

A list may decode at most 4,096 commands per frame. The exact encodings, limits and error codes are in [command-list v1](../../spec/graphics/command-list-v1.md).

### Bands and automatic output

The PP never writes VRAM directly. `BANDS` names an 8-bit VRAM target up to 1,024 pixels wide and a band height. The CP then runs the band body once per band, alternating between the two 32 KiB output buffers, and `ENDB` stores each finished band to the target. The band height must fit the buffer: the width rounded up to 4, times the height, is at most 32,768 bytes. Band buffers are not cleared, so a body draws its backdrop first.

`ENDB` is the only path from the PP's output to VRAM. An explicit `STORE` (opcode 0x31) decodes but fails with the recoverable TRANSFER error 7. One writer fixes the source bank and the row layout ([automatic band output](../decisions.md#automatic-band-output)).

Passes chain through VRAM. Draw pass 1 into an offscreen VRAM surface, `FENCE`, then bind a managed view of the same bytes and sample it with `TEX` in pass 2. Only a raster flip changes what the display shows.

## The pixel processor (PP64)

![The PP64 pixel processor: the command processor loads up to 256 instruction pairs and issues four-pixel groups into 8 or 12 group contexts; the pair-issue stage sends FETCH slots to the sampler and ALU slots to four lanes of 16 registers each; the sampler reads input TRAM and map RAM, lanes look up tables T0–T3, and results go in order to the output band banks](../diagrams/pp64.svg)

The PP is one SIMD array of four lanes that share one program. A program runs once per group of four adjacent output pixels: lane k handles pixel x = 4g + k of group g. Each lane has its own registers and its own pixel coordinate, and nothing passes between lanes, groups or rows. Group order therefore never changes a result ([four-lane PP64](../decisions.md#four-lane-pp64)).

### Programming model

| Item | Value |
| --- | --- |
| Lanes | 4, one pixel each |
| Program length | 1 to 256 instruction pairs, in descriptor slots 32–255 |
| Instruction pair | A FETCH slot and an ALU slot, issued together |
| Registers | R0–R15 per lane, 32 bits, zero at the start of every group |
| Predicate | P, one bit per lane, set at the start of every group |
| Uniforms | U0–U31, shared, set by the CP. U16–U27 are sampling parameters |
| Tables | T0–T3, 256 bytes each |
| Loops | `REPEAT` … `ENDREP`, two levels, fixed counts up to 256 |
| Output | `OUT` writes an 8-bit index where P is set. `RESULT` writes 8, 16 or 32 bits to a numerical band |

**FETCH** reads a sample into a register. `TEX` samples a surface. `TILE` and `SPR` are fused tile-map and sprite samples. `DST` reads the byte already in the output buffer. A coordinate mode picks the sample point: `LIN` (pixel plus scroll), `AFF` (an exact affine transform) or `REG` (two registers). With capability bit 4 set, `TEX` can also assemble a signed byte, an unsigned or signed halfword, or a word from consecutive bytes.

**ALU** operations are integer: add, subtract, logic, shifts, a 16 × 16 multiply, signed minimum and maximum, select by P, compares that set P, palette-bank and colour-key helpers, `REMAP` through a table, and loads of immediates, uniforms and coordinates. Within a pair, the FETCH result is visible to the ALU slot.

**Loops** have no arbitrary jumps. `REPEAT` takes a fixed count and `ENDREP` closes the body, and registers and P carry across each pass. Because the count is fixed, the expanded length of a program is known before it runs. The encodings are in the [pixel-processor ISA](../../spec/graphics/pixel-processor-v1.md) and the [compute extension](../../spec/graphics/pp-compute.md).

### Tables

T0–T3 act as small functions. `REMAP` reads byte i of a table in one step, and each lane has its own copy so four lookups happen at once. `RTAB` binds a table from four descriptor slots. `VTAB` loads 256 bytes from VRAM. Larger tables live in VRAM and are read through `TEX`.

### Numerical bands

A band can hold numbers instead of colour indices. `BANDS` selects byte, halfword or word elements, and one full-size `DRAW` per band ends with a single `RESULT`. The output goes to an offscreen VRAM surface, where a later pass can sample it or the CPU can read it back. Only indexed raster pages can be displayed.

### Scheduling

The board keeps 8 groups in flight by default and 12 as a build option. Both expose the same guest contract. Each group context holds a PC, a lane mask, P, two loop frames and two sample slots.

- The oldest ready group wins selection, and at most one pair per group executes at a time.
- The sampler and the ALUs can serve different groups in the same cycle.
- A `LIN` or `AFF` fetch can start one pair ahead. A `REG` fetch waits until its coordinate registers are written. Lookahead never crosses `REPEAT` or `ENDREP`.
- Groups retire in order. The CP returns a group's credit only after its last band write is accepted.

Work goes to more contexts rather than more lanes: each extra lane would multiply the TRAM and output traffic ([PP64 scheduling](../decisions.md#pp64-scheduling)).

### Compute and readback

Capability bit 1 adds one compute job at a time. Submit it at `F005C374` with the renderer, commit queue and upload idle. The job draws into the working bank without flipping, publishing or changing the frame counters. When it completes, the CPU sets the visible byte range and pops little-endian words from `F005C38C`, waiting until `F005C388` shows enough words. Each job has a fresh nonzero token, and a stale token cannot expose old data. A DMA list with capability bit 3 can drain the FIFO into RAM.

## Managed TRAM

TRAM is small, so the PP normally samples through a managed view: a surface descriptor with the MANAGED bit set, naming bytes in VRAM. Input TRAM then acts as a cache of VRAM ([managed TRAM is a cache](../decisions.md#managed-tram-is-a-cache-owner)).

| Property | Value on the board |
| --- | --- |
| Capacity | The 64 KiB input store, shared with explicit scratch |
| Organisation | 128 lines of 512 bytes in 64 two-way sets |
| Refill | 128-byte demand transfers from VRAM on a miss |
| `LOAD` to a managed view | An advisory hint, never required |
| Invalidation | Uploads, VRAM transfers and band stores invalidate matching lines |

Dropping every hint must not change any result: demand always wins, and a miss only costs time. Explicit scratch keeps its own meaning. Lines that explicit writes reserve stay reserved until reset, and a managed read still returns VRAM data if both ways are reserved. Associativity and line size are invisible to the guest.

## Uploads and page locks

The upload window is the only path from RAM to VRAM. Write `UPLOAD_DEST` and `UPLOAD_LENGTH` (both multiples of 4), write 1 to `UPLOAD_CONTROL` to open, then push words to `F0270000`. Words fill the range in ascending order, and `UPLOAD_STATUS` moves from OPEN to DRAINING to IDLE. Poll for IDLE before relying on the bytes.

VRAM is locked in 64 KiB pages: an upload must not touch a page that the pending list, the running list or the frame awaiting display can reach. The board's hardware keeps no locks and never refuses or defers an upload for this. The kernel's lock tracker checks it in software instead, and refuses an upload to a held page ([kernel v15](../../spec/abi/kernel-v15.md)). Software uploads into a spare region and switches descriptors at its next commit. Backpressure from a full FIFO delays only the write that pushes. The details are in the [upload window](../../spec/devices/mmio-v14-upload.md).

## Display

One packed 8-bit raster in VRAM feeds a 256-entry palette ([one raster and palette Copper](../decisions.md#one-raster-and-palette-copper)). The raster is 640 × 480 or 1024 × 768, chosen by `RASTER`. Each raster page reserves 786,432 bytes even in 640 mode, and the frame descriptor names the two pages of the pair. The scanout reads the front page, the palette turns indices into 24-bit colour, and the result goes as XRGB8888 to alternate MiSTer framebuffers, which the scaler switches at its blank and sends to HDMI.

**Palette Copper.** The Display Copper changes palette entries per row. Each bank holds 1,024 pairs: a header `0x80000000 | ((0x100 + index) << 10) | row` and a 24-bit RGB value. Rows must ascend, a row takes at most eight moves, and two zero words end the list. Edit the inactive bank, then select it in `DISPLAY_COPPER`; the change takes effect at blank. Moves to anything but the palette are refused, and a malformed list stops that bank for the frame. Copper overrides take priority over the base palette and never edit it. `VPAL` stages new base colours that publish at the next blank.

There is no hardware sprite layer, glyph plane, scroll region or text overlay. Programs draw these with the PP.

**True colour.** When `RASTER` bit 1 is set, a raster page holds little-endian XRGB8888 words, `0x00RRGGBB`, with a stride of four bytes per pixel. Each page reserves 3,145,728 bytes and starts on a 4 KiB boundary. The PP draws it with numerical word bands whose target is the raster back page. Publication flips the raster pair as for indexed pages. At blank the display composes nothing: the scaler reads the front page from VRAM directly as 32-bit pixels and switches at its own blank, so the palette and the Copper do not apply. Writing `RASTER` 0 or 1 returns to the indexed display at the next blank ([pp-compute](../../spec/graphics/pp-compute.md#true-colour-raster)).

## Startup text console

The startup console is separate from Graphics V2. It is an 80 × 30 grid of 8 × 16 CP437 cells, drawn by its own video source in white on black ([startup text console](../decisions.md#startup-text-console)). `MODE`, `CURSOR` and `STYLE` sit at `F0056000`, `F0056004` and `F0056008`, and the 4,800-byte text window at `F0057000`. Mode zero selects graphics, and any other mode shows the text screen. Attributes, cursor and style can only be read back.

The font ROM is private. Reads of the old font window `F0059000–F0059FFF` are refused. Raster programs draw text with the same 4,096 font bytes linked into the guest through [software_font.h](../../system/include/software_font.h).

## Ownership

One task owns graphics at a time. When the owner exits or traps, the kernel restores the display and cancels pending work. A program in user mode has no mapping for the graphics registers or windows: its accesses fault, and the kernel's graphics driver checks and performs them for the owner ([kernel v17](../../spec/abi/kernel-v17.md)). A full-screen program can borrow the single raster through the ordinary acquire path and hand it back with `GraphicsReturn`, and the lender repaints from RAM ([graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff), [kernel-v14](../../spec/abi/kernel-v14.md)).

## Library layers

Programs reach the device through libraries rather than raw registers ([three library layers](../decisions.md#three-library-layers)).

| Layer | Role | Specification |
| --- | --- | --- |
| LIBGFXCORE | Owns the context, handles, residency, bindings and frame submission. Specialist libraries (scene, draw, text) add work to one shared frame through it. LIBPP is an optional program assembler | [libgfxcore-v1](../../spec/abi/libgfxcore-v1.md), [libpp-v1](../../spec/abi/libpp-v1.md) |
| G2 | The hardware driver. It trusts its inputs and keeps only the ownership and epoch guards | [libg2-v1](../../spec/abi/libg2-v1.md), [libg2-driver-v1](../../spec/abi/libg2-driver-v1.md) |
| LIBGFX | The older API, frozen as a compatibility layer and never extended | [libgfx-v3](../../spec/abi/libgfx-v3.md) |

A program links either LIBGFX or the V2-native stack, and uses one library per graphics claim ([libraries chosen at link time](../decisions.md#libraries-chosen-at-link-time-owner), [LIBGFX is frozen](../decisions.md#libgfx-is-frozen-owner)).

## Where it lives

| What | Path |
| --- | --- |
| Board contract | [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md) |
| Registers, frame model, upload | [spec/devices/mmio-v14.md](../../spec/devices/mmio-v14.md), [spec/devices/mmio-v14-upload.md](../../spec/devices/mmio-v14-upload.md) |
| Command lists and the PP | [spec/graphics/command-list-v1.md](../../spec/graphics/command-list-v1.md), [spec/graphics/pixel-processor-v1.md](../../spec/graphics/pixel-processor-v1.md), [spec/graphics/pp-compute.md](../../spec/graphics/pp-compute.md) |
| Address map | [spec/bus/memory-v9.md](../../spec/bus/memory-v9.md) |
| C17 model | `hardware/devices/gfx2_*.c` (for example [gfx2_pp_run.c](../../hardware/devices/gfx2_pp_run.c), [gfx2_cache.c](../../hardware/devices/gfx2_cache.c)) |
| RTL | [fpga/graphic/compact/](../../fpga/graphic/compact/): `v2_review.sv` top, `vr_cp.sv`, `vr_pp.sv`, `aevum_pp.sv`, `vr_blitter.sv`, `vr_scratch.sv`, `vr_refill.sv`, `vr_scanout.sv`, `vr_palette.sv`, `stream_copper.sv` |
| Startup console RTL | [fpga/io/compact/aevum_boot_video.sv](../../fpga/io/compact/aevum_boot_video.sv) |
| Board ports and build | [fpga/mister/compact-ports.md](../../fpga/mister/compact-ports.md), [fpga/mister/build.ps1](../../fpga/mister/build.ps1) |
| Guest headers | [aevum_gfx2.h](../../compiler/runtime/include/aevum_gfx2.h), [aevum_compact.h](../../compiler/runtime/include/aevum_compact.h) |
| Libraries | [system/libgfxcore/](../../system/libgfxcore/), [system/libg2/](../../system/libg2/), [system/libpp/](../../system/libpp/), [system/libgfx/](../../system/libgfx/) |
| Host timeline and display | [simulator/machine/gfx_profile.odin](../../simulator/machine/gfx_profile.odin), [simulator/desktop/video.odin](../../simulator/desktop/video.odin) |
| Tests | `tests/components/gfx2_*.c` (for example [gfx2_compute_test.c](../../tests/components/gfx2_compute_test.c), [gfx2_probes_test.c](../../tests/components/gfx2_probes_test.c)), RTL benches in [fpga/test/compact/](../../fpga/test/compact/) |
| Frame timing measurement | [docs/fpga-and-verification.md](../fpga-and-verification.md#graphics-v2-frame-timing) |
