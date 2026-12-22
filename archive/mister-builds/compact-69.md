<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 69b, CPU fetch and private-register software

This is the continuation of [68a](compact-68.md). Build 69 tested the CPU changes with the previous loader checks. Only **69b** accepts the matching native v7 kernel and v4 firmware in the compact loader. The cache experiments at the end are separate simulation variants. Neither Quartus fit includes CPU-local caches.

## What changed

- The [CPU and CSC contract](../../fpga/mister/csc-io.md) allows a successful full-word CPU RAM hit to return its result and accept a sequential instruction request on the same edge. The adapter prepares the next address in a register. CSC still decodes and checks each request. There is at most one outstanding CSC transaction.
- A pending DMA list gets the next turn. A redirect, fault, explicit access, full queue, reset, supervisor hold or RAM boundary can stop the stream. No new board or device pins are required. The private continuation bit is between the core and CPU adapter. There is no MMIO lookahead.
- The [64-word private operand file](../../spec/isa/native-v7.md) has no automatic backing transfers. DSP addresses explicit saves in RAM. RSP still addresses the return stack. The [v4 microcode](../../spec/microcode/format-v4.md) adds SAVE, RESTORE and EI_RET and handles interrupt frames up to full register depth. Use resident, trusted stack RAM. A partial fault during a multiword save cannot be resumed transparently. No MMU was added.
- The [v7 C and HolyC32 ABI](../../spec/abi/c-calling-v7.md) saves live values around calls, omits proven empty saves, passes up to 16 fixed argument words directly and uses a RAM argument block for larger and variadic calls. The compiler rejects known overflow. Unanalysed control flow and assembly still need review. Save boundaries can prevent SSA lifting and cross-call optimizations.
- Rebuild the kernel, boot stage, libraries, applications, assembly and Lisp modules together. Use C32N7, ELF flags 7 and C32U4. The build path native-stack-v6.c32u is historical. The header determines compatibility. Never retag a v6 program. The private emulator mode and [snapshot v20](../../spec/snapshots/format-v20.md) support this CPU. Full-machine snapshots with compact V2 graphics remain unsupported.

## Full-board fit

Quartus Prime Lite 23.1std.1 build 993, sys_top, 5CSEBA6U23I7, standard fit, seed 1. CPU and CSC 32 MHz, graphics and synth 64 MHz, SDRAM controller 128 MHz and external SDRAM clock 64 MHz. No timing constraint changes from 68a.

| Resource or timing | 68a | 69 | 69b |
|---|---:|---:|---:|
| Required ALMs of 41,910 | 31,883 | 31,757 | 32,005 |
| Occupied ALMs | 35,176 | 35,161 | 35,237 |
| Registers | 29,716 | 29,673 | 29,707 |
| M10Ks of 553 | 457 | 457 | 457 |
| DSPs of 112 | 62 | 62 | 62 |
| CPU with adapter, ALMs | 2,910.3 | 2,913.3 | 2,910.3 |
| CPU alone, ALMs | 2,897.5 | 2,879.5 | 2,875.2 |
| CSC, ALMs | 978.5 | 972.8 | 997.2 |
| Guest Fmax, MHz | 34.65 | 34.06 | 33.26 |
| Guest setup, ns | +1.196 | +0.947 | +0.591 |
| Guest hold, ns | +0.069 | +0.071 | +0.118 |
| Worst board setup, ns | −0.123 | +0.133 | −0.300 |
| Worst board hold, ns | −0.072 | +0.071 | +0.064 |

The CPU with adapter includes the core. Hierarchical ALMs are fractional fitter allocations. Build 69b leaves 9,905 ALMs by required logic or 6,673 unoccupied in placement, 96 M10Ks and 50 DSPs. The CPU uses 34 M10Ks and three DSPs. The CSC uses nine M10Ks. No memory or DSP increase over 68a.

