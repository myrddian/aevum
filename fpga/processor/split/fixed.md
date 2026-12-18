<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Fixed-work CPU comparison

[Application results](ipc.md) · [Execution contract](integration.md) ·
[Test runner](../../test/compact/test.sh) · [Workloads](../../test/compact/fixed.py)

## Write-back with caller-owned registers

The same caller-save binaries ran against both cache policies. Each interval
subtracts the 20-iteration run from the 220-iteration run. The combined
IPC divides total instructions by total clocks.

| C loop | Native | Write-through clocks | Write-back clocks | Write-through IPC | Write-back IPC |
|---|---:|---:|---:|---:|---:|
| Instruction walk | 4,400 | 5,814 | 5,822 | 0.7568 | 0.7558 |
| Bitmap lookup | 7,000 | 8,425 | 7,628 | 0.8309 | 0.9177 |
| Relocation checks | 24,800 | 29,696 | 28,022 | 0.8351 | 0.8850 |
| Combined | 36,200 | 43,935 | 41,472 | 0.8239 | 0.8729 |

The 2 KiB write-back cache improved aggregate IPC by 5.94%. Including startup
in the three long runs gives 0.7987 and 0.8509 IPC. Data waits fell from
3,344 to 874 clocks. Of 4,200 data reads, 3,883 completed locally.
The walk had no stores and took eight extra wait clocks.

Across the measured interval the CPU retired 1,400 local stores and no
additional evictions. SDRAM read bytes fell from 608 to 432 and write bytes
from 5,600 to zero. This excludes startup and the eventual dirty drain.
For example, both relocation runs wrote 52 bytes before the HALT sample.
The 12 KiB MOVEW control took 28,801 clocks versus 28,797. Add and compare
sustained 1 IPC. Multiply, divide and mixed arithmetic clocks were unchanged.

`sh fpga/test/compact/test.sh --fixed` also runs the [coherence regression](../../test/compact/writeback.c).
It exercises dirty list and descriptor reads, scalar and burst transfers,
both DMA channels, byte stores, conflicting tags, modified instructions
and warm handoff to both simulated SDRAM chips. The CSC tests inject
a failed clean and check retry. These are RTL results. Placement, timing
and hardware performance remain unmeasured.

## Caller-owned registers on the same cached RTL

The compiler now uses the [isolated v7 call contract](../../../spec/abi/c-calling-v7.md).
The baseline is the experimental shared register ABI in the data cache run below.
Both sets of C images were rebuilt and rerun with the same split CPU, microcode,
2 KiB data cache and 20-to-220 iteration subtraction. IPC is native instructions
divided by CPU clocks. The combined row divides totals.

| C loop | Previous clocks | Caller-save clocks | Previous IPC | Caller-save IPC | Caller-save native |
|---|---:|---:|---:|---:|---:|
| Instruction walk | 5,750 | 5,814 | 0.7652 | 0.7568 | 4,400 |
| Bitmap lookup | 7,033 | 8,425 | 0.9100 | 0.8309 | 7,000 |
| Relocation checks | 21,814 | 29,696 | 0.9719 | 0.8351 | 24,800 |
| Combined | 34,597 | 43,935 | 0.9249 | 0.8239 | 36,200 |

The same work took 27.0% more clocks. Including startup in the three long
runs gives 0.8745 and 0.7987 IPC. The six assembly controls matched their
previous clocks, opcode counts, pin traffic and halt results.

Bitmap stores and reloads one counter per call. Relocation stores and
reloads four live words per call, then rebuilds its register positions.
These 200 additional iterations account for all 1,000 extra word writes.
Total SDRAM pin traffic rose from 2,048 to 6,208 bytes. Data wait clocks
rose from 1,188 to 3,344. The instruction walk's loop body was unchanged.
Its 64 extra clocks were all data waits.

