<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->
# CONS-32 on MiSTer · machine architecture review

For compact V2 build 51, see the [system block diagram](compact-v2.svg),
[board walkthrough](../../../fpga/mister/README.md#system-block-diagram),
[graphics data paths](compact-graphics.md), [command processor](compact-cp.md)
and [pixel processor pipeline](compact-pp.md).
That checkpoint integrates Graphics V2, two DMA lists and twelve PCM voices.
The [interleaved PP study](proposed-pp.md) explores one FETCH/ALU pair per
clock with a separate [schedule model](proposed-pp-schedule.js).
[ADR 0064](../../adr/0064-four-lane-pp-compute.md) connects that pipeline
to [function tables, numerical surfaces and CPU readback](pp-compute.svg).
The [PP64 reference](pp-compute-results.md) records the implementation,
timing and board verification.

The sheets below document an earlier baseline and its proposed extensions.

13 December 2026 · [compact board baseline 8ff82c5a93](https://github.com/myrddian/fantasy-os/tree/8ff82c5a932857b3d7214a58256f9bf3fe5e4886/fpga).
Open [index.html](index.html) directly in Safari or Chrome. No server or dependencies are needed.
Use the arrow keys for sheets, select a route to trace it and select a block for its obligations.
Print in A3 landscape with backgrounds. Source links point to pinned revisions.

This is a concept and review guide. Use the specifications and accepted amendments to
resolve observable behaviour. Treat the C implementation as an executable reference.
Preserve its results at defined observation points. Decide storage, replication, latency,
arbitration and pipelines from the physical budget. The source order of a C routine does
not establish a combinational path. A trace field needs a hardware consumer before it becomes a port.

## CPU address lines

**Always expose all 32 CPU address lines, A[31:0], regardless of installed RAM.**
The guest byte address space spans 4 GiB. MMIO and ROM live near its upper end.
The [standalone CPU pins](https://github.com/myrddian/fantasy-os/blob/8ff82c5a93/fpga/processor/cons32_processor.sv#L7-L22)
and [compact SoC port](https://github.com/myrddian/fantasy-os/blob/8ff82c5a93/fpga/processor/cons32_single_soc.sv#L3-L14)
both carry 32 address bits. Keep the entire address through CPU and DMA arbitration,
request latching, stalls, retries, address comparison, fault reporting and snooping.

`RAM_BITS = 24` selects a 16 MiB RAM extent. It must never size the CPU address port.
Only after full region selection may the chosen device derive a narrower local index.
The loader file offset, SDRAM row and column pins, and DDR burst word address are
different interfaces. Their widths cannot determine the CPU pin count.

Before accepting a bus change, check the elaborated CPU and SoC address port widths and
trace these aligned, full-word reads on the 16 MiB machine. All share `A[23:0] = 0x05A004`.

| CPU byte address | A[31:24] | Required result |
| --- | --- | --- |
| `0x0005A004` | `00` | Ordinary RAM word |
| `0xF005A004` | `F0` | IRQ ENABLE register, independent of the RAM word |
| `0x0105A004` | `01` | Unmapped bus error, with no RAM or MMIO side effect |

Check distinct target selects as well as returned data. With a known RAM value, write a
supported interrupt mask to IRQ ENABLE and confirm the RAM word stays unchanged. Check
the upper byte across a stalled request and a change of bus owner. See the
[bus map](../../../spec/bus/memory-v9.md#address-map) and
[interrupt registers](../../../spec/devices/mmio-v2.md#interrupt-controller).

## DMA sequencer

The CPU bus unit runs programmable lists independently of the CPU instruction stream.
The CPU remains the sole external bus master. The sequencer shares its transaction
latch. Graphics V2's two submission slots belong to a separate command processor.

| Scope | List capacity | What it establishes |
| --- | --- | --- |
| [Full v12](../../../spec/devices/mmio-v12.md) | Four channels | The software model and full sequencer contract. |
| [Compact MiSTer](../../adr/0043-copy-only-fpga.md) | Channel 0 | A deliberate reduction to control implementation area and prove one working path. |
| [Expansion candidate](../../../fpga/mister/README.md#software-concurrency) | Two independently waiting lists | Share a decoder, word-transfer datapath and CPU bus latch. Measure before committing to this profile. |

Keep the number of lists separate from the instruction set. Even the earlier
[COPY/END design](../../../fpga/mister/README.md#single-list-cpu-bus-checkpoint)
let software chain descriptor copies without CPU intervention between transfers.
The dispatcher reads commands and retires END. The word DMA advances only on a
successful destination write. The compact build has since gained more commands.

**The CPU arms work early. The sequencer owns the promised timing.** For a note
change, the musician cares which sample first hears it. The CPU can be executing
unrelated instructions when that sample is mixed. Specify what must happen by
which edge, how early software must arm it and what a missed deadline does.

| [Full v12 operation](../../../spec/devices/mmio-v12.md#wait-and-timing) | Guarantee once armed |
| --- | --- |
| WAIT followed by SIGNAL | The local event bit is set on the qualifying edge. |
| Ordinary WAIT followed by MOVE | Urgent priority only. There is no completion bound. |
| Timed sound MOVE, mode 5 | With release edge R, the reserved write completes in R through R+11. |
| Timed sound MOVE, mode 6 | Release at T−12 for sample edge T. The new value affects that sample if the owner preserves the voice settings. |

For these sound MOVEs, full v12 allows one active reservation and requires at
least 16 edges between admitted release edges. A missed arm cutoff suppresses
the write. Two list contexts do not create two reservations. Test a busy CPU bus,
a late arm and competing lists. Compare actual event and sample edges with the
requested ones. Record misses separately from transfer throughput.

The [compact clock-wait option](../../adr/0043-copy-only-fpga.md#command-timing-checks)
implements modes 0 and 5. Its recorded trace has SIGNAL on edge 520 and a timed
MOVE released at 720 completing at 721. The default compact build omits WAIT.
Sample-clock mode 6 belongs to the full profile.

The [two-list simulation](../sequencer-pair.md) reproduced a timed write at R+4
with ROM and forced refresh while the other list signalled exactly on R. A CPU
that continuously requests the bus can starve instruction fetch before either
list arms. The [live guest experiment](../sequencer-pair.md#live-guest-impact)
scavenges first and gives one instruction read priority after 16 edges
without a grant. Each free fetch restarts the shared timer. With the v9
refresh ceiling, make the two cold WAIT/action pairs runnable at least
148 edges before release. This candidate leaves bulk COPY scavenging.
It has no effect on the current machine or RTL.

**Prefetch cancellation — observation only, 13 December 2026.**
The [CPU loop and SDRAM slot replay](../sequencer-pair.md#prefetch-cancellation-and-refresh)
show why guest refresh age and physical per-chip gaps matter separately.
Repeated redirects can starve guest refresh. Physical board behaviour
remains unverified. The owner deferred action on all three experimental
guards. None is an RTL requirement.

**Use CPU block moves for synchronous copies.** The [kernel policy](../../../kernel/seq_policy.c)
keeps disk reads and console repaints on the CPU. In the [32 KiB FileRead trial](../sequencer-bench.md#ordinary-fileread),
native MOVEW took 211,009 guest edges against 768,863 for 64 sequencer jobs.
The [console scroll trial](../sequencer-bench.md#existing-programs-and-native-transfer-controls)
took 412,406 edges per scroll with a job per row, versus 41,197 for the native path.
Those results include software overhead.

The [audio/video fixture](../../../tests/benchmarks/sequencer-av.c) drives a PCM
stream and a display list together. It starts only two lists. Use it to measure
overlap, then check a blocked list alongside a runnable one, worst service gaps
and fitted area. The fixture needs operations beyond COPY/END. A two-channel
profile also needs matching kernel admission or support for all four logical
channels. Keep the four-channel ABI intact until that decision is made.

## Start with these sheets

| Sheet | Read for |
| --- | --- |
| [01 · System](index.html#machine) | Board boundaries. Solid blocks are in the merged design. Dashed blocks describe the intended Graphics V2 path. |
| [02 · CPU and bus](index.html#bus) | Guest transfer ownership, control storage, address decode and SDRAM pins. |
| [03 · Sound](index.html#audio) | Independent records, one PCM predictor and the captured sample deadline. |
| [04 · Graphics](index.html#graphics) | CP, one PP array, managed and explicit reads, local band writes and presentation. |
| [05 · DDR3 and TRAM](index.html#tram) | Change first data wait, port rate and request lead. Compare the illustration with the fixed simulator measurements. |
| [06 · Frame timing](index.html#timing) | Move completion through a VBlank. Watch slot release, protected pages and publication separately. |
| [07 · Board fit](index.html#fit) | Physical capture proposal, measured slack and comparable area figures. |
| [08 · MiSTer cores](index.html#cores) | Compare pinned implementations and their source notices before choosing a circuit. |
| [09 · Write visibility](index.html#barrier) | Walk the Minimig RTG barrier and review V2 final-store visibility. |
| [10 · RTL brief](index.html#brief) | Prepare the proposed schedule, resource budget and proof obligations before coding. |
| [11 · Pixel processor](index.html#pixel) | Trace a four-lane word and compare [implementation references by PP function](pixel-processor.md). |

## Bit and ownership ledger

Widths below count logical values crossing a named boundary. A packed structure, a software-visible
word, a physical pin and a simultaneous RAM access each have distinct costs.

| Boundary | Payload and control | Owner and observation |
| --- | --- | --- |
| Host → loader | Byte offset 27, data 16, write 1 | During load, assemble 64-bit microwords for a 12-bit address. Release reset only after valid loading and memory initialization. |
| Compact SoC → guest bus | 32 address + 32 write + 4 lanes + 2 command + 2 wait age = 72 | CPU or channel zero holds the grant through READY. Narrow addresses after selection. Snoop successful DMA stores. |
| Guest bus → compact SoC | 32 read + 1 ready + 1 fault + 3 refusal = 37 | A single selected responder returns data and completion. The SoC boundary also has 53 other bits, 162 total. |
| System I/O | Input event 32, LBA 32, sector buffer index 8 and data 16 | The device owns the register state. Disk, input and timers report events. Current text storage has no visible guest scanout. |
| IRQ | Current pending and enable 9 each, CPU IRQ 1 | V2 needs sources 9 and 10 in addition to 0–8. Source 6 marks VBlank. Check discovery before enabling any new profile. |
| Guest SDRAM | x16 DQ, A13, BA2, chip select 1, RAS/CAS/WE, clock | A 32-bit word takes two data beats. The two XS-DS chips share pins. Hold write data and byte masks through acceptance. |
| Audio → SDRAM | Auxiliary word index 19, data 32 each way, valid/write/urgent and accept/reply/other | Private 2 MiB. Preserve the write-queue boundary at sample capture. Return old or forwarded data as specified. |
| Audio engine | Eight PCM rows, 3-bit index, 21-bit point address, 22-bit position, 16-bit fraction, 20-bit rate | One predictor services rows between ticks. An accepted write precedes the tick. Next-edge reads see consumption. |
| Mixer | Eight synth and eight PCM contributions, signed 24 × 18 → 42, stereo 2 × signed 16 | One multiplier processes a capture. Publish one sample period later. Audio frame means 44.1 kHz. |
| CPU → V2 | A32 W32 R32, slots A and B each 16 KiB descriptors + 4 KiB commands, 64 KiB write-only aperture | The CPU writes a free slot. COMMIT freezes it. The distinct 16 × 32 upload FIFO drains one word per two advancing edges while nonempty. |
| DDR service | 29-bit 8-byte address, 64-bit data each way, 8 enables, burst count 8, RD/WE, BUSY and DOUT_READY | Proposed on the board. Account for request acceptance, each returned beat, pending writes and visibility separately. No CPU-mapped VRAM. |
| CP → PP | 32-bit command words, 4-bit group mask, 1–16 program words of FETCH32 + ALU32 | One four-lane array. Eight 32-bit registers, P1 and signed AX/AY52 per lane. Forward FETCH within the logical word. |
| TRAM → PP → bands | Four input banks totalling ≥64 KiB, map ≥16 KiB, two output buffers ≥32 KiB each | 4/8 bpp textures, 16-bit map entries and 8-bit OUT. Count actual ports, hazards and forwarding. Two bands, two lists and paired VRAM pages have independent owners. |
| Renderer → display | Six resolved words, stamp and valid in a logical presentation latch | Preserve front and completed pages. Capture the result before slot reuse. Compose palette effects into an RGB24/32 target for the scaler. |

See the [SoC boundary](https://github.com/myrddian/fantasy-os/blob/8ff82c5a93/docs/adr/0043-copy-only-fpga.md#cons32_single_soc),
[pinned template ports](https://github.com/MiSTer-devel/Template_MiSTer/blob/d6324f239f43d3b357ddcd82326e10533e32af6e/sys/emu_ports.vh),
[bus v9](../../../spec/bus/memory-v9.md), [upload](../../../spec/devices/mmio-v14-upload.md)
and [graphics path](../graphics-v2-rtl-map.md).

## Three decisions to preserve

1. **Separate the memory pools.** Guest RAM and private audio data use SDRAM. The compact board
   targets 128 MHz, eight clocks per 16 MHz guest period. A nine-clock ACT reservation can cross
   the boundary. Budget the last halfword return, refresh, sample traffic and masked writes.
   Keep guest issue, wait, READY and fault behaviour while comparing physical schedules.
2. **Make residency useful.** The [DDR3 chip-side peak](https://developer.analog.com/docs/hdl/user_guide/architecture/)
   is 800 MT/s × 4 B = 3.2 GB/s shared with other clients. A 128 B line is 16 beats at the
   FPGA port. With one request outstanding, a selected wait W and no gaps, service takes
   W + 16 port periods. The exposed full-line wait is max(0, service − useful lead).
   No fixed latency or tail guarantee follows. Keep coherent [managed reads](../../adr/0041-managed-tram.md)
   correct even if all hints are ignored. Explicit scratch keeps copied bytes. Two-way LRU is a
   measured simulator policy. Decide physical sharing and mixed-mode capacity before synthesis.
3. **Separate dispatch, completion and publication.** Follow [ADR 0038 sections 12 and 13](../../adr/0038-graphics-v2-contract.md)
   and [the timing overrides](../../../spec/devices/mmio-v14.md#frame-timing-profiles).
   END stops issue. COMPLETE needs successful drain, visible writes and space to save the result.
   Release the consumed slot and select the next eligible list. IRQ 9 marks a start.
   On VBlank, publish one ready result, including one completed that tick, or repeat the front.
   IRQ 10 marks publication including no-flip cases. Keep implicit replay refresh-paced.
   Read the three cost registers as zero on RTL. Omit cost-only refusal and predicted clock holds.
   Do not translate the model's deferred effect walk into free execution over a blocked page.

## Start with existing hardware

Study a pinned module and its consumer. Record the client clock, throughput, worst service gap,
reset, port count and dependencies. Simulate the proposed adapter against a CONS-32 trace
before deciding between reuse and a smaller local implementation.

| First experiment | Starting point | Failure that would reject the candidate |
| --- | --- | --- |
| SDRAM timing | [PSX registered DQ](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/sdram.sv#L265-L301) and [Minimig slots](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/rtl/sdram_ctrl.v#L216-L235) | Late READY, wrong mask or data, missed refresh, negative setup or hold at any corner. |
| Audio sharing | [ao486 GF1 voice RAM](https://github.com/MiSTer-devel/ao486_MiSTer/blob/3f9d5095426c75abe9d0a0b9609b0d45c1d148c8/rtl/soc/gus/gf1.v#L2657-L2672) | A write on a tick produces stale audio, stale position or wrong IRQ. Keep CONS-32 arithmetic. |
| Managed read | [Template DDR read service](https://github.com/MiSTer-devel/Template_MiSTer/blob/d6324f239f43d3b357ddcd82326e10533e32af6e/sys/ddr_svc.sv) | Lost beats or starvation under gaps and contention. This service alone cannot cover writes. |
| Final store | [Minimig barrier](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/rtl/ddram_ctrl.v#L478-L517) | Publish before visibility, read stale managed data or overwrite a protected picture. Test with a full latch and a fault. |

The review links external sources for study. It imports no external RTL. Check individual files,
dependencies and license terms and update [provenance](../../../docs/provenance/sources.md) before reuse.

## Review packet for Codex

Before editing RTL, identify the selected profile and cite the exact observable contract.
Draw the producer, consumer, stored state, widths, reset and clock for every changed interface.
Show one normal transaction and one stalled or cancelled transaction edge by edge.
List simultaneous reads and writes, forwarding and the minimum number of physical operators
needed by the deadline. Start with a shared datapath. Justify extra copies by measured demand.

Compare C results and specified edge ordering, then standalone fits and complete board fits
separately. Record the part, seed, fitter mode, clocks, placed versus needed ALMs, M10Ks,
DSPs, virtual versus physical pins and worst setup and hold slack. Include real board evidence
for DDR latency tails, scanout and audio continuity. No board measurements are claimed here.

The [earlier COPY/END image](https://github.com/myrddian/fantasy-os/blob/8ff82c5a93/fpga/mister/README.md#earlier-copyend-image)
missed external timing. The [current standalone compact fit](https://github.com/myrddian/fantasy-os/blob/8ff82c5a93/fpga/mister/sequencer-area.md)
does not establish whole-board headroom. Also resolve the IRQ 8 probe, absent SYSTEM_FEATURES
and the kernel's four-bank assumption before treating the compact profile as kernel compatible.
The 25.6 MHz, 800 × 525 blank raster is about 60.95 Hz. Keep its physical cadence distinct
from the 60 Hz guest VBlank and the audio sample tick.
<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
