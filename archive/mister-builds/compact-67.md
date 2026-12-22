<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 67, the 32 MHz CPU and CSC fit

The full MiSTer target uses Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, standard placement and seed 1. The baseline is [build 66](compact-66.md) seed 1. The source snapshot starts at 802c50a86810d502227fab93edd948f6e4e41bc1. The template, board assignments, font and software images match the baseline. Only the new RTL and its timing requirements differ. This is a combined CPU and fabric experiment. It cannot isolate the area effect of the clock alone.

## What changed

- The [CSC](../../fpga/processor/compact/cons32_csc.sv) owns physical arbitration, an 8 KiB direct-mapped write-through cache, two list engines and the [address map](../../fpga/mister/csc-map.md). A shared 53-bit MMIO payload, four one-cycle selects and four 34-bit registered replies implement [Option B](../../fpga/mister/csc-shared-bus.md). Transfer selection is one-hot and the accepted payload remains stable through waits.
- The CPU and CSC share 32 MHz. The GFX and synth engines use 64 MHz. The SDRAM controller uses 128 MHz and the SDRAM clock stays at 64 MHz. The 25.6 MHz display clock is unchanged. The RAM reply constraint stays at 7.812 ns. The cache moved from the SDRAM wrapper to the CSC.
- CPU changes include a registered reply boundary, operand registers for multiply, a held path for uncommon address calculations and a stack RAM index independent of the peripheral reply data. Preserve the existing register-stack ABI for comparison. [The 64-register proposal](operand-registers-proposal.md) and a future MMU are outside the fitted design.
- CPU, memory, boot, service and interrupt signals are described in the [I/O contract](../../fpga/mister/csc-io.md). The [elaborated inventory](../../fpga/mister/compact-ports.md) includes the internal CPU and slot adapters. CPU translation and user/kernel protection are future work. Boot uses the current physical address map.

## Area

| Full board | 66 | 67 | Change | Remaining on 67 |
|---|---:|---:|---:|---:|
| Required ALMs | 32,073 | 32,271 | +198 | 9,639 |
| Occupied ALMs | 35,369 | 35,541 | +172 | 6,369 |
| Registers | 29,695 | 29,822 | +127 | |
| M10K | 458 | 458 | 0 | 95 |
| DSP | 62 | 62 | 0 | 50 |
| PLL | 3 | 3 | 0 | 3 |
| Physical pins | 145 | 145 | 0 | |
| Virtual pins | 0 | 0 | 0 | |

The two ALM rows describe one placement. Required ALMs account for recoverable space. Hierarchical allocations depend on packing and cross-boundary optimization.

| Fitted hierarchy | 66 ALMs | 67 ALMs | Notes |
|---|---:|---:|---|
| Guest machine | 24,345.1 | 24,551.1 | Includes all devices |
| CPU core | 3,014.3 | 3,251.5 | Includes stack, ALU and CPU bus |
| Stack unit | 844.6 | 893.0 | Original RAM-backed semantics |
| CPU bus unit | 250.6 | 196.4 | Inside CPU |
| ALU | 426.8 | 400.6 | Inside CPU |
| Two list engines | 472.5 | 468.4 | Inside CSC on 67 |
| SDRAM wrapper | 294.6 | 227.7 | Nine M10Ks moved to CSC |
| CSC including cache, decode and lists | — | 966.4 | Includes the 468.4 above |
| CSC excluding lists | — | 498.0 | 415.8 local plus 82.2 decoder |
| Four registered reply adapters | — | 264.3 | Inside slot wrappers, outside CSC |

The original interface estimate used exclusive allocations for machine, SoC wrapper, CPU bus, dual CPU port, RAM frontend, video port, audio endpoint and system I/O. Those sum to 1,267.4 ALMs on 66. On 67 replace the dual port with the CSC and decoder, include all slot wrappers and replies and keep the list engines excluded. The corresponding total is 1,187.2 ALMs, down about 80. These are accounting boundaries. The whole-board difference of +198 is the capacity measure.

## Timing and next changes

**Build 67 fits but fails timing. Do not deploy the generated RBF.** Quartus returned success for compilation. TimeQuest determined the following worst slacks across corners.

| Timing check | 66 ns | 67 ns |
|---|---:|---:|
| Setup | +0.353 | −5.106 |
| Hold | +0.098 | −0.216 |
| Recovery | +3.808 | +3.576 |
| Removal | +0.262 | +0.320 |
| Minimum pulse width | +0.781 | +0.781 |