The caller tests also ran on the RTL with the default, unguarded SSA
and non-SSA compilers. They covered 96 levels of indirect recursion,
nested arguments, a separate source file and register reuse around loops.
Each execution halted with one word, 42. These are simulation results.

## Adding the CPU data cache

Both runs use split fetch, one-step JZ and the same experimental ABI
binaries. The second enables the [2 KiB CPU data cache](integration.md).
All 18 short runs matched on native opcode counts, result, final PC,
peak depth, logical RAM reads, writes, bytes written and MMIO count.

| Workload | Native | Previous clocks | With data cache | Previous IPC | New IPC | Local reads / total |
|---|---:|---:|---:|---:|---:|---:|
| Instruction walk | 4,400 | 6,750 | 5,750 | 0.6519 | 0.7652 | 500 / 600 |
| Bitmap lookup | 6,400 | 7,821 | 7,033 | 0.8183 | 0.9100 | 394 / 400 |
| Relocation checks | 21,200 | 24,200 | 21,814 | 0.8760 | 0.9719 | 1,193 / 1,200 |
| Combined | 32,000 | 38,771 | 34,597 | 0.8254 | 0.9249 | 2,087 / 2,200 |

The 20-to-220 iteration deltas give 12.1% more throughput. Including
startup in the long runs gives 0.7983 to 0.8746 IPC. Register-only loops
and MOVEW had unchanged incremental clocks. The 2,597 clocks above one
per instruction are 1,188 data waits, 9 fetch waits and 1,400 extra
execution clocks for LOADHS and CALL. Every avoided CSC read saved two
clocks in this mix.

### SDRAM pin traffic

The test counts four bytes per BL2 read and two per single-beat write,
including prefetch, masked lanes and instruction refills. DMA and PCM
were inactive. At 32 MHz the rate in decimal MB/s is bytes times 32
divided by the CPU clock count. The raw 96 MHz, 16-bit peak is 192 MB/s.
The percentage measures data beats, excluding row commands, refresh and
turnaround. It cannot predict spare sustained bandwidth.

| Loop | Read bytes | Write bytes | MB/s | Share of raw peak |
|---|---:|---:|---:|---:|
| Instruction walk | 400 | 0 | 2.23 | 1.16% |
| Bitmap lookup | 48 | 800 | 3.86 | 2.01% |
| Relocation checks | 0 | 800 | 1.17 | 0.61% |
| Combined C loops | 448 | 1,600 | 1.89 | 0.99% |
| MOVEW | 12,336 | 12,288 | 27.36 | 14.25% |

The previous C run moved the same 2,048 bytes at 1.69 MB/s. Local hits
mostly replace CSC hits. Including startup, the long C runs moved 4,852
bytes at 3.22 MB/s. MOVEW copied 12,288 useful bytes in 28,797 clocks
(13.65 MB/s). The source stream did not reuse cached words. These are
short RTL simulations. FPGA area and timing remain unverified.

## Split fetch and single-cycle JZ follow-up

This RTL comparison uses the experimental register ABI compiler for every
column. The six C binaries and stack-v6 microcode are identical across
runs. The older 74/75 comparison below used a different compiler. Use
the first column here as the hardware baseline for this change.

| C workload | Native | Original 75 clocks | Split fetch only | Split fetch + JZ | Original IPC | Final IPC |
|---|---:|---:|---:|---:|---:|---:|
| Instruction walk | 4,400 | 8,552 | 7,150 | 6,750 | 0.5145 | 0.6519 |
| Bitmap lookup | 6,400 | 10,610 | 8,021 | 7,821 | 0.6032 | 0.8183 |
| Relocation checks | 21,200 | 33,602 | 27,202 | 24,200 | 0.6309 | 0.8760 |
| Combined | 32,000 | 52,764 | 42,373 | 38,771 | 0.6065 | 0.8254 |

The harness subtracts the 20-iteration control from the 220-iteration
run and divides additional native admissions by additional CPU clocks.
The intermediate run disabled only fast_jz in the staged simulation
sources and measured 0.7552 IPC. Including startup in the three long
runs gives 0.5890, 0.7397 and 0.7983 IPC respectively.

