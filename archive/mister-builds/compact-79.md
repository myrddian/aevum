<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 79 · Registered microcode memory response

**Placement and routing passed. Setup timing and device isolation failed.
Keep the RBF off the board.** Compare with [78c](compact-78.md).

The [data path](../../fpga/processor/compact/cons32_data_path.sv) captures the
response word and valid bit on the rising edge. The microinstruction holds
until it can consume the result. Native RET routes the captured return
address directly to the PC selection mux and drives zero into the ALU M
port for that operation. General RPOP arithmetic still uses the ALU.
See [response timing](../../fpga/processor/split/cache-ram.md#microcode-response).
The CPU, CSC and memory service ports are unchanged.

## TimeQuest

Worst setup slack over four operating conditions, in ns.

| Capture clock | 78c | 79 | Failing endpoints 78c → 79 |
|---|---:|---:|---:|
| CPU and CSC, 32 MHz | −7.056 | −2.334 | 3,974 → 177 |
| Graphics and audio, 64 MHz | −0.739 | +0.075 | 365 → 0 |
| SDRAM, 96 MHz | −3.709 | −3.709 | 50 → 50 |

Endpoint grouping keeps each destination's worst failure. Total setup
failures fell from 4,385 to 227. Hold, recovery and removal passed.
The 64 MHz improvement is a placement result. Graphics RTL was unchanged.

| CPU register collections | Minimum setup slack |
|---|---:|
| D-cache word banks → NPC | No direct path |
| D-cache word banks → response data | +3.604 ns |
| Response data → NPC | +9.656 ns |
| D-cache word banks → bus address | +1.851 ns |
| Response data → bus address | +6.311 ns |
| D-cache word banks → any CPU register | +0.526 ns |

These checks used all four corners and included register replicas. The
remaining bank-to-bus path uses the tag match to suppress a duplicate
request. The response-to-NPC timing includes general arithmetic paths.
The [RET simulation](../../fpga/test/compact/data_cache.svh) checks the selected
target with a nonzero return address and zero ALU result.

### Remaining setup groups

| Worst source → representative destination | Endpoints | Worst slack (ns) |
|---|---:|---:|
| Instruction register → D-cache row ready | 28 | −2.334 |
| Control store → I-cache bypass | 68 | −1.620 |
| Control store → control store address | 76 | −0.676 |
| NPC → dispatch RAM | 5 | −0.354 |
| SDRAM DQ pins → input registers | 16 | −3.709 |
| SDRAM input registers → result | 34 | −1.469 |

The first group concerns address generation before the falling-edge
lookup. The two control-store groups both include operand selection,
address calculation, MMU status and fetch control. The isolation report
still flags the list sequencer reaching RAM and both file loaders, and
the CPU merge acknowledgement reaching interrupts. Both checks introduced
in 78c for the registered supervisor handoff remain clear.

## Resources

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, seed 1,
standard fit, 16 MiB, eight PP groups, same timing constraints as 78c.
Stage [build.ps1](../../fpga/mister/build.ps1) with `-CompactV2 -SplitNative -PpGroups 8`
and use the 78c single-worker synthesis procedure, then four workers
for fit. Quartus generated an RBF. Board pin and audio path checks passed.

| Full board | 78c | 79 | Capacity |
|---|---:|---:|---:|
| ALMs needed | 40,079 | 39,983 | 41,910 |
| ALMs occupied | 40,906 | 40,824 | 41,910 |
| Registers | 37,172 | 37,277 | |
| M10Ks | 501 | 501 | 553 |
| DSP blocks | 70 | 70 | 112 |
| Physical pins | 145 | 145 | 314 |
| Virtual pins | 0 | 0 | |

Synthesis counted 33 extra registers before physical optimization.
The CPU needs 7,734.6 ALMs including MMU (776.3), instruction cache
(1,172.0, 18 M10Ks, 671 registers) and data cache (229.5, 9 M10Ks,
137 registers). The CSC needs 1,695.0 ALMs.

## Simulation and cycle cost

The [bus suite](../../fpga/test/compact/bus.sh) passed 117 checks and the
[private CPU](../../fpga/test/compact/private.sh) passed 20. Tests include a
held return during DMA invalidation, a displaced return word and a fault
without an RSP advance. Both RAM sizes passed structural checks. The
[compact simulator](../../fpga/test/compact/test.sh) passed 42 protected runs
and both warm handoffs. Intel bank simulation passed six configurations.

All 18 fixed-work RTL runs matched the prior bus, cache and terminal
summaries. The profiler counts capture clocks separately within data
wait. Capture can overlap other work. These are the long runs.

| Workload | 78c clocks | 79 clocks | 79 capture clocks |
|---|---:|---:|---:|
| Walk | 6,467 | 7,133 | 667 |
| Bitmap | 8,509 | 9,613 | 1,105 |
| Reloc | 39,451 | 44,302 | 4,856 |
| Add | 5,137 | 5,138 | 1 |
| Compare | 2,488 | 2,489 | 1 |
| Multiply | 4,687 | 4,688 | 1 |
| Divide | 6,888 | 6,889 | 1 |
| Mix | 7,319 | 7,320 | 1 |
| Fill and move | 61,202 | 73,487 | 12,290 |

The short and long move runs share a fixed 4,096-word fill. Subtracting
them isolates 3,072 extra MOVEW words. The cost rose from 9.365 to 11.363
clocks per word. No board benchmark was run.

The legacy test script still exits in the C sound trace generator. Its
separately invoked CPU harness rejects the packed image version. Legacy
lockstep remains unverified. The contention monitor now uses the current
cache signal names and passed lint. No demo performance is inferred.
