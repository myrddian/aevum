<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 80 · CPU address staging and 96 MHz SDRAM capture

**Placement and routing passed. Timing and device isolation failed.**
Keep this RBF off the board. Compare with [79](compact-79.md).

## Post-route timing

Worst slack across four operating conditions in ns. Each endpoint counts
once per check, using its worst corner.

| Clock or path | 79 setup | 80 setup | 80 hold | Failing endpoints 79 → 80 |
|---|---:|---:|---:|---:|
| CPU and CSC, 32 MHz capture | −2.334 | +0.331 | +0.119 | 177 → 0 |
| SDRAM, 96 MHz capture | −3.709 | +0.179 | −0.041 | 50 → 3 |
| Graphics and synth, 64 MHz capture | +0.075 | −0.266 | −0.113 | 0 → 6 |

Setup failures fell from 227 to four. Five hold endpoints now fail.
Recovery and removal pass. The graphics and sound RTL did not change.

| Remaining path | Check | Endpoints | Worst slack (ns) |
|---|---|---:|---:|
| CP issue payload → PP indexed data | Setup, 12 levels | 4 | −0.266 |
| Audio endpoint payload → synth bus data, 32 → 64 MHz | Hold | 2 | −0.113 |
| SDRAM DQ → input registers | Hold | 3 | −0.041 |

The separate isolation audit still flags the list sequencer reaching RAM
and both file loaders, and the private CPU reaching interrupts. These four
pairs account for 32 report rows across checks and corners. Both supervisor
handoff checks from 78c remain clear.

## CPU changes

The [CPU](../../fpga/processor/compact/cons32_cpu.sv) uses the address latch
before translation and the falling-edge D-cache lookup for computed
addresses. Microcode holds through address capture. Direct top-of-stack
addresses and implicit return-stack accesses retain their register paths.
The [I-cache](../../fpga/processor/compact/cons32_icache.sv) decodes a short or
wide opcode per way in parallel with tag selection. Only the selected
opcode feeds the falling-edge dispatch store. The MMU and protection
checks still qualify instruction admission.

## SDRAM timing model

Only the forwarded [clock](../../fpga/mister/compact/emu.sv) uses the extra PLL output
shifted by +1.139 ns. The inverted pin clock rises about 6.348 ns after
the controller tick. For a READ at tick 0 the CL2 device launches the
first beat at tick 2 plus that phase. The [PHY](../../fpga/memory/compact/cons32_psx96.sv)
captures it at tick 4 and assembles it at tick 5. Subsequent beats still
arrive every tick. This gives capture-to-assembly a full cycle.

The [SDC](../../fpga/mister/cons32.sdc) retains 2.50–7.50 ns external input delays.
Only the 16 DQ input paths to their capture registers use a two-edge
setup relationship. The first rising edge after launch holds the previous
beat (+4.069 ns), the next captures this beat (+14.486 ns). The
[post-fit check](../../fpga/mister/report-sdram.tcl) verified all 128 edge relationships
over 16 pins, setup and hold, and four corners. Negative hold slack
means the next beat can overwrite the previous beat too early.

| Path or input | Worst setup (ns) | Worst hold (ns) |
|---|---:|---:|
| Command | +2.009 | +1.971 |
| Data drive | +1.927 | +1.902 |
| Reset address | +0.958 | +0.685 |
| Captured data → assembly | +2.240 | +1.002 |
| DQ[1] | +0.511 | −0.017 |
| DQ[2] | +0.538 | −0.041 |
| DQ[13] | +0.513 | −0.013 |
| DQ[9], tightest setup | +0.179 | +0.152 |

Only the fast −40 °C corner fails DQ hold. The fitter reports zero
D1 and D3 input delay settings on these pins. Try a small physical input
delay on the three affected pins in the next combined fit. Another PLL
step of about 0.163 ns would consume nearly all of DQ[9]'s setup margin
if routing stayed the same. No pin delay adjustment was tested here.