The guest clock Fmax report changed from 16.96 MHz to 24.12 MHz. That is an estimate for its own clock domain, with no guarantee that every other domain or crossing meets timing there. The target was 32 MHz. The 128 MHz memory domain passed setup (+0.245 ns) and hold (+0.169 ns). The 64 MHz domain missed both. As in the baseline there are zero unconstrained clocks and four input and 50 output ports without full constraints.

Violations are counted once per endpoint and check across corners. The source is the worst observed path to that endpoint.

| Check and start | Endpoints | Worst ns | Levels | Worst destination |
|---|---:|---:|---:|---|
| Setup, CPU A register memory | 499 | −5.106 | 19 | CPU bus addr[30] |
| Setup, CPU microcode store | 1 | −0.127 | 9 | Dispatch store address |
| Setup, synth even_wave | 2 | −0.041 | 4 | fl[20] and a replica |
| Hold, sound payload[11] | 1 | −0.216 | 0 | Synth bus_data[11] |

The old disk-to-multiplier-to-stack path is absent from the violating groups. The new worst path uses the falling-edge A RAM output and a rising-edge destination. The available edge spacing is 15.625 ns. The fitted data path takes 18.785 ns before clock skew and setup costs. It traverses the ALU shifter, stack address comparison, alias_hit, SPILL owner selection, fetch address adder and CPU bus address register. This is a static path through common selection logic. It does not prove all these actions occur in one legal instruction.

The 499 A-register paths include 268 control-store endpoints. Removing automatic spills would remove one source of control dependence. It cannot guarantee closure for microcode sequencing or sound. First evaluate a registered operand and effective-address stage and compute the next fetch address independently of spill selection. Keep memory effects and retirement single-shot under stalls. Check the dispatch read address separately. In sound, review the 32 to 64 MHz payload capture edge and register the waveform result before flag generation if needed. Verify both setup and hold after fitting. No timing exception has been added to hide these paths.

## Pin and isolation audits

The pin checker verified 145 physical pins and zero virtual pins. All 408 SDRAM pin checks passed, worst slack +1.529 ns. The post-fit TRAM check passed. The first isolation audit flagged the registered cpu_run control reaching disk and SYS logic through the specified advance signals. Across all corners the 32 reported paths came from that single register. The diagnostic now keeps the full CPU query and also queries the other 5,299 register nodes independently. The check fails if any CPU node is unclassified. The final isolation audit passed. All 48 setup and hold queries from the private CPU group to the six device groups across four corners returned no path. No design or SDC change was made between audits.

## Software and performance checks

Verilator 5.020 ran the same build 66 Native.uco, Kernel.c3n and Shell.img. Both simulations ran the kernel, mounted the disk, launched the shell and responded to ver from the input FIFO. The counter spans guest execution through a fixed post-response delay. The fast runs shorten memory clearing and preload the guest kernel. They exclude pre-guest initialization and use simulated devices.

| Guest observation | 66 | 67 |
|---|---:|---:|
| Cycles | 17,846,431 | 29,776,864 |
| At requested clock | 1.115402 s | 0.930527 s |
| RAM reads observed | 5,970,089 | 6,154,362 |
| Cache hits | 5,701,819 | 5,884,226 |
| Hit fraction | 95.51% | 95.61% |

The requested periods give a 16.6% shorter interval or 1.20× speedup despite a 67% increase in guest cycles. The old monitor counted shared RAM completions and the new monitor counts CPU RAM reads. Timer-driven work and the fixed-cycle test delays also differ in real time. The percentages are indicative, with no claim of an isolated CPU throughput measurement. A second build 67 run included production memory clears and the 192,640-byte native download. It returned the shell version after 29,776,849 guest cycles.

The compact bus suite passed the signal inventory and source checks, 26 dedicated CSC transactions, PCM, DSP image programming, DMA stall/IRQ tests, address aliases, GFX, reset isolation and stack arithmetic. The DSP smoke program now waits at least one sample period at 32 MHz. The SDRAM suite passed 21,518 reads and 5,134 writes in each of two cache configurations. The overlap test in [the register proposal](operand-registers-proposal.md) is a deliberately extreme example.

For reproduction run sh fpga/test/compact/bus.sh and sh fpga/test/compact/memory.sh with the matching microassembler and font built. Use sh fpga/test/compact/test.sh --boot with the corresponding guest files. To reproduce the fit, stage fpga/mister/compact.py with the build 66 template and run quartus_sh --flow compile CONS32, then use the pin and TimeQuest scripts in this directory. The physical board was left untouched. The prototype has no emulator timing migration or MMU translation tests.
