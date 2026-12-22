<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 68a, private CPU operands at 32 MHz

**The CPU and CSC meet 32 MHz. The full board misses timing in two 64 MHz units.** The new CPU costs 354 fewer ALMs than build 67. Its register file passes the model and native tests with no automatic operand transfers.

This is an FPGA experiment with a new CPU ABI. Keep the release core and software together. Production image headers still load, and the old microcode, kernel and compiler assume RAM-backed operands. No physical board was updated. Read [the migration plan](private-operands-migration.md) before attempting a software boot.

## Design

- The compact CPU now has [three local execution interfaces](cpu-ports-68.md). ALU, signed MULT and the operand register file have separate ports. The microsequencer selects the writeback value and owns retirement. No extra execution stage or direct device connection was added. MULT keeps the existing operand capture and returns its full signed 64-bit product.
- The [register file](../../fpga/processor/compact/cons32_operand_file.sv) has 64 live positions of 32 bits each, addressed relative to the top. A 65th push vectors to overflow before mutation. The full index is checked before selecting six address bits. The CPU bus handles instruction fetches and explicit data transactions. The operand file issues none. DSP is a software-managed RAM pointer. The RAM return stack remains separate.
- On [build 67](compact-67.md) a falling-edge read from the A scratch bank left half a cycle for execution, including RAM alias checks and spill selection. Both build 68 variants remove that machinery and read the separate 256-word A bank asynchronously from distributed memory. This gives ordinary execution a full cycle. The dispatch store still reads on the falling edge.
- Build 68 used a single RTL array with three asynchronous reads. Quartus implemented the operand unit with 2,755 registers. Build 68a describes three independent read copies with one broadcast write. They contain identical backing words. TOS has a dedicated register so an exchange needs a single backing write. The two fits use identical interfaces and cycle counts. The comparison with 67 includes all CPU changes together.

## Fitted resources

Quartus Prime Lite 23.1std.1 build 993, full MiSTer sys_top, Cyclone V 5CSEBA6U23I7, standard fit, seed 1. The CPU and CSC target 32 MHz. Graphics and synthesis run at 64 MHz. The SDRAM controller runs at 128 MHz with a 64 MHz external clock. The CSC and memory controller RTL and clock constraints are unchanged from 67.

| Board | 67 | 68 | 68a | 68a vs 67 | Remaining on 68a |
|---|---:|---:|---:|---:|---:|
| Required ALMs | 32,271 | 33,736 | 31,883 | -388 | 10,027 |
| Occupied ALMs | 35,541 | 36,836 | 35,176 | -365 | 6,734 |
| Registers | 29,822 | 32,445 | 29,716 | -106 | — |
| M10K | 458 | 457 | 457 | -1 | 96 |
| DSP blocks | 62 | 63 | 62 | 0 | 50 |
| PLLs | 3 | 3 | 3 | 0 | 3 |
| Physical pins | 145 | 145 | 145 | 0 | — |
| Virtual pins | 0 | 0 | 0 | 0 | — |

Required ALMs include Quartus packing estimates. Occupied ALMs count physical sites touched. The two headroom figures describe the same device. Hierarchy totals include children and can change with placement.

| Fitted hierarchy in ALMs | 67 | 68 | 68a |
|---|---:|---:|---:|
| Guest machine | 24,551.1 | 26,022.7 | 24,123.2 |
| CSC with cache and lists | 966.4 | 968.3 | 978.5 |
| CPU including subunits | 3,251.5 | 4,782.9 | 2,897.5 |
| Stack or operand unit | 893.0 | 1,776.2 | 248.5 |
| ALU | 400.6 | 317.6 | 392.3 |
| MULT | — | 27.6 | 26.1 |
| CPU bus | 196.4 | 100.9 | 111.3 |
| Fetch | 449.4 | 402.7 | 408.2 |

On 67 the ALU included the multiplier. The CPU uses three DSP blocks in every fit. The 68a operand unit uses 67 fitted registers plus distributed memory, with no M10Ks. CPU usage falls from 35 M10Ks to 34. Board savings relative to 68 are 1,853 ALMs and 2,729 registers.