## Resources

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7,
seed 1, standard fit, 16 MiB RAM, eight PP groups. Stage
[build.ps1](../../fpga/mister/build.ps1) with `-CompactV2 -SplitNative -PpGroups 8`.
Use the 78c single-worker synthesis procedure and four workers for fit.
Quartus assembled the RBF and verified the board pin assignments.

| Full board | 79 | 80 | Capacity |
|---|---:|---:|---:|
| ALMs needed | 39,983 | 40,209 | 41,910 |
| ALMs occupied | 40,824 | 40,710 | 41,910 |
| Registers | 37,277 | 36,983 | |
| M10Ks | 501 | 501 | 553 |
| DSP blocks | 70 | 70 | 112 |
| Physical pins | 145 | 145 | 314 |
| Virtual pins | 0 | 0 | |

The CPU needs 7,718.5 ALMs including MMU (791.3), instruction cache
(1,241.0, 18 M10Ks) and data cache (216.3, 9 M10Ks). The CSC needs
1,707.3 ALMs.

## Simulation and cost

The [bus suite](../../fpga/test/compact/bus.sh) passed 117 checks, the
[private CPU](../../fpga/test/compact/private.sh) passed 20 and protected guests
passed 42 runs. Structural checks passed. Warm handoffs took 542 and
544 clocks for 16 and 32 MiB. The 32 MiB test also exercised high addresses
and DMA. The pin model checked 37,888 cold-clear bytes, 108 reads, 108
writes, 160 PCM transfers and a 711-tick refresh gap. The PHY copied
1,024 dependent lines in 34,184 pin clocks at each of three simulated
return delays (4.2, 6.0 and 14.35 ns). These functional tests cannot
establish electrical margins.

All 18 fixed-work runs matched 79 on native and microinstruction counts,
top of stack, live depth and terminal PC. The control run used build 80's
SDRAM and opcode selection with build 79's CPU address logic.

| Workload | 79 clocks | Control clocks | 80 clocks |
|---|---:|---:|---:|
| Walk | 7,133 | 7,169 | 7,391 |
| Bitmap | 9,613 | 9,622 | 10,063 |
| Reloc | 44,302 | 44,335 | 47,200 |
| Add | 5,138 | 5,142 | 5,143 |
| Compare | 2,489 | 2,492 | 2,493 |
| Multiply | 4,688 | 4,691 | 4,692 |
| Divide | 6,889 | 6,892 | 6,893 |
| Mix | 7,320 | 7,322 | 7,323 |
| Fill and short move | 38,579 | 38,585 | 44,730 |
| Fill and long move | 73,487 | 73,505 | 85,794 |

The two move runs share a 4,096-word fill. The extra 3,072 MOVEW words
cost 11.363 clocks per word in 79 and 13.367 in 80. Address staging
accounts for 12,289 of 12,307 additional clocks on the long run. A future
optimization could prepare the next block address while the current word
completes, preserving the registered translation boundary.

The legacy machine script still exits in its C sound trace generator.
The separately invoked legacy CPU harness rejects the packed image
version. Legacy lockstep remains unverified. No board benchmark was run.

## Routed signal trace

The fitted 79 and 80 builds have byte-identical graphics and sound RTL
(59 and 10 files respectively). For the four
PP endpoints, the worst launch bit is payload[1]. Expanding the report
to multiple paths per endpoint shows nine failing paths from bits 0–3.
The launch and capture registers are both on the 64 MHz graphics clock.

### Pixel processor