| Incremental C clocks | Original 75 | Split fetch + JZ |
|---|---:|---:|
| One per instruction | 32,000 | 32,000 |
| Fetch wait | 9,208 | 9 |
| Data wait | 6,556 | 5,362 |
| Additional JZ execution | 3,600 | 0 |
| Additional CALL and LOADHS execution | 1,400 | 1,400 |

All 3,200 incremental JZ instructions used one microinstruction each.
Fetch conflicts within data waits fell from 1,202 to zero across the
three C loops. The remaining data waits include 2,600 issue clocks,
2,362 read waits and 400 write waits. The local instruction cache and
the CSC share a miss path. These small hot loops favor the local cache.

| Register loop | Original IPC | Final IPC |
|---|---:|---:|
| ADD | 0.8846 | 1.0000 |
| Signed comparison | 0.7857 | 1.0000 |
| Dependent MUL | 0.6250 | 0.7143 |
| DIVU | 0.3235 | 0.3548 |
| Mixed DIVU and MUL | 0.3611 | 0.3939 |

MOVEW took 28,797 clocks for 12,288 extra bytes, down from 28,967.
It still recorded 22 fetch conflicts. Stores can evict an instruction
at the same cache index. All 18 original and final runs matched on
opcode counts, data request counts, bytes written, final PC, return
value and peak live depth. These are Verilator results. FPGA timing,
area and application throughput remain unmeasured for this change.

## Original build 74 and 75 comparison

Across three compiled C workloads, both CPUs executed 32,400 additional
native instructions. The 32 MHz CPU clock count fell from 80,962 to 73,360.
That gives **0.4002 to 0.4417 IPC**, a **10.36% throughput gain** (12.81 to
14.13 million native instructions/s assuming the clock target). This
aggregate weights the jobs by measured work. Relocation checking contributes
two thirds of the instructions. It is specific to this workload mix.

| Workload | Native | 74 clocks | 75 clocks | 74 IPC | 75 IPC | Throughput change |
|---|---:|---:|---:|---:|---:|---:|
| C instruction walk | 4,400 | 10,150 | 8,552 | 0.4335 | 0.5145 | +18.7% |
| C bitmap lookup | 6,400 | 13,807 | 13,008 | 0.4635 | 0.4920 | +6.1% |
| C relocation checks | 21,600 | 57,005 | 51,800 | 0.3789 | 0.4170 | +10.0% |
| Register ADD | 4,600 | 5,400 | 5,200 | 0.8519 | 0.8846 | +3.8% |
| Signed comparison | 2,200 | 3,800 | 2,800 | 0.5789 | 0.7857 | +35.7% |
| Dependent MUL | 3,000 | 4,600 | 4,800 | 0.6522 | 0.6250 | −4.2% |
| DIVU loop | 2,200 | 57,400 | 6,800 | 0.0383 | 0.3235 | 8.44× |
| DIVU and independent MUL | 2,600 | 57,600 | 7,200 | 0.0451 | 0.3611 | 8.00× |

CPU MOVEW moved an additional 3,072 words in 28,967 clocks on each
design. This gives **9.43 CPU clocks per word, 13.58 MB/s**. The metric
is useful payload. The read and write together carry twice the payload.
This uses the CPU instruction and the CSC. The separate DMA block engine
was idle. MOVEW can re-enter dispatch in chunks, so compare bytes and clocks.

## Where the clocks went

