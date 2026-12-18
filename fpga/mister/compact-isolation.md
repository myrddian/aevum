<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact MiSTer device isolation

## Run 41e

**The board fits and the bus isolation checks pass. Setup and recovery
still fail.** Hold and removal pass. Keep the image local for engineering
work.

Quartus Prime Lite 23.1std.1 build 993, physical `sys_top`, fast fit,
5CSEBA6U23I7. All three fits used the same clock constraints, one pixel
processor, the MiSTer framebuffer, two DMA lists, 12 PCM voices and the
8 KiB cache. The CPU runs at 16 MHz, graphics and the SDRAM pins at
64 MHz and the memory controller at 128 MHz.

| Whole board | [40b](compact-sdram.md) | 41b | 41e |
|---|---:|---:|---:|
| Occupied ALMs of 41,910 | 32,067 | 32,076 | 31,956 |
| Registers | 26,838 | 26,945 | 26,931 |
| M10K of 553 | 374 | 374 | 374 |
| DSP of 112 | 60 | 60 | 60 |
| Worst setup (ns) | −21.641 | −19.420 | −11.577 |
| Worst hold (ns) | −0.970 | −3.376 | +0.078 |
| Flagged source and destination pairs | 34 | 11 | 0 |

## Which wires changed

- **40b.** Video reset reached CPU bus data bit 30 through the PCM
  response logic. A host signal could affect SDRAM chip select through
  PCM request control. The [SDRAM pin checks](compact-sdram.md) passed
  even with those internal paths.
- **41b.** The machine now waits once for graphics at startup. Video
  replies end at CPU clock registers. The global graphics pause and
  deferred PCM completion are gone. This exposed the path from the
  second list's execute state through the address mux, upload capacity,
  page protection and VRAM arbitration to the HPS DDR interface
  (−19.420 ns setup). The I/O read mux also reached a DMA list base
  register (−3.376 ns hold). These were physical paths through shared
  combinational logic. A timing report cannot show that a write took
  place.
- **41e.** The arbiter holds a full transaction from grant to completion.
  Only CPU writes program list configuration. Registered graphics
  requests and replies add two waits to graphics MMIO. An unmapped
  F0 probe adds one. Disk and text RAM sample the address halfway
  through a CPU cycle. Devices receive a bus enable and the same
  address, command, lanes and data for either master. PCM uses a
  single-word memory bus with a 16-bit word index into 256 KiB.
  CPU and DMA byte addresses remain 32 bits.

41a stopped on an internal Quartus synthesis error. 41c introduced
the graphics request register and separate configuration data. 41d
registered the grant and removed device-facing owner and service
signals. Both intermediate builds were superseded before placement.

## Verification

The [bus test](../test/compact/bus.sh) checks the
[contract](../../archive/adr/0053-compact-isolation.md) on the elaborated
design. Five temporary changes each caused it to fail. They linked
graphics to reset, linked graphics to PCM request, let CPU phase
gate the sample bus, bypassed the DMA grant register or fed device
replies into DMA configuration.

The [TimeQuest audit](report-isolation.tcl) used the same rules for
all three fits. It checks 145 directed pairs across four timing models
for setup and hold, giving 1,160 rows per fit. Each row reports the
worst timed path or its absence. Some groups overlap, including video
and its reset pipeline. Counts describe flagged relationships across
the selected boundaries. They do not count unique wires or cover
unconstrained paths. No timing exceptions were added.

On 41e there was no timed path from video reset to any of the
32 CPU bus data registers or to audio. The video-to-boot path had
+2.923 ns setup and +1.770 ns hold. No raw DMA list register reached
the DDR interface. The only direct video path to a guest device was
the interrupt bus. The graphics DDR interface remains active.

### Remaining timing failures

The worst setup path starts at bit 7 of the registered graphics MMIO
address and ends at bit 0 of the command walker's error reason.
[Upload control](../graphic/compact/vr_control.sv) combines address
decode, FIFO push and pop, the next fill level, upload closure and
stall. This gates the release signal that cancels CP work. TimeQuest
reported 17 logic levels and 19.111 ns data delay (10.592 ns cell,
8.519 ns interconnect) against 7.534 ns available. No pixel lane
appears on this path.

A push cannot leave the FIFO empty. If it was empty there is no pop,
and otherwise one pop removes at most the old front word. A follow-up
can test for an empty FIFO or the last pop directly when draining or
aborting. This could remove the fill-level adder from the closing
decision. It has no measured fit result in 41e.

| Other selected paths | Slack (ns) |
|---|---:|
| Board reset request to warm reset synchronizer | −8.690 |
| HPS DDR interface to HPS DDR interface | −7.671 |
| SDRAM controller sent flag to address bit 11 | −6.719 |
| CPU phase via the MiSTer user LED to the I/O expander | −6.352 |
| PCM sample address bit 9 to SDRAM chip select | −6.157 |
| Blitter memory wait to HPS DDR interface | −4.034 |
| Host download index to PCM reset synchronizer | −3.611 |
| Board reset release to MiSTer scaler (recovery) | −5.556 |

The user LED is a board status output. The PCM address uses the
sample memory bus. Both still need timing work. All 408 external
SDRAM checks passed with a minimum margin of +1.523 ns. Quartus
verified 145 board pins and zero virtual pins.

### Functional checks

In RTL simulation, PCM completed four writes and a read during a
400-clock graphics stall. A DMA write stalled for 400 clocks committed
once and the CPU read it back. A video-only reset left the guest and
PCM running. Warm reset rearmed the boot interlock.

The complete simulated cold boot reached `ver` in 17,649,573 guest
cycles, 51 more than 40b. The smoke run reached it in 17,644,742
cycles and finished the software probe at 36,601,786. The display
test checked 307,200 pixels. Both memory regressions and `make test`
passed. The assembler generated a local RBF. No physical board test
was performed.
