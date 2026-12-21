<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact V2 change list for output TRAM stores

(Later: V2, the `--graphics v2` profile, became the only graphics hardware. `emulator_1` and `emulator_2` (once
called full V2) are obsolete simulator profiles, and "compact" here means V2. See
[ADR 0059](../adr/0059-hardware-canonical-v2.md).)

**MiSTer changes since 44d.** Keep automatic band output. Remove explicit guest
STORE from the compact profile and stop sending completed bands through the
general blitter's pixel loop. Retain the full V2 command set on the reference
machine. This document describes the change. The 44c and 44d bitstreams still
implement the old behaviour.

## 1. Software evidence and compatibility

The [command list](../../spec/graphics/command-list-v1.md) has two separate
ways to write TRAM contents to VRAM.

| Operation | Producer | Decision |
| --- | --- | --- |
| BANDS 0x22 and ENDB 0x23 | [GFXCORE](../../system/libgfxcore/bands.c), LIBSCENE, LIBGFX, raw lists | Keep. ENDB already names the end of the band. Software adds no transfer descriptor or second copy. |
| STORE 0x31 | [core_store](../../system/libgfxcore/load.c) or a raw command list | Drop explicit STORE on compact V2. The full profile keeps the API and instruction. |
| LOAD 0x30 and MOVE 0x32 | Explicit VRAM-to-scratch and scratch-to-scratch operations | Keep both, including the managed LOAD rules. |
| COPY, KEY, FILL, EXPAND and LINE | Ordinary graphics commands | Keep. Only plain FILL shares the new full-width writer in this pass. |

Source audit at 37e2f1d4b6 found no application calling core_store. The
[public ABI](../../spec/abi/libgfxcore-v1.md) exports it for explicit scratch.
Its [allocator](../../system/libgfxcore/resources.c) exposes input and map
memory, not the PP's output banks. Raw STORE can name output TRAM as well.
The [transfer tests](../../tests/components/gfx2_transfer_test.c) exercise input
and output STORE. A [run test](../../tests/components/gfx2_transfer_run_test.c)
also performs map STORE. These are real compatibility cases.

A temporary V2 emulator build logged each distinct opcode at the decoded
command dispatch in [gfx2_walk_step](../../hardware/devices/gfx2_walk.c).
This sees raw lists and avoids counting command arguments or the CPU's STORE
instruction. It can include a validation walk. Presence is evidence of a
decoded command, not a count of completed transfers.

| Sampled guest paths | ENDB | Explicit STORE |
| --- | --- | --- |
| COPBLIT, AFTERGLOW, LIQUID, FLUX2, TUNNEL, SPRPLAY, RAILBALL, DUEL, MAZE | Yes | None observed |
| COPBLIT2, GFXPANEL, ROBOMAZE | No | None observed |

The samples used the matching shell image and 64/16/32 KiB TRAM settings.
SPRPLAY used a small sprite fixture. MAZE entered mode 2. Separate checks
jumped through all nine Afterglow cues and restarted. The patched Afterglow,
solid, wireframe, profile and city test binaries also emitted no 0x31 in
their sampled paths. The instrumented component suite passed and recorded
both 0x31 and 0x23. These tests cannot rule out external guests or untested
branches. No application needs a replacement STORE after ENDB.

- [x] Record the compact exception in [ADR 0058](../adr/0058-compact-band-output.md), the [compact profile](../../spec/devices/mister-compact-v2.md),
  the graphics ABI and the command support table before changing support.
  Explicit input/map scratch readback is lost too. ENDB cannot replace an
  arbitrary scratch copy. Programs needing later readback must retain the
  source in VRAM or RAM, or target the full profile.
- [x] Keep the library symbol. On compact, return CONS32_DEVICE_FAULT_UNAVAILABLE from
  core_store before mutating the draft. Use the existing compact profile
  detection. Preserve full-profile behaviour and tests.
- [x] Recognize the raw guest encoding and report TRANSFER (7) on execution
  before descriptor fetch or transfer issue. Preserve normal malformed-header
  errors and SKIPZ lengths. Never accept STORE as a no-op or reinterpret it as
  a band store. Drop the compact guest STORE case in cp_transfer.sv. Retain
  the source spaces that MOVE still needs.