| Workload | Fetch waits 74 → 75 | Data waits 74 → 75 | Arithmetic waits 74 → 75 |
|---|---:|---:|---:|
| Walk | 1,400 → 1,000 | 1,750 → 1,752 | 0 → 0 |
| Bitmap | 2,203 → 1,803 | 3,204 → 3,405 | 0 → 0 |
| Relocation | 5,210 → 3,610 | 15,795 → 15,790 | 0 → 0 |
| ADD | 600 → 400 | 0 → 0 | 0 → 0 |
| Compare | 600 → 400 | 0 → 0 | 0 → 0 |
| MUL | 600 → 400 | 0 → 0 | 800 → 1,200 |
| DIVU | 600 → 400 | 0 → 0 | 0 → 4,000 |
| Mixed | 600 → 400 | 0 → 0 | 200 → 4,000 |
| MOVEW | 294 → 294 | 13,121 → 13,121 | 0 → 0 |

Build 74 spends most division clocks executing microinstructions, so
those clocks appear as work. Build 75 issues 200 divides and counts
4,000 blocked execution clocks. In the mixed case 800 younger operations
issued with older work outstanding. The arithmetic column includes waits
for an execution unit or ordered commit. Fetch waits take priority if the
CPU is also waiting for the next instruction. Data waits include the
request issue edge and contention for the bus.

The MUL loop has four dependent products per iteration. The new queue
and registered multiplier add 400 blocked clocks across 800 products.
Saving 200 fetch waits leaves a 200-clock regression. The next test
should isolate result forwarding and draining at SWAP. The current
implementation waits for ordered commit before the generic handler runs.

## What limits IPC

In the compiled C runs using the original build 74 profiling image,
the counters partition all 73,360 build 75 clocks as follows.

| Category | Clocks | Share |
|---|---:|---:|
| Native execution lane issues | 15,200 | 20.7% |
| Retired microinstructions | 30,800 | 42.0% |
| Fetch queue waiting | 6,413 | 8.7% |
| Data request issue | 9,400 | 12.8% |
| Waiting for an outstanding prefetch before data | 1,989 | 2.7% |
| Data read wait | 7,558 | 10.3% |
| Data write wait | 2,000 | 2.7% |

The CPU made 20,203 incremental instruction reads with 20,203 hit
events, and 7,400 data reads with 7,374 hits. These are differences
between the two runs. Fetch queue waits include redirection and the
time to obtain an instruction on a hit. Only six incremental fetch
waits coincided with a physical memory request.

The 9,400 data operations cost 20,947 clocks outside execution. Issue
and one wait per access alone account for 18,800 clocks. The CPU
[issues requests and holds the executing MIR until own_done](../compact/cons32_cpu.sv).
This prevents the next independent instruction from covering those
cycles. Only the arithmetic lane issues behind an outstanding result.

| Opcode | Native count | Microinstructions | Additional data clocks |
|---|---:|---:|---:|
| LDL | 5,200 | 10,400 | 11,000 |
| STL | 1,600 | 4,800 | 3,199 |
| JZ | 3,200 | 6,800 | 0 |
| LOADHS | 200 | 1,200 | 400 |
| CALL | 400 | 800 | 1,200 |
| LEAL | 200 | 400 | 0 |

These handlers explain all 13,600 extra microinstruction clocks over
one cycle per native instruction. Together LDL and STL occupy 29,399
clocks including data accesses. Predicting a JZ target does not eliminate
the microcode that pops and tests the condition. Even removing all fetch
and data waits would leave 46,000 execution clocks for 32,400 instructions,
or 0.704 IPC with this mix. This is a counterfactual bound holding the
execution counts constant.

An experiment worth measuring next is a native frame-relative address path
for LDL/STL with a registered request and a tagged load destination. Carry
the original PC to the eventual response, interlock consumers, and drain
before an ordering boundary. Keep store side effects in order. Test a
single-operation JZ separately so its gain is measurable. No changes to
the external CSC port or the physical memory controller are required to
measure either proposal.

## Current microcode cross-check

Set TRACE_LDL=1 for a per-edge log of the first six local loads.
Both RTL builds also ran all nine fixed-work pairs with the in-tree
stack-v6 image (4c349d86). Its shortened STL and LEAL handlers reduced
build 75 execution by 1,800 microinstructions while adding 203 data wait
clocks. Net saving is 1,597 clocks. Compiled C aggregate IPC rose from
0.4083 (74, 79,359 clocks) to 0.4515 (75, 71,763 clocks). Both ran 32,400
instructions with no incremental MMIO, sleep or DMA.