For a group, the CP's [PROG decode](../../fpga/graphic/compact/cp_dispatch.svh#L120)
captures the last instruction index and also sends it in configuration
word 28. The [issue register](../../fpga/graphic/compact/vr_cp.sv#L31) repeats
the low four bits with every group. The PP evaluates the active program
prefix combinationally so that the first group can start immediately.
This puts a mode decision and its ready handshake in the same cycle as
output initialization. The path terminates at a register. There is no
combinational feedback loop in this trace.

```text
CP issue_fwd.payload[1]       last_pc[1] for a group
  → ShiftRight0               prefix mask from last_pc
  → arithmetic                check fetches, remaps and OUT positions
  → vector_mode               select the idle rule in FREE
  → engine.idle
  → shade_fwd.ready           group acceptance
  → stream_start              select zero for a streamed destination
  → indexed_data[14].D        initialize lane 1, bit 6
```

See the [prefix classification](../../fpga/graphic/compact/pp_writeback.svh#L37),
[ready logic](../../fpga/graphic/compact/vr_pp.sv#L51),
[group launch](../../fpga/graphic/compact/vr_pp.sv#L88),
[engine idle mux](../../fpga/graphic/compact/cons32_pp.sv#L122) and
[fresh output](../../fpga/graphic/compact/cons32_pp.sv#L268). The routed net
after stream_start is synthesized as comb~37. At RTL, stream_start
controls both the start qualifier and destination mux. The register
also serves arithmetic and sampled results. The violating path carries
control through the initialization logic.

| Last-PC bit 1 → indexed_data[14], slow 100 °C | 79 | 80 |
|---|---:|---:|
| Source fan-out on this path | 13 (replica) | 73 |
| Logic levels | 12 | 12 |
| Cell delay (ns) | 4.408 | 4.233 |
| Routing delay (ns) | 8.653 | 10.910 |
| Clock skew (ns) | −0.507 | −0.558 |
| Setup slack (ns) | +1.867 | −0.266 |

The worst route between these logical endpoints changed from the texture
mode branch in 79 to the arithmetic mode branch in 80. Both pass through
mode selection and launch. The 2.133 ns loss equals 2.257 ns more routing,
0.175 ns less cell delay and 0.051 ns worse skew. The change in fan-out
does not establish how much delay that change alone contributed.

In 80 the 15.625 ns period loses 0.558 ns to skew and 0.190 ns to
uncertainty. The path needs 15.143 ns against 14.877 ns available.
Four individual wires account for 6.774 ns.

| From → to | Fitter locations | Wire delay (ns) |
|---|---|---:|
| vector_mode → engine control | X13 Y58 → X16 Y66 | 1.485 |
| idle → ready | X16 Y66 → X13 Y55 | 1.759 |
| ready → stream_start | X13 Y55 → X16 Y70 | 1.722 |
| stream_start → destination selection | X16 Y70 → X18 Y74 | 1.808 |

The same control chain reaches original[7] with only +0.297 ns.
A separate PP-internal path from sel_a[0] to indexed_data[29] has
+0.183 ns. Check both on the next fit.

For the first RTL test, compute the program classification
inside the PP when configuration changes. Reuse word 28, account for the
final instruction write, invalidate on rebinding and retain support for
shorter prefixes. A second candidate is to select the destination using
the registered LAUNCH state and qualify its use on acceptance. Verify
stalls, queued groups, destination reads and back-to-back program changes
before relying on either change. Neither proposal has been fitted.

### Audio and SDRAM hold

[Audio payload](../../fpga/sound/compact/cons32_audio_endpoint.sv#L44) feeds the
[synth input register](../../fpga/sound/synth/synth.sv#L19) unconditionally.
The slot qualifier controls acceptance downstream. Both related clocks
rise together on every second DSP cycle. In 80, payload[11] and
bus_data[11] occupy X23 Y26. The wire shrank from 1.995 ns to 0.546 ns.
Including 0.281 ns cell delay gives 0.827 ns against a 0.940 ns hold
requirement. Bit 10 also sits within X23 Y26 and misses by 0.053 ns.
These are zero-logic-level paths. Check physical hold optimization for
the related clocks before adding another pipeline stage.

DQ[2] at fast −40 °C goes directly from pin D11 through the input
buffer (0.125 ns) into its I/O register (0.496 ns) with zero fabric
routing. Launch at 6.347 ns plus 2.875 ns clock delay, 2.500 ns minimum
external delay and 0.621 ns input delay gives 12.343 ns arrival.
Capture at 10.417 ns plus 1.737 ns clock delay and 0.230 ns uncertainty
requires 12.384 ns. DQ[11] and DQ[3] pass by only 0.019 and 0.021 ns,
so recheck all 16 bits after changing pin delays.
