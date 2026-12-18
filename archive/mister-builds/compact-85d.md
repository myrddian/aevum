<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 85d · Graphics startup and reset isolation

## Placement sweep

**Select seed 4 for build 85d.** TimeQuest reports zero failing endpoints
across all four corners. The independent device isolation audit still
fails on the same four pairs as seed 1. Physical boot failed. See the [board test](#physical-boot-test).

The seed 1 database, RBF and reports were preserved. Each additional
standard fit used an independent copy of the same synthesized design,
with zero top-level placement preservation. Only the placement seed
changed for the fit. Use `-CompactV2 -SplitNative -PpGroups 8 -PlacementSeed 4`
with [build.ps1](../../fpga/mister/build.ps1) to select this configuration. The default
seed stays at 1. A new synthesis or source change needs fresh timing checks.

| Seed | Setup failures | Hold failures | Worst setup (ns) | Worst hold (ns) | ALMs needed | ALMs occupied |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 62 | 1 | −0.462 | −0.206 | 41,142 | 40,969 |
| 2 | 25 | 4 | −6.231 | −0.426 | 40,567 | 41,034 |
| 3 | 35 | 6 | −6.155 | −0.940 | 40,552 | 40,947 |
| **4** | **0** | **0** | **+0.044** | **+0.108** | **40,656** | **40,891** |
| 5 | 0 | 2 | 0.000 | −0.331 | 40,617 | 41,049 |

Counts use unique failing destinations per check across corners. Seeds
2 and 3 packed only 7 input and 47 output registers into I/O buffers.
The other placements packed 16 and 81 respectively. Both 2 and 3
missed external SDRAM timing. Seed 5 missed hold on synth payload
bits 8 and 11. Its SDRAM read setup margin rounded to zero.

### Seed 4 verification

| Capture clock | Setup slack (ns) | Hold slack (ns) |
|---|---:|---:|
| CPU and CSC, 32 MHz | +1.146 | +0.118 |
| Graphics and audio, 64 MHz | +0.355 | +0.116 |
| SDRAM, 96 MHz | +0.044 | +0.112 |
| HDMI scaler | +0.115 | +0.108 |

All 145 board pins and all 128 SDRAM timing relationships passed.
The smallest setup margin is on SDRAM_DQ[9]. The reset pipe has no
direct timed path to the saved palette or DDR. The fit uses 37,361
registers, 501 M10Ks and 70 DSP blocks. Quartus reports 1,254 ALMs
of utilization headroom and 1,019 physically empty ALMs.

Quartus replicated synth address bit `dst3[1]` on seeds 2 and 4.
The original check for exactly one physical register stopped SDC loading.
The [constraint](../../fpga/mister/cons32.sdc) now requires a nonempty collection and
applies the same 0.100 ns minimum delay to every matched copy. The post-fit
rechecks used copies of the original routed databases. Both seed 4
sources reach 24 bank A endpoints each. Worst hold slack on the two
copies was +0.689 ns and +0.284 ns. The full seed 1 timing summary was
byte-identical after the change.

Seed 4 RBF SHA-256 is
`09882ADFB08E2ADEFCCBA1B1D191C325B01FD69279D3122F51F35E199C63935E`.

## Physical boot test

**Seed 4 passed static timing and failed hardware boot.** The MiSTer
loaded the verified RBF and mounted each disk. The shell, a second shell
run with extra time between downloads, and the default GUI all stayed
black. The normal shell was loaded again after testing. The previous
cores and disks remain separate.

The clean software build used revision `b27919a`, C32N v7 and the
34,824-byte C32U v4 MMU microcode. All seven bundle files passed SHA-256
verification on the board. The kernel, shell and microcode reached
`ver` in the split-CPU simulation with RAM preloaded and shortened
initial clears. That simulation skips the physical HPS load sequence.

The [colour-bar test](../../fpga/test/compact/bands.uasm) produced exactly the
expected pixels in both 640×480 DDR framebuffers. MiSTer's screenshot
was black even then, so the test read both buffers directly. Temporary
microcode then encoded each kernel halfword as a Copper colour.
Address zero returned `0x00002AEC` instead of `0x2AEC10FE`.

A numbered native test image lost the first halfword and repeated
the last halfword of each 16-byte line. A second test used microcode
to write its own data without mounting a disk or loading a kernel.
With all numbers in hexadecimal, the first eight halfwords were

| Test | Halfwords in address order |
|---|---|
| Written and read in CPU cache | 2100 2101 2102 2103 2104 2105 2106 2107 |
| After eviction and refill | 2101 2102 2103 2104 2105 2106 2107 2107 |

The second line showed the same displacement. This reproduces the
failure independently of the native loader and the guest software.

In a separate [PHY](../../fpga/memory/compact/cons32_psx96.sv) simulation,
modelling SDRAM response delays of 2.50, 3.50 or 3.90 ns skipped the
first beat. The undriven final sample resolved to zero in the model.
Delays of 3.98, 6.00 and 7.50 ns returned the correct line. This
isolates a sampling sensitivity in the model. It does not measure the
physical DQ arrival time. Check the forwarded clock, DQ capture and
read-valid alignment before treating this build as bootable.

## Original seed 1 result

**Seed 1 fitted. Board timing and device isolation failed.**
Keep this image off the board. This is the build 82 branch with draft PR 102,
the build 84b local synth hold target and the graphics changes below.
Quartus Prime Lite 23.1std.1 used the standard fit, seed 1, one synthesis
worker, four fitter workers, split native execution and eight PP groups.

## What changed

The [startup controller](../../fpga/graphic/compact/vr_control.sv) samples six
completion levels in INITIALISING. The RUNNING bit enables MMIO and frame
ticks. The [port](../../fpga/graphic/compact/cons32_video_port.sv) uses that
registered indication directly. Its clock marker is independent of reset.
See the [CSC contract](../../fpga/mister/csc-io.md) for initialization order and cancellation.

* In 84b, the video reset pipe reached the saved palette write enable
  through RELEASE and address selection. Setup missed by 0.158 ns.
* In 85, the startup FSM fixed that path. The routed audit still found
  reset reaching the same RAM through FIFO readiness and scan cancellation.
* In 85b, palette writes use local acceptance and cancelled reads lose
  their valid bit. The saved palette passed isolation. A separate path
  ran from video reset through DRAIN valid, the grant, write protection
  and the HPS DDR port. It missed setup by 0.213 ns.
* In 85c, the fabric and bridge gained local registered enables. A stalled
  blitter still asserted valid on the first reset edge in the standalone
  test. Synthesis was stopped and this revision has no fit result.
* In 85d, the blitter clears the issuing state and held offers on reset
  assertion. The fabric selects from client state. The DDR bridge arms
  one clock after reset releases to start the VRAM clear. There is no
  added cycle per normal request.

## Results across four timing corners

| Clock or path | Setup slack (ns) | Hold slack (ns) |
|---|---:|---:|
| CPU and CSC, 32 MHz capture | +1.166 | +0.119 |
| Graphics, 64 MHz capture | +0.773 | +0.114 |
| Video to HPS DDR | +0.773 | +0.550 |
| RUNNING to saved palette | +5.006 | +2.761 |
| SDRAM, 96 MHz capture | +0.016 | −0.206 |
| External SDRAM reads | +0.016 | +0.122 |
| External SDRAM writes | +1.935 | +1.879 |

The [isolation audit](../../fpga/mister/report-isolation.tcl) found no direct timed path
from the video reset pipe to either the saved palette RAM or HPS DDR.
Each pair passed four setup and four hold checks. Local reset still
clears state and valid bits. CP and the PP engine remained isolated in
both directions. The extra synth `dst3[1]` to bank A target passed with
+0.272 ns hold slack. No timing exceptions were added for startup.

All 62 failing setup endpoints were in the MiSTer HDMI scaler. The worst
slack was −0.462 ns for 47 endpoints grouped under `o_hcpt`, −0.104 ns
for eight under `o_v_poly_t.b1` and −0.181 ns for seven under `o_vacpt`.
The single hold endpoint missed in every corner. It spans the 32 MHz
[slot_data bus](../../fpga/memory/compact/cons32_psx_port.sv) and the 96 MHz
[PHY saved_data register](../../fpga/memory/compact/cons32_psx96.sv) on bit 27.
All 128 external SDRAM edge checks passed. Recovery and removal passed.

The existing device isolation failures remain. Sequencer registers reach
RAM and both file loaders, and private CPU registers reach interrupts.
These four pairs account for 32 audit rows, independent of timing slack.

## Resources

| Build | ALMs needed | ALMs occupied | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| 84b | 41,077 | 40,880 | 37,349 | 501 | 70 |
| 85 | 40,201 | 40,625 | 37,182 | 501 | 70 |
| 85b | 40,562 | 40,933 | 37,234 | 501 | 70 |
| 85d | 41,142 | 40,969 | 37,488 | 501 | 70 |

The device has 41,910 ALMs, 553 M10Ks and 112 DSP blocks. Quartus
estimates 768 ALMs available by utilization. Final placement leaves
941 ALMs empty. These counts measure different aspects of packing.
The pin count remains 145.

The [compact regression](../../fpga/test/compact/bus.sh) passed 138 checks using
one Verilator build worker. The suite covers six startup interlocks,
reset during a pending MMIO write, palette stalls and cancellation,
a cancelled DDR offer, VRAM clear restart and continuous PCM during a
video reset. The two uncontended copy tests still take 167,815 and
168,583 clocks. Seed 1 was never loaded on the board.
