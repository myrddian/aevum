<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 main SDRAM

The controller targets the MiSTer XS-DS 128 MiB module with two Alliance
AS4C32M16SB x16 chips, using the slower -7 timing grade. The controller runs
at 128 MHz and the CPU at 16 MHz. The default guest RAM window is 16 MiB.
[MiSTer hardware](https://github.com/MiSTer-devel/Hardware_MiSTer#sd-sdram-daughter-board)
· [Alliance timing, table 16](https://www.alliancememory.com/wp-content/uploads/AllianceMemory_512M_SDRAM_Bdie_AS4C32M16SB-7TXN-6TIN-7BIN__Rev1.4_June2024NK.pdf#page=22)

The [compact board](../mister/README.md#compact-v2) stages
[`compact/cons32_sdram.sv`](compact/cons32_sdram.sv) in place of the original
controller. It shares the chip mapping and decoder. Its [registered interface](../../archive/adr/0051-compact-sdram.md)
has variable waits, a [64 MHz pin clock](../../archive/adr/0052-sdram-capture.md)
and [two explicit column commands per word](../../archive/adr/0057-sdram-columns.md).
The original controller uses 128 MHz at the pins. See
[`memory.sh`](../test/compact/memory.sh) for the transaction comparison.
The fixed wait schedule and standalone measurements below describe the
original controller.

## Module wiring and timing

Byte address bits 26–14 select the row, 13–12 select the bank, bit 11 selects the
chip and bits 10–1 select the halfword column. This interleaves chips every 2 KiB
and reaches all 128 MiB when `RAM_BITS=27`. The XS-DS inverts the connector
chip-select for its second chip, ties CKE high and takes the two DQM signals from
A11 and A12. Each chip receives its own precharge, two initial refreshes and
mode-register write for a sequential two-halfword burst at CAS latency 3.
[MiSTer XS-DS board design](https://github.com/MiSTer-devel/Hardware_MiSTer/tree/master/Addons/SDRAM_xsds)

A valid guest RAM request has one wait edge followed by READY. The CPU presents
its request after a rising edge. The controller can open the row three memory
clocks before the next guest rising edge. Read and write column commands follow
ACT by three clocks. A write samples its data and enables on READY. A canceled
write masks both halfwords, and a committed write finishes across a warm reset.
For the latest read, the high halfword passes from DQ to the guest and is also
latched on the response edge for a held request.
[CONS-32 memory bus](../../spec/bus/memory-v1.md)

An ACT or refresh reserves nine memory clocks (70.3125 ns). Eight clocks would
give 62.5 ns, below the chip's 63 ns row-cycle and refresh-recovery minima.
The controller alternates refreshes between chips. After 54 guest edges it
looks for a free refresh opportunity two or three memory clocks before a guest
edge. A pending read or completing write gets priority. Cold clearing uses the
same burst engine and refreshes both chips throughout.

## Connecting the CPU

Supply a stable 128 MHz clock at `clk_mem`, hold `power_reset` during PLL
startup and release it synchronously. A cold start waits 200 µs before chip
initialization, then clears the configured guest window. Hold the CPU in reset
until `initialized` goes high. Use `cpu_reset` for a warm reset to preserve RAM.

Drive the processor from the generated `cpu_clk`. Route main-RAM requests to
this port and ROM, MMIO and graphics to their own responders. Present the
address, command, byte enables and host hold from the guest clock domain. They must settle
by the falling CPU edge for the upcoming transfer and remain stable through
the sampling edge. Keep write data and byte lanes valid through READY.
Connect `ready`, `error` and read data back to the CPU. This controller serves
one guest bus master.

## Reproducing the checks

```sh
sh fpga/test/sdram-test.sh
sh fpga/test/sdram-test.sh full
sh fpga/test/sdram-test.sh capacity
quartus_sh -t fpga/test/fit-sdram.tcl /path/to/new-build /path/to/Template_MiSTer
```

The four-state Icarus test uses a 32 KiB guest window on two reduced chip arrays.
The full Verilator test uses the production 16 MiB guest window and two 64 MiB
chip arrays. The capacity test expands the guest window to 128 MiB to exercise the
highest row address. Each test checks every cold-clear address and both write beats. The C memory oracle checks
masked writes, mixed directions, repeated same-bank accesses, upper address bits
and error replies. The chip models check each chip's refresh deadline, command
spacing and byte masks, with 5.4 ns clock-to-data delay. The CPU test loads the
same store/load microprogram in RTL and C at twelve refresh offsets and checks
every bus response, processor phase and halt edge.

The standalone Quartus fit uses a DE10-Nano 5CSEBA6U23I7, 36 physical XS-DS
signals, one clock input and 109 virtual interface pins. It constrains the
memory and divided guest clocks. Quartus Prime Lite 23.1std.1 build 993 reports
193 ALMs, 138 registers, zero M10Ks and zero DSPs. Across all reported corners
the worst internal setup slack is +1.618 ns and hold slack is +0.154 ns. The
production 16 MiB cold clear took 301.387 ms in simulation. During C bus traffic
refresh overlapped 720 read and 262 write presentations. The longest measured
per-chip refresh gap was 903 memory clocks (7.055 µs).

The integrated MiSTer build constrains the board-level PLL, forwarded clock and external I/O delays. [Build and external timing analysis](../mister/README.md)
[MiSTer pin assignments](https://github.com/MiSTer-devel/Template_MiSTer/blob/d6324f239f43d3b357ddcd82326e10533e32af6e/sys/sys.tcl)