**69b misses board timing.** Eight setup endpoints in one 64 MHz audio synth group fail at slow −40 °C, total negative slack −1.054 ns. The worst path runs from odd_wave RAM to the duplicated fr[20] register through four logic levels. No hold, recovery or removal failures were reported. The worst recovery, removal and minimum pulse width margins are +3.717, +0.393 and +0.781 ns. The guest domain's limiting path runs from the CPU control store to the dispatch store through nine logic levels. Both builds passed the 145-pin audit, SDRAM pin checks, TRAM and device isolation reports. TimeQuest still lists four unconstrained input ports and 50 unconstrained output ports, with no unconstrained clocks. Build 69 clears constrained timing but has incompatible loader checks. Neither image is cleared for deployment.

These fits used commit 802c50a plus the local CSC and CPU work. The later PP64 change in 75af49f touches the graphics logic and SDRAM budgets. A separate integration patch against that base needs its own fit.

## Performance in integrated RTL

The [previous measurements](cpu-performance-68.md) used the older ABI. To separate the fetch effect from software changes, replay the previous shell on a temporary build 67 adapter with sequential fetch and the original operand transfer priorities. This comparison never loads old firmware on the new private-register CPU.

| Shell replay through ver | Guest clocks | Target time |
|---|---:|---:|
| 66 at 16 MHz, previous software | 17,846,431 | 1,115.40 ms |
| 67 at 32 MHz, previous software | 29,776,864 | 930.53 ms |
| 67 plus sequential fetch, previous software | 23,382,145 | 730.69 ms |
| 69b at 32 MHz, v7 software | 31,899,754 | 996.87 ms |

On the previous software the change alone saves 21.5% elapsed time. Instruction wait drops from 10,020,912 to 5,174,973 clocks. On the migrated software the complete run takes 36.4% longer than the old-software fetch experiment. Relative to 67 without the optimization the run takes 7.1% longer. The CPU clock by itself is a poor predictor of software performance.

| Guest edge in v7 replay, counted once in row order | Clocks |
|---|---:|
| Microword retired | 14,218,464 |
| Host hold or IRQ sleep | 94,245 |
| Native instruction wait | 4,794,660 |
| Other non-retiring edge with instruction fetch active | 3,196,873 |
| Explicit memory issue or wait | 9,595,459 |
| Other | 53 |

The run admitted 8,555,201 native instructions, completed 1,910,954 explicit reads and 779,667 stores and reached a live depth of 12. SAVE and RESTORE were admitted 6,698 and 6,695 times respectively. Their executing clocks, including stalls, sum to 531,234 or 16.60 ms. This overlaps the table above. It excludes instruction delivery and indirect effects on code generation. The previous software with sequential fetch completed 782,032 explicit reads and 382,409 stores. The new software does much more memory work than just the 34,514 transfers counted during SAVE and RESTORE.

| 32,768-slot warm loop at 32 MHz | 68a clocks | 69b clocks | Speedup |
|---|---:|---:|---:|
| 127 increments and one jump per iteration | 66,560 | 34,048 | 1.95× |
| Plus one cached read per increment | 213,504 | 196,608 | 1.09× |

The short loop reaches 30.8 million slots/s. It returned 16,640 fetches including 256 fall-through replies for byte 256, one per iteration. The fixture checks every admitted PC and opcode. No fall-through word executed.

## Verification and scope

- Clean Linux/WSL build with Clang and Odin, make all and build/compact-probe. The default, system and GUI disk images compared byte-for-byte equal within a build. make test-core passed C components, 290 machine tests and monitor integration. Guest tests covered arguments, console capture, timeout, compiled Lisp and disk writes. The compact graphics emulator reached the graphical desktop.
- Compiler checks passed 196 expected results, 10 expected traps and 273 optimizer checks. Native, microcode and compiler loop-cache integration tests passed. The loop-cache fixture fell from 1,496 to 1,288 edges with 103 to 35 local loads and 23 stores in both. These are targeted suites. The entire repository test matrix was not run.
- Compact RTL bus, private register, slot and continuation tests passed. The stream test observed 1,477 chained reads, 24 redirects and 24 stale replies, plus DMA invalidation and poison handling. The reference differential run used the previous CPU and tools.
- Loader simulation rejected C32N6 and C32U3 before the first write. It loaded 191,964 kernel payload bytes, cleared 16,585,252 bytes, programmed 4,096 control words and 1,024 dispatch entries, and read LBAs 0, 1 and 65,535.
- The integrated Verilator test used shortened RAM initialization, a preloaded kernel and a mounted disk. Guest counts include the fixed post-response delay and exclude hardware initialization. The separate disk with /BIN/PROBE returned ver at 31,900,091 clocks and printed Compact checks passed at 69,393,229. It exercised multiply, graphics, PCM and DSP through the kernel. The normal disk omits the probe. Kernel, firmware, shell executable and test DSP contents matched after the final rebuild. These are simulations. No core was loaded on a board.
- To reproduce the hardware run, follow [the CSC build instructions](compact-67.md) using a clean template and fpga/mister/compact.py. Run quartus_sh --flow compile CONS32, the board pin audit and the guest, violations, SDRAM, TRAM and isolation reports. Check the multi-corner slack directly.

