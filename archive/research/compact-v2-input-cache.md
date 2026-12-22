<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact input cache

The compact PP shares the existing 64 KiB input TRAM between managed reads
and explicit scratch. This implements [ADR 0041](../adr/0041-managed-tram.md).
The map and band stores keep their existing ports and sizes.

## Internal contract

All transfers sample the rising 64 MHz graphics clock. Synchronous reset
cancels transactions, invalidates tags and releases scratch reservations.
No board pins, standalone virtual pins, guest commands or MMIO fields change.

| Boundary | Previous input / output bits | New input / output bits |
| --- | ---: | ---: |
| vr_pp | 133 / 132 | 149 / 207 |
| vr_scratch | 126 / 103 | 313 / 156 |
| vr_refill inside vr_scratch | 97 / 37 | 343 / 88 |
| cons32_input_tram | 156 / 35 | 156 / 35 |
| vr_fabric | 322 / 201 | 322 / 218 |
| risk_refill | 96 / 41 | removed |

- PP drives demand_fwd (valid, mask[4], four 24-bit byte addresses, 101 bits)
  through scratch to refill. Hold until demand_rev.ready. One outstanding
  vector returns one done pulse, fault and four bytes (35 bits including ready).
  Inactive lanes return zero. Managed map halfwords use two vectors, low then
  high. Consecutive row bytes use one vector. Results retire together.
- Fabric drives cache_fwd (invalidate plus the 17-bit VRAM sector index,
  18 bits) at successful local write completion. Refill retires the matching
  sector before accepting a subsequent hit. Video target writes are separate.
  A hit ordered before a write can finish with the old data.
- Refill drives fill_fwd (valid and sector index, 18 bits) through scratch to
  fabric. Hold until fill_rev.take. Only give samples read_data_fwd (64 bits).
  Beat 16 must carry last. A fault or bad ending fails the vector and leaves
  the partial sector invalid. The four reply bits are take, give, last, fault.
- Refill owns the input banks. Its explicit side uses the existing TRAM ports
  (including clock/reset, 156 in and 35 out). Scratch reserves on rd_ready.
  Present wr_row[13], wr_mask[8] and wr_data[64] on that edge for a write,
  or rd_valid with rd_mask[4] and rd_addr[64] one clock later for a read.
  rd_done returns the 32-bit vector. The separate initialized bit marks
  completion of reset clearing. Bank conflicts and refill stalls are private.
  See the [elaborated totals](../../fpga/mister/compact-ports.md).

## Geometry and ownership

VRAM byte addresses use tag [23:15], set [14:9], sector [8:7] and byte
[6:0]. Each of 64 sets has two 512-byte lines, one LRU bit and four valid
bits per line. Only the demanded 128-byte DDR sector is fetched. Texture,
managed map and row reads share the tags. A hit never requests DDR.
The physical byte address is {way, set, sector, byte}.

Explicit byte addresses use bit 15 to select the way directly. Unwritten
scratch reads as zero. The first masked write reserves the physical line
until reset, zeroes untouched bytes and stalls further input use during
clearing. One reserved way leaves the other available. Two force a
non-allocating read for that set. No cache writeback is necessary.

## Verification and frame replay

The [bus regression](../../fpga/test/compact/bus.sh) checks the elaborated
interfaces, arbitration and isolation. Its [input test](../../fpga/test/compact/input_cache_test.sv)
populates all 512 sectors and reads the entire 64 KiB again without a refill.
It checks LRU promotion, same-bank collisions, byte masks, invalidation,
faults, scratch coexistence and reset. The [PP test](../../fpga/test/compact/managed_pp_test.sv)
renders TILE/OUT across an odd map address at byte 511. It changes texture
bytes over the fabric, verifies exactly one new sector fetch and reads a row
across the line boundary.

Verilator 5.020 replayed a captured command bank, descriptors and 16 MiB
VRAM for one frame per case. Both runs used the same graphics top, 64 MHz
clock target, abbreviated startup clear and DDR model. The interval runs
from COMMIT acceptance to readiness for retirement. The first timing model
returns 16 consecutive 64-bit beats without added delay. The second adds
24 clocks before each read burst. Neither includes CPU submission, display
contention or publication waits. These counts measure the combined effect
of caching, vector requests and sector invalidation.

| Frame | 45 demand bursts | 46a demand bursts | 45 clocks | 46a clocks | Writes compared |
| --- | ---: | ---: | ---: | ---: | ---: |
| AFTERGLOW opening | 83,402 | 1,147 | 10,177,440 | 6,732,828 | 38,400 |
| AFTERGLOW Velvet | 120,401 | 1,252 | 10,288,128 | 6,326,700 | 38,400 |
| COPBLIT solid | 271 | 104 | 1,647,372 | 1,524,176 | 11,376 |
| COPBLIT2 wire | 0 | 0 | 372,712 | 372,712 | 13,734 |

| Frame with 24 extra read clocks | 45 clocks | 46a clocks |
| --- | ---: | ---: |
| AFTERGLOW opening | 12,179,088 | 6,760,356 |
| AFTERGLOW Velvet | 13,177,752 | 6,356,748 |
| COPBLIT solid | 1,653,876 | 1,526,672 |
| COPBLIT2 wire | 778,216 | 778,216 |

