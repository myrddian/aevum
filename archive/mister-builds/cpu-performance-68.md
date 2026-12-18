<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Why doubling the clock bought 1.20× on the shell replay

## Identical software on builds 66 and 67

Verilator ran the same build 66 Native.uco, Kernel.c3n and Shell.img through the compact simulation. Each run preloaded the kernel, shortened SDRAM and graphics clearing, executed the guest, mounted the disk, injected ver and returned to the prompt. The intervals exclude pre-guest initialization and include the fixture's fixed post-response delay. The requested clock periods give simulated guest time. Build 67 failed timing, so this is a performance model. Build 68 requires new system software.

The replay instrumentation assigns each guest edge exactly once, in table order. An edge retiring a microword counts as execution even if a fetch is outstanding. The second fetch row counts non-retiring execute edges with a prefetch active. It can overlap another cause of delay. Memory includes issue and waits, with retirement counted separately. A complete breakdown is more useful than comparing clocks alone.

| Guest edge | 66 cycles | 67 cycles | Change | 66 ms at 16 MHz | 67 ms at 32 MHz |
|---|---:|---:|---:|---:|---:|
| Microword retired | 11,582,132 | 11,560,492 | −21,640 | 723.88 | 361.27 |
| Hold or IRQ sleep | 145,339 | 93,541 | −51,798 | 9.08 | 2.92 |
| Waiting for native instruction | 2,942,447 | 10,020,912 | +7,078,465 | 183.90 | 313.15 |
| Other non-retiring edge with fetch active | 1,398,945 | 2,453,763 | +1,054,818 | 87.43 | 76.68 |
| Automatic operand transfers | 9,644 | 24,696 | +15,052 | 0.60 | 0.77 |
| Explicit memory access | 1,767,923 | 5,623,459 | +3,855,536 | 110.50 | 175.73 |
| Other | 1 | 1 | 0 | <0.01 | <0.01 |
| **Total** | **17,846,431** | **29,776,864** | **+11,930,433** | **1,115.40** | **930.53** |

The 16.6% shorter interval is a 1.20× speedup. Time retiring microwords fell by about 363 ms. Fetch-related time increased by 119 ms and explicit memory time increased by another 65 ms. The two fetch rows account for 68.2% of the extra cycles. Automatic operand transfers added only 0.17 ms. Build 67 performed 2,188 spills and 2,171 fills, compared with 2,182 and 2,165 on build 66. This workload benefits from reducing the register path delay more than from removing those transfers.

The replay is repeatable within a build. It has different interrupt timing between builds. Build 66 admitted 8,339,632 instructions and 67 admitted 8,323,927. The reported RAM hit fractions were 95.51% and 95.61% respectively. The earlier monitor counts shared RAM reads and the later one counts CPU reads. A hit still has a delivery cost.

## Identical short instruction loops on all three builds

[The fixture](../../fpga/test/compact/slot_loop.py) generates a tiny microprogram and a 256-byte guest loop. It writes the guest words through the CPU, warms up for 1,024 native slots and measures 32,768 more. Each iteration has 127 increments and one jump. The second variant adds an explicit cached data read to each increment. The test checks the final increment count, opcode, PC and number of native slots. Both variants keep operands off the stack.

| Test | 66 cycles | 67 cycles | 68 cycles | 66 target time | 67 and 68 target time |
|---|---:|---:|---:|---:|---:|
| Short instructions | 33,536 | 66,560 | 66,560 | 2.096 ms | 2.080 ms |
| With cached reads | 147,200 | 213,504 | 213,504 | 9.200 ms | 6.672 ms |

All three returned 16,384 fetch words in the first test and 16,640 in the second. In the first test, instruction supply averaged 2.047 CPU cycles per fetch word on 66 and 4.063 on 67 and 68, including branches. Doubling clock frequency has almost exactly cancelled that change. The calculation for the first test is about 15.63 million short slots/s at 16 MHz and 15.75 million at 32 MHz. The second variant gains 1.38× at the target clock.

### Where those clocks go

Build 66 could prepare a new fetch on the completion edge. In the [CSC](../../fpga/processor/compact/cons32_csc.sv), grant is issued only in IDLE. A RAM hit still passes through ROUTE and RETURN_CPU. [The CPU wrapper](../../fpga/processor/compact/cons32_csc_cpu.sv) denies new requests while grant is low. After consuming a reply, the bus needs a launch edge before CSC can accept the next command.

| Rising edge | Example in a continuous stream of cache hits |
|---|---|
| n | CPU bus registers command |
| n+1 | CSC accepts address and reads tag/data |
| n+2 | ROUTE matches the tag and registers the reply |
| n+3 | CPU consumes reply. Grant is still low |
| n+4 | CPU bus registers the following command |

A useful next experiment is a CPU-local next-fetch address register with a valid bit. Prepare it while the current read is in flight. Let the CPU present it when the bus returns to idle, preserving registered completions, redirect discard, instruction snoops and DMA arbitration. Measure the simple loop before doing another full-board fit. Sustaining one short instruction per cycle requires one 32-bit fetch word every two clocks on average. Removing just the relaunch bubble may not be enough.

## Reproduction

Run `sh fpga/test/compact/slot_loop.sh` for the current compact tree or pass a previous compact tree's absolute source root as the first argument. Each tree needs its own build/font8x16.bin. The scripts in the results bundle show the exact extra simulation counters for the build 66 and 67 shell runs. They use the local D-drive snapshot layout.