## 2. Route automatic output through the existing buses

```text
CP issue bus ─── ENDB ──► band writer ────┐
                                         ├─► shared transfer port ─► VRAM fabric ─► DDR3
CP issue bus ─── blit ──► blitter ───────┘
PP ──► output banks A/B ──► shared scratch read port ──► band writer
```

Both engines use the existing scratch and transfer interfaces through a
single copy endpoint. The PP writes four indexed pixels per 32-bit word.
The separate vr_drain module serves CPU uploads. Leave that FIFO, the PP,
Copper, CPU bus and sequencer unchanged.

- [x] Keep the [CP](../../fpga/graphic/compact/cp_walk.sv) responsible for
  target validation, page resolution, band replay and bank selection.
  Reuse the six [internal issue words](../../fpga/graphic/compact/cp_draw.svh)
  for ENDB. With guest STORE excluded, internal copy sub-op 1 with source
  bank 3 or 4 and destination VRAM uniquely identifies a band write.
  Keep the CP issue register and [scoreboard](../../fpga/graphic/compact/cp_score.sv).
- [x] Route that packet inside the copy endpoint before the blitter's
  COORD/ADDRESS/READ_SRC loop. The endpoint owns one active operation.
  Its band writer owns row counters, current addresses, masks, packed data
  and outstanding transfers. Retain one ready/done/fault reply. Add no
  private PP, DDR or CPU completion signals.
- [x] Fetch each 32-bit output word once through vr_scratch. Combine two
  adjacent words for an aligned 64-bit VRAM write. Preserve source pitch
  round_up(width, 4), target stride, final short band and byte-exact row
  lengths. Carry excess bytes across misaligned beats within a row. Flush
  masked ends at row boundaries. Never write padding or clear a bank on reuse.
- [x] Generate ordinary replacement FILL words by replicating the colour
  eight times. Preserve existing clipping. Keep logic modes, overlap,
  source keys and required destination reads on their existing paths.
- [x] Permit PP work on the other bank where the scoreboard and scratch
  ports allow it. A managed VRAM read can still conflict with a pending
  store under the current coarse scoreboard. Measure stalls before claiming
  overlap. Keep bank ownership until safe completion in the first revision.

## 3. Internal bus contract

The scanout writer owns the 32-pixel packet count. The bridge acknowledges
the packet one clock after DDR accepts its sixteenth beat. Scanout marks a
frame pending only on the last packet reply. The scaler still swaps at blank.
Copper only supplies palette changes. Neither engine issues verification reads.

All transfers sample on the rising 64 MHz graphics clock. Reset clears
pending ownership, masks and valid flags. Hold each request and payload
stable until accepted. A stall stops only the affected client. Existing
fault and cancellation rules apply, including a single error retirement
and no publication of a failed list.

| Producer → consumer | 44d → 45 bits | Payload and sampling |
| --- | ---: | --- |
| CP → copy endpoint | 45 → 45 | valid 1, op 2, payload 42. Accept each word on valid and ready. |
| Copy endpoint → CP | 3 → 3 | ready, done, fault. Retire once after the last accepted write. |
| Copy endpoint → scratch | 53 → 53 | valid 1, space 2, word index 14, byte enables 4, data 32. Zero enables select read. |
| Scratch → copy endpoint | 35 → 35 | ready, done, fault, data 32. Consume read data on successful done. |
| Copy endpoint → fabric | 59 → 94 | valid 1, aligned beat index 21, byte enables 8, data 64. Zero enables retain the existing line read. |
| Fabric → copy endpoint | 4 → 4 | take accepts one request, give marks read data, last ends the request, fault reports failure. |
| Fabric → protection | 28 → 24 | check 1, aligned beat index 21, low and high word present 2. Check both enabled 32-bit halves at grant. |
| Protection → fabric | 1 → 1 | allow gates acceptance, including blank-edge protection. |
| Scanout → fabric | 84 → 84 | valid 1, area 2, line 17, data 64. Hold through each accepted beat. |
| Fabric → DDR bridge | 97 → 97 | send 1, area 2, base 21, write 1, data 64, mask 8. Accept on send and ready. |
| DDR bridge → fabric | 68 → 68 | ready, beat, data 64, completion, error. Write completion acknowledges acceptance. |