## CPU cache experiment

The two DMA lists and the existing direct-mapped 8 KiB physical RAM cache reside in the CSC. The simulation adds CPU-local storage at the CPU adapter, above that cache. A local hit never asserts a CSC command. Both misses and stores use the normal physical bus. There are no direct links to devices. The additional local lookup signals stay within the CPU boundary.

| Simulated CPU cache configuration | Guest clocks | At 32 MHz | CPU RAM reads reaching CSC | Time saved |
|---|---:|---:|---:|---:|
| 69b, CSC only | 31,899,754 | 996.87 ms | 7,547,418 | 0.0% |
| 2 KiB instruction, direct-mapped | 28,361,309 | 886.29 ms | 2,669,745 | 11.1% |
| 2 KiB instruction and 2 KiB data, direct-mapped | 24,927,913 | 779.00 ms | 1,000,347 | 21.9% |
| 2 KiB two-way instruction and 2 KiB direct-mapped data | 24,651,215 | 770.35 ms | 684,698 | 22.7% |

All runs use the same final kernel, microcode and shell disk. The benchmark starts at guest execution and ends at the ver response plus the test delay. The experimental adapter uses registered, one-word lookups and ordinary miss issue in place of chaining CSC hits. These are complete adapter comparisons. Different interrupt timing and speculative fetch cancellations slightly change instruction counts.

The dual direct-mapped run served 5,042,301 local instruction requests and 1,669,481 local data requests. Write-through full-word stores update the data entry on CSC success. Partial writes invalidate the entry. The instruction side invalidates the entire indexed set on a CPU or DMA RAM write. DMA writes also invalidate the indexed data entry. Clearing an unrelated alias is conservative. Faults, refused requests and stale responses cannot fill either cache. MMIO and ROM bypass both. There is no write-back queue or dirty state.

The shell did not exercise contention with the list engines. A separate test withheld grant for a simulated list, saw 51 local instruction hits during that interval and verified execution of a DMA-modified instruction. The data test checked a DMA replacement, full-word store update and byte-store invalidation. These tests exercise coherence at the bus interface. No DMA throughput claim follows from the shell timing.

An access-order replay of 5,685,596 issued instruction requests including cancellations found 89.50% locality at 2 KiB direct-mapped, 98.03% at 2 KiB two-way and 98.48% at 4 KiB direct-mapped. That model drops exact matches on writes and assumes an immediate fill. It differs from hardware latency and the conservative RTL invalidations. Trying one word ahead at 2 KiB direct-mapped gave 648,910 total fills in this idealized model. Looking four words ahead gave 739,026 fills for only 0.18 percentage points more coverage. Neither prefetch model predicts cycles. No speculative execution was introduced.

Start with the direct-mapped pair for a timing experiment. The two-way instruction variant saves another 8.65 ms and about 316,000 external CPU reads on this workload. Retest the two-way design if concurrent DMA traffic is limiting performance. A 512-entry direct-mapped bank with a 32-bit payload, 13-bit physical tag and one valid bit stores 23,552 bits. Two direct-mapped banks would nominally use six M10Ks at 512 by 20. A two-way instruction bank uses two 256 by 47 arrays plus replacement state, for about four M10Ks on the instruction side and three on the data side. Quartus must verify mapping, ALMs, the new CPU address-to-index path, hit-to-retirement path and post-route timing. Add precise permission checks and translation or flush rules before enabling address translation.