## TimeQuest

| Metric | 67 | 68 | 68a |
|---|---:|---:|---:|
| CPU and CSC Fmax, MHz | 24.12 | 33.33 | 34.65 |
| CPU and CSC setup, ns | −5.106 | +0.623 | +1.196 |
| CPU and CSC hold, ns | +0.070 | +0.116 | +0.069 |
| Board setup, ns | −5.106 | −0.042 | −0.123 |
| Board hold, ns | −0.216 | +0.080 | −0.072 |
| Failing setup endpoints | 502 | 2 | 2 |
| Failing hold endpoints | 1 | 0 | 20 |

Build 67 had 500 CPU setup failures. In 68 the CPU's tightest path changed to a nine-level control-store to dispatch-store path. Both remaining board failures were internal 128 MHz SDRAM routes from dq_in[8] to low_half[8] and reply[24], with zero intervening logic levels. Endpoint counts combine timing corners and count a destination once per check.

In 68a the tightest CPU path is still control store to dispatch store, with 10 logic levels and 12.497 ns data delay. The SDRAM violations disappeared. Both remaining groups are internal to their respective 64 MHz units.

| Unit | Check | Endpoints | Worst slack | Path |
|---|---|---:|---:|---|
| Audio synth | Setup | 2 | −0.123 ns | odd_wave RAM to fl[20] and fl[18], five levels. The other miss is −0.002 ns |
| PP sampler | Hold | 20 | −0.072 ns | sample_in[1] to replicated samples memory address registers, zero levels. The same 20 appear at three corners |

The 68a recovery, removal and minimum pulse width minima are +3.933, +0.305 and +0.781 ns. As on 67, TimeQuest lists zero unconstrained clocks, four unconstrained input ports and 50 unconstrained output ports. Results refer to constrained paths. No timing exceptions were added. Neither build 68 variant is suitable for deployment.

## Performance

[The matched simulations](cpu-performance-68.md) explain the earlier 1.20× speedup from 16 to 32 MHz. The shell replay retired nearly the same amount of work, but instruction delivery and explicit memory operations consumed more cycles. Automatic transfers added just 0.17 ms of elapsed time on that replay. Removing the old stack path primarily improves timing and gives software control of RAM accesses.

On the controlled 32,768-slot loop, builds 67, 68 and 68a each take 66,560 clocks with a warm instruction stream and 213,504 with extra cached reads. Build 66 takes 33,536 and 147,200 respectively. The next performance experiment should aim to accept another command sooner on a cache hit while preserving the registered device boundary, arbitration and redirect handling. No such change is included here.

## Verification and reproduction

1. Build the usual font and tools. Run sh fpga/test/compact/bus.sh and sh fpga/test/compact/slot_loop.sh. Both register implementations passed. The tests include 100,000 seeded randomized edges against a linear model, holds, faults, full-depth XCH and PUT, PICK overflow, invalid 32-bit indices, explicit save and restore, six expected data transfers, signed multiply and single-read RPOP. They also cover the CSC, DMA, audio and video. The older C differential tests cover the legacy CPU only.
2. The compact port inventory and structural isolation checks passed. The final staging script omits an unused legacy processor wrapper that was present but uninstantiated in the fitted projects. Lint and the regenerated [port inventory](../../fpga/mister/compact-ports.md) were checked again after that cleanup.
3. Follow the build 67 board recipe with a fresh template, fpga/mister/compact.py and quartus_sh --flow compile CONS32. The patch contains 68a. To reproduce 68, substitute the archived first-registers.sv for fpga/processor/compact/cons32_operand_file.sv before staging. Keep build 67's timing constraints.
4. Run check-board-pins.tcl, report-guest.tcl, report-violations.tcl, report-sdram.tcl, report-tram.tcl and report-isolation.tcl. Check the actual worst slack and violation counts even when these scripts finish successfully. The 145 physical pins and zero virtual pins were verified. Both fits passed the dedicated SDRAM I/O, TRAM and forbidden device path checks.