These are internal links. The added 31 forward bits count each link once.
Endpoint port deltas are +35 on copy, +31 on fabric and −4 on protection.
The matching ends total 62 port bits. No new board pins
or guest registers. The [elaborated port inventory](../../fpga/mister/compact-ports.md)
confirms these counts. No standalone wrapper or virtual pins were added.

- [x] In vr_fabric and vr_control, preserve the full 24-bit local byte
  address through the index and lane mask. Adapt legacy 32-bit clients
  at the existing fabric boundary. Check both halves against the same
  registered display range and defer conflicting writes at blank.
- [x] Replace the DDR bridge's readback states with a registered write reply.
  Accept writes only when DDRAM_BUSY is low. Clear, upload, blit, band and
  framebuffer writes never initiate a read. Preserve malformed packet errors,
  cache invalidation and the original arbitration. FENCE waits for engines
  to retire, including the last accepted beat. Only explicit data consumers
  can request a 16-beat VRAM read.

**Ordering assumption.** The memory service must order dependent reads on
the same port after accepted writes. The scaler uses another port. The blank
handoff gives it time to see the completed buffer but the interface supplies
no physical write-complete response. Verify repeated flips on the board.
This change loses detection of silent write corruption, including at startup.

**Example.** A 640-byte aligned row takes 160 scratch reads and 80 DDR
writes. An aligned 640 × 480 banded target takes 76,800 scratch reads and
38,400 DDR writes. At 51 rows per 32 KiB bank there are ten bands, with
21 rows in the last. A plain fill needs the same DDR write count and no scratch reads.
Both issue zero verification reads, as does the XRGB framebuffer writer.
These are transaction targets, not FPS predictions.

The PP currently prefetches each destination group from output TRAM for
the DST instruction, even when the program omits DST. This local prefetch
happens before shading and does not verify a write. Its timing is unchanged.

## 4. Simulation results

The [packed write regression](../../fpga/test/compact/packed_write_test.sv)
drives the six copy words, both real scratch banks, fabric, protection
stalls and the DDR bridge. It checks enabled bytes, addresses and masks
at the DDR pins. The baseline replay used 44d's production RTL and a
one-cycle reply with the last accepted data for each verification read.
Both runs assert DDR busy two clocks out of seven and deny a protection
grant one clock out of eleven. Each run starts with populated TRAM.
The counts cover an aligned 640 × 480 indexed target. Clock totals include
the six-word issues and stalls. They exclude PP shading, scanout and software.

| Workload | Build | Scratch reads | DDR writes | DDR verification reads | Graphics clocks |
| --- | --- | ---: | ---: | ---: | ---: |
| Plain FILL | 44d | 0 | 307,200 | 307,200 | 2,150,406 |
| Plain FILL | 45 | 0 | 38,400 | 0 | 98,581 |
| Ten ENDB bands | 44d | 307,200 | 307,200 | 307,200 | 2,628,352 |
| Ten ENDB bands | 45 | 76,800 | 38,400 | 0 | 268,873 |

The [MMIO regression](../../fpga/test/compact/band_output_test.sv) checks
two CPU upload halves, SKIPZ over STORE, a real PP program computing x+y,
three bands in A/B/A order and FENCE. It writes exactly 45 pixels over ten
masked beats, with no DDR reads. XOR in the packed test still fetches a
destination line to compute the required byte.

The [640 × 480 Copper test](../../fpga/test/compact/bands.svh) checks all
307,200 pixels and 2,400 indexed line reads. The [1024 × 768 test](../../fpga/test/compact/display_write_test.sv)
checks two frames, distinct Copper banks, a palette change halfway down
each frame, DDR stalls and both scaler swaps. Each wide frame reads 6,144
indexed source lines and writes 393,216 XRGB words. Neither mode reads
the MiSTer output buffer. Previously the bridge read back one word per
32 pixels, or 9,600 and 24,576 reads per frame respectively.

## 5. Board fit

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, seed 1,
four workers, graphics at 64 MHz. The 45 build reused 44d's board settings,
framework and non-graphics RTL. The eight graphics source changes are the
two CP files, the packed types, blitter, control, fabric, bridge and scanout.