| Current 75 C workloads | Clocks | Share |
|---|---:|---:|
| One execution clock per instruction | 32,400 | 45.1% |
| Additional microcode work | 11,800 | 16.4% |
| Data access overhead | 21,150 | 29.5% |
| Waiting for fetch | 6,413 | 8.9% |

The CSC reports 20,202 incremental instruction reads and the same number
of instruction hit events. Data hits remain 7,374 of 7,400. Of 21,150
data clocks, 9,400 issued requests, 2,192 waited for a prefetch to release
the bus, 7,558 waited for reads, and 2,000 waited for writes.

LDL takes 21,400 clocks and STL takes 6,598. Together these instructions
account for 39.0% of total clocks and 53.9% of clocks above the one-IPC
target after allowing one clock for each of the 6,800 instructions.
JZ adds another 3,600 execution clocks above its 3,200 instruction count.
Eliminating only fetch waits gives a hypothetical 0.496 IPC. Eliminating
all fetch and data waits with identical execution work gives 0.733 IPC.

## Tracing the largest cost

The current microcode run shows 6,800 frame-relative memory operations
for 32,400 instructions. The observed peak number of live private
registers includes program setup. The instruction walk peaked at five
and issued no incremental LDL or STL. Bitmap peaked at six and issued
600 loads and 200 stores. Relocation peaked at five and issued 4,600
loads and 1,400 stores, or **23 loads and seven stores per entry**.
These explicit local accesses account for 88% of all frame accesses
in the three programs. No register overflow is involved.

One cache-hit LDL in the relocation run took four edges. The CPU and CSC
were sampled at the rising clock. The payload belongs to the request
accepted at 12861, even though the bus can present a new address by 12862.

| CPU clock | Micro-PC | Observed action |
|---:|---:|---|
| 12859 | 0CB | Copy the decoded displacement to M5 |
| 12860 | 0CC | Add frame pointer A12 and M5, issue the registered request |
| 12861 | 0CC | CSC accepts address 00FFFFE4, lookup hits |
| 12862 | 0CC | CPU samples own_done, pushes the result and retires |

The [LDL handler](../../../microcode/native/frames.uasm) separates
NEXT_WORD and LOAD. The [CPU bus](../compact/cons32_cpu_bus.sv) holds one
owner. The [CSC](../compact/cons32_csc.sv) registers hit data and returns
it the following edge. A second load in the same sample encountered an
instruction fetch at the address issue edge. Its five edges were 12871
through 12875. All three programs ran against the same RTL, including
the hit path. The data grant remains serialized even when the cache hits.

### Why the compiler uses frame slots

The [relocation example](../../../tools/xchbench/cc-reloc.c) calls
text_relocation and has multiple early returns. The compiler reported
`ssa: check refused context`. The [call generator](../../../compiler/codegen_call.c)
emits SAVE and RESTORE around calls. The [SSA scan](../../../compiler/ssa_lift.c)
rejects either operation. The [final operand pass](../../../compiler/codegen_stack_locals.c)
can subsequently remove redundant save pairs, after the SSA decision.
The [loop register pass](../../../compiler/codegen_loop_registers.c)
also rejects loops with calls or returns. The emitted loop repeatedly
loads the same frame slots, including offsets −8, −40, −44 and −52.

| Compiler option tested in isolation | Walk clocks | Bitmap clocks | Relocation clocks | Total |
|---|---:|---:|---:|---:|
| Default | 8,552 | 12,807 | 50,404 | 71,763 |
| --no-ssa | 7,975 | 12,807 | 50,800 | 71,582 |
| --cache-loop-locals | 12,050 | 19,011 | 58,000 | 89,061 |
| --auto-inline | 8,552 | 12,807 | 51,204 | 72,563 |
| --inline-static-leaves | 8,552 | 12,807 | 50,404 | 71,763 |
| --ssa --no-ssa-guard | 8,552 | 12,807 | 50,404 | 71,763 |