The ordered address, byte enables and data matched on all 101,910 writes
for each timing model. The wireframe has 16,896 blitter reads and no PP
demand. The measured [build 45 board rates](compact-v2-band-writes.md)
remain the physical baseline. This simulation does not measure board FPS.

## MiSTer implementation

Quartus Prime Lite 23.1std.1 build 993 compiled the complete Cyclone V
5CSEBA6U23I7 board with the same framework, seed, constraints, font,
non-graphics RTL and four-worker settings as build 45.

The first version, 46, described separate directory writes for reset,
invalidation, replacement and publication. Quartus synthesized the 1,664
directory bits in registers. It occupied 35,522 ALMs across the board.
Setup and hold passed at +0.078 and +0.079 ns. Physical retiming moved
command issue registers. The isolation report flagged walker-to-PP and
walker-to-blitter paths in all four corners for both setup and hold.
The original 46 image is excluded from deployment.

Build 46a selects one write address, data word and enable per way before
the synchronous directory write. Analysis and synthesis reports 832 RAM
bits per way. Registers under the input block including banks fell from
2,307 to 617 at this stage. The 46a replay matched 46 for every counter
and write at both latencies. Both builds passed the compact bus and guest
probe simulations. The table below compares the deployed baseline and
the RAM-backed directory.

| Whole board | 45 | 46a | Change |
| --- | ---: | ---: | ---: |
| ALMs needed | 29,282 | 30,617 | +1,335 |
| Occupied ALMs of 41,910 | 32,588 | 33,922 | +1,334 |
| Unoccupied ALMs | 9,322 | 7,988 | −1,334 |
| Registers | 29,094 | 29,897 | +803 |
| M10Ks of 553 | 374 | 374 | 0 |
| DSPs of 112 | 60 | 60 | 0 |
| Assigned pins | 145 | 145 | 0 |
| Virtual pins | 0 | 0 | 0 |

| Hierarchy | 45 occupied ALMs | 46a occupied ALMs | 46a registers | 46a M10Ks |
| --- | ---: | ---: | ---: | ---: |
| V2 graphics | 14,053.8 | 15,430.8 | 11,753 | 256 |
| PP | 4,586.5 | 4,715.6 | 3,823 | 19 |
| Fabric | 93.2 | 96.0 | 31 | 0 |
| Scratch plus refill | 1,125.4 | 2,419.3 | 1,138 | 146 |
| Input banks plus refill | 516.5 | 1,777.0 | 736 | 66 |
| Input banks alone | 437.8 | 1,064.7 | 262 | 64 |

The hierarchy rows overlap. Build 45 placed refill beside scratch. Build
46a places it inside scratch around the input banks. Each 64 × 13-bit
directory uses one M10K, replacing the old buffer's two blocks. Quartus
attributes 712.2 occupied ALMs to the refill controller outside its banks.
The bank hierarchy also gained 626.9 occupied ALMs. The extra request and
write selection, reservation tracking and routing are part of the cost of
sharing TRAM. Hierarchical packing can shift between builds.

TimeQuest reported minimum slacks of +0.452 ns setup, +0.090 ns hold,
+3.458 ns recovery, +0.489 ns removal and +0.781 ns minimum pulse width
across four corners. The failing endpoint report was empty. The isolation
audit passed unchanged with the same 51 connected source and destination
pairs as 45. All 145 pin assignments and 408 SDRAM checks passed, with
minimum SDRAM slacks of +1.529 ns setup and +4.301 ns hold. The independent
cold-boot simulation initialized SDRAM, loaded the kernel, mounted the disk
and processed `ver` at the shell.

Quartus produced an RBF with SHA-256
`18e00f1fe5dc472405090ca3ae8343fe154339bf91200ea0243f0911237e4b3e`.

## Physical MiSTer results on 15 December 2026

The 46a core ran the same Timing.img, kernel and microcode on the same
MiSTer as build 45. Each row compares one timed run per build. FPS uses
published pictures multiplied by 16,000,000 and divided by elapsed guest
ticks. Each run includes its final publication wait. Gains use unrounded rates.

| Trial | 45 FPS | 46a FPS | Change | 46a pictures | 46a blanks | 46a ticks |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| AFTERGLOW, first two cues | 5.65 | 9.05 | +60.2% | 327 | 2,168 | 578,133,263 |
| COPBLIT solid | 29.95 | 29.95 | 0.0% | 180 | 361 | 96,161,537 |
| COPBLIT2 wireframe | 59.75 | 59.75 | 0.0% | 240 | 241 | 64,266,638 |

- `run ab on` kept the 720 Copper moves and audio streaming. Opening and
  liquid-metal picture counts rose from 106 and 99 to 148 and 179. The
  timed section lasted 36.133 seconds on 46a and 36.300 seconds on 45.
- `run meter` took exactly the same 361 blanks and tick count on both builds.
  The reduction in replay clocks did not change the published frame rate.
- `run wire test 240` used no PP demand. Both builds delivered 240 frames
  in 241 blanks. The elapsed times differed by eight guest ticks.

All three trials returned exit code 0. Sampled rows changed in both output
buffers for each trial. After testing, the board booted the regular 46a
Shell.img and displayed the shell prompt. The 45 installation remains available.