| Whole board | 44d | 45 | Change |
| --- | ---: | ---: | ---: |
| ALMs needed, fitter estimate | 28,775 | 29,282 | +507 |
| ALMs used in final placement, of 41,910 | 32,059 | 32,588 | +529 |
| Unoccupied ALMs | 9,851 | 9,322 | −529 |
| Registers | 28,865 | 29,094 | +229 |
| M10Ks, of 553 | 374 | 374 | 0 |
| DSP blocks, of 112 | 60 | 60 | 0 |
| Physical pins | 145 | 145 | 0 |
| Virtual pins | 0 | 0 | 0 |
| Worst setup slack (ns) | +0.264 | +0.340 | +0.076 |
| Worst hold slack (ns) | +0.082 | +0.089 | +0.007 |

Quartus attributes fractional occupied ALMs to hierarchy nodes. The graphics
total includes the selected rows below and other blocks. Fitting can change
packing and register replication in unchanged modules.

| Hierarchy | 44d occupied ALMs | 45 occupied ALMs | 45 registers | 45 M10Ks |
| --- | ---: | ---: | ---: | ---: |
| All V2 graphics | 13,435.4 | 14,053.8 | 10,932 | 256 |
| PP | 4,606.5 | 4,586.5 | 3,590 | 19 |
| Graphics control | 3,230.6 | 3,649.3 | 2,456 | 0 |
| CP | 2,717.2 | 2,737.6 | 2,442 | 66 |
| Blitter including packed writer | 459.8 | 674.4 | 692 | 0 |
| DDR bridge | 171.8 | 151.9 | 55 | 0 |
| Fabric | 97.3 | 93.2 | 15 | 0 |
| Scanout | 153.5 | 148.5 | 152 | 4 |
| Copper | 137.9 | 136.0 | 143 | 16 |
| Linear display | 90.8 | 95.0 | 113 | 0 |

The largest increase is in graphics control. Its changed logic protects
both enabled halves of each beat. The hierarchy difference includes placement
effects and does not isolate the cost of the additional range check.

Timing closed with zero violation rows. The 1,240 isolation checks found
the same 51 connected source and destination pairs as 44d. All 408 SDRAM
pin checks passed, with minima of +1.532 ns setup and +4.299 ns hold.
The bus regression checked elaborated ports, address alias rejection,
fault retirement and blank-edge protection. The integrated simulation passed
the guest probe. A separate cold boot loaded the kernel through SDRAM, mounted
the disk and processed ver at the shell. The software regression passed
with Clang. The run resumed at test-libgfx-video after adding the local
SDL and PulseAudio directories to the WSL library path. The RTL boot
simulations used the 44d guest image. The separate local 45 bundle contains
rebuilt guest images with the compact STORE guard.

## 6. MiSTer measurements on 15 December 2026

The installed 45 core booted to the shell. These measurements compare the
same physical MiSTer with the same Timing.img, kernel and microcode used
for 44c. Each rate is the published picture count times 16 MHz divided
by elapsed guest ticks, including the final wait for publication.

| Workload | 44c pictures / ticks | 45 pictures / ticks | FPS 44c → 45 | Speedup |
| --- | ---: | ---: | ---: | ---: |
| AFTERGLOW opening and liquid metal | 118 / 584,799,855 | 205 / 580,799,935 | 3.23 → 5.65 | 1.75× |
| COPBLIT solid | 180 / 192,163,236 | 180 / 96,161,537 | 14.99 → 29.95 | 2.00× |
| COPBLIT2 fixed logo | 240 / 191,999,971 | 240 / 64,266,630 | 20.00 → 59.75 | 2.99× |

AFTERGLOW used the compact audio stream and 720 Copper moves. Its two cues
advanced from 58 and 60 pictures to 106 and 99. COPBLIT2 omitted the
unavailable region scroll. It used 241 blanks for 240 pictures on 45.
All three returned exit code zero. Row checksums changed in both framebuffer
windows during each trial. These are single trials and measure the complete
build change, including the SDRAM output-enable change inherited from 44d.
The earlier 44c standalone fill result was 8.53 FPS. It was outside this run.

Reference patterns are [PSX GPU packing](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/gpu.vhd#L1537-L1654)
and [Minimig RTG masked fill and copy](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/rtl/rtg_blit.v#L662-L803).