Each pair checked the return word and depth. The compiler itself was
unchanged. Compare total clocks here since options can change instruction
counts. The loop-local option disables the usual stack-local allocator
in [codegen.c](../../../compiler/codegen.c).

First test whether proving redundant SAVE/RESTORE before SSA admission
lets the register allocator keep more non-address-taken locals live. A
call that really needs preservation must retain it. Measure actual clock
reductions alongside the number of frame accesses and peak live depth.
On the hardware side, measure single-operation JZ and a frame load path
independently. Optimizing the compiler and speeding up LDL/STL overlap,
so adding their separate savings would double-count some operations.

### Allocation and the compiler cost model

[SSA allocation costs](../../../compiler/ssa_cost.c) use estimates from
native stack v6. PICK, PUT and XCH cost one clock at directly supported
depths. LDL costs four, STL five, and keeping a frame costs 13 for ENTER
and nine for LEAVE. Loop weight grows by eight per nesting level through
level four. The [SSA guard](../../../compiler/codegen_ssa_guard.c) compares
estimated clocks only for selected loop and call shapes. Its default
one-clock dispatch charge for DIV and MUL does not model pipeline latency.
The [inliner](../../../compiler/codegen_inline_plan.c) uses its own size and
call-site estimates.

The current relocation sample averages 4.12 clocks for LDL and 4.12 for
STL when charging execution and explicit data clocks. These figures omit
fetch waits and the averages vary with contention. An indexed operand
operation is one microinstruction regardless of supported depth.
Arithmetic normally consumes the top operands, so bringing another slot
to the top can require an extra instruction.

A diagnostic compiler build recorded SAVE (opcode 59) as the first
unsupported operation in the ordinary local allocation flow for both
check and _start in the relocation benchmark. Separate instrumentation
also recorded the SSA context refusal. Raising STACK_LOCALS_MAX from 12
to 32 in an isolated compiler copy produced byte-identical C32N binaries
for both sizes of all three C jobs. The compiler in the checkout is
unchanged. The next step is to make the analysis understand paired
call saves and restores before tuning costs or increasing the slot cap.

## Verification

The private-register test covers arithmetic ordering, IRQ during DIV,
operand faults, deferred bad slots, disallowed fetch, branch recovery,
frame operations and host hold. The standalone arithmetic and prediction
checks and the compact bus suite passed. For the separate legacy
processor suite, the current tools emit C32U v4 and C32N v7 while those
fixtures require v3 and v6. With REF_ROOT pointing to the matching source
snapshot 4abc226d, the legacy C/RTL differential suite passed. The legacy
suite tests the older processor. The application comparisons and the
private-register tests exercise the integrated pipeline.

## Reproduction and scope

Set BASELINE to the build 74 checkout and GUEST_BUILD to the shared
profiling build with cons32cc, cons32-native, native-stack-v6.c32u
(1ecdc3cf) and shell.img. From the build 75 checkout run

```sh
sh fpga/test/compact/test.sh --fixed74 > fixed74.log
sh fpga/test/compact/test.sh --fixed > fixed75.log
python3 fpga/test/compact/compare_fixed.py .
```

The same Verilator compact board and 96 MHz SDRAM model run both guest
programs to HALT. Subtract 20 iterations from 220, or 1,024 words from
4,096 for MOVEW. The subtraction removes matched setup, including the
RAM-size MMIO read, and most compulsory misses. It retains fetch,
execution, bus waits and refresh during the extra work. The harness
checks the returned word and live depth for every run. The comparison
also checks PC, instruction and data request counts, no DMA or sleep,
and zero incremental MMIO. MOVEW checks the last copied word and payload
byte count. Simulated clocks include no estimate of timing closure.
