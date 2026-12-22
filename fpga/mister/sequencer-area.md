<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Single-list sequencer area and pin audit

## Compact commands and clock waits

Quartus Lite 23.1std.1, 5CSEBA6U23I7, seed 1, 62.5 ns, standard fit.
The MiSTer default adds MOVE, SIGNAL, LOOP and JUMP to the earlier split COPY/END
engine. `-ClockWait` enables WAIT mode 0 and timed MOVE mode 5. Both use the
CPU's shared bus. The RAM and DSP counts include the CPU and its loader.

| SoC metric | CPU direct | Earlier COPY/END | Compact | With clock waits |
| --- | ---: | ---: | ---: | ---: |
| Placed ALMs | 4,574 | 5,141 | 5,162 | 5,426 |
| Increment over direct | 0 | 567 | 588 | 852 |
| ALMs needed | 4,316 | 4,870 | 4,885 | 5,133 |
| Registers | 2,087 | 2,338 | 2,397 | 2,436 |
| M10Ks / DSPs | 32 / 2 | 32 / 2 | 32 / 2 | 32 / 2 |
| Virtual bits / physical clock | 161 / 1 | 161 / 1 | 161 / 1 | 161 / 1 |
| Worst setup / hold slack, ns | +19.754 / +0.165 | +18.558 / +0.165 | +18.916 / +0.118 | +17.093 / +0.120 |

The four local commands added 21 placed ALMs to the whole SoC. The CPU-port hierarchy
including the dispatcher and DMA grew from 349.8 to 419.2 attributed placed ALMs.
Quartus can pack neighboring CPU logic differently between fits. Enabling clock waits
added another 264 placed ALMs to the SoC. Quartus attributed 606.3 to the timed CPU
port including 348.5 for dispatch, registers and the shared datapath, 45.2 for DMA,
and 212.6 for the remaining CPU-port logic.

Reproduce the three current fits in fresh directories from the repository root.

```sh
quartus_sh -t fpga/test/fit-single-soc.tcl build/compact-direct 0 0
quartus_sh -t fpga/test/fit-single-soc.tcl build/compact-ops-final 1 0
quartus_sh -t fpga/test/fit-single-soc.tcl build/compact-wait-final 1 1
```

[Command profile and edge comparisons](../../archive/adr/0043-copy-only-fpga.md#compact-command-extension)

## Split list dispatcher and word DMA

| Matched CPU SoC fits, 16 MHz | CPU direct | COPY before split | Split COPY |
| --- | ---: | ---: | ---: |
| Placed ALMs | 4,574 | 5,107 | 5,141 |
| ALMs needed | 4,316 | 4,857 | 4,870 |
| Registers | 2,087 | 2,335 | 2,338 |
| M10Ks / DSPs | 32 / 2 | 32 / 2 | 32 / 2 |
| Virtual bits / physical clock | 161 / 1 | 161 / 1 | 161 / 1 |
| Worst internal setup / hold slack, ns | +19.754 / +0.165 | +20.674 / +0.146 | +18.558 / +0.165 |

Adding the composed COPY path costs 567 placed ALMs at the SoC boundary. The split itself
costs 34 placed ALMs there, including whole-CPU placement changes. The fitted hierarchy
attributes 48.9 placed ALMs to the DMA, 141.8 to the dispatcher, MMIO and shared datapath,
and 159.1 to the CPU-port logic. Together these occupy 349.8 attributed ALMs.
The separate 35 ns arbiter-and-sequencer fit grew from 358 to 367 placed ALMs and from
248 to 251 registers. Both C edge traces and the SDRAM refresh checks passed after the split.

## CPU SoC before splitting dispatch and DMA

Quartus Lite 23.1std.1, Cyclone V 5CSEBA6U23I7, seed 1, standard fit, 62.5 ns clock.
Both builds include the CPU, its accepted microcode download path and the same downstream
port. The baseline connects the CPU bus directly. The COPY build includes the MMIO slave,
arbiter, data selection and DMA-write coherence.

| Fitter metric | CPU direct | CPU with COPY | Difference |
| --- | ---: | ---: | ---: |
| ALMs used in final placement | 4,574 | 5,107 | +533 |
| ALMs needed | 4,316 | 4,857 | +541 |
| Registers | 2,087 | 2,335 | +248 |
| M10Ks / DSPs | 32 / 2 | 32 / 2 | 0 / 0 |
| Virtual pins / physical clock pins | 161 / 1 | 161 / 1 | 0 / 0 |
| Worst internal setup / hold slack (ns) | +19.754 / +0.165 | +20.674 / +0.146 | +0.920 / −0.019 |
| Worst reported internal Fmax | 23.39 MHz | 23.91 MHz | +0.52 MHz |

In the COPY fit, the hierarchy report attributes 188.7 placed ALMs to the executor and
155.0 to the private CPU-port logic, 343.8 together after fractional attribution.
The whole-design difference includes CPU coherence logic and changes in packing and placement.
Each fit charges 81 placed ALMs to virtual I/O. The [SoC port contract](../../archive/adr/0043-copy-only-fpga.md#cons32_single_soc)
accounts for all 162 interface bits.

This earlier checkpoint used the COPY/END dispatcher before the command extension.

## COPY write data and MMIO readback

The COPY executor drives the held word directly into the shared memory write-data selector.
MMIO readback goes to the CPU reply selector. The command list, descriptor fetches, register
map and bus arbitration are identical in these two standalone fits.

| Same wrapper, device, seed and 35 ns clock | Shared output mux | Direct COPY write |
| --- | ---: | ---: |
| Placed ALMs | 373 | 358 |
| ALMs needed | 473 | 462 |
| Executor input / output bits | 44 / 69 | 44 / 101 |
| Wrapper input / output bits | 111 / 111 | 111 / 111 |
| Wrapper virtual / physical pins | 221 / 1 | 221 / 1 |
| Registers / M10Ks / DSPs | 248 / 0 / 0 | 248 / 0 / 0 |
| Worst internal setup / hold slack, ns | +23.617 / +0.168 | +23.429 / +0.116 |

Quartus Lite 23.1std.1 placed 15 fewer ALMs. The executor's additional 32 internal output
bits connect its existing data register to the write-data selector. The CPU still programs
the device on the shared bus. The C regressions matched 4,724 COPY edges and 27 MMIO
transactions. [Port and timing contract](../../archive/adr/0043-copy-only-fpga.md#rtl-interfaces).

## Earlier COPY-only checkpoint

| Same standalone Cyclone V fit | Previous multi-command design | COPY only |
| --- | ---: | ---: |
| Executor input / output bits | 288 / 145 | 44 / 69 |
| Wrapper virtual / physical pins | 442 / 1 | 221 / 1 |
| ALMs placed / needed | 1,543 / 1,742 | 373 / 473 |
| Dedicated registers | 572 | 248 |
| M10Ks / DSPs | 0 / 4 | 0 / 0 |
| Worst internal setup / hold slack, ns | +9.497 / +0.118 | +23.617 / +0.168 |

The CPU wrapper includes both sides of the shared bus and routes the selected reply.
The executor has one 32-bit input data path, one 32-bit output data path, and one 32-bit
DMA address. Quartus attributed 277.2 placed ALMs to the executor, including its MMIO
registers. Total placement used 373 ALMs, 1,170 fewer than the multi-command implementation.
Both fits used Quartus Lite 23.1std.1, 5CSEBA6U23I7, seed 1 and a 35 ns clock.

The COPY trace matched C on 4,724 requester edges across 11 cases. Six refresh commands
overlapped reads and 34 overlapped writes at 16 MHz guest / 128 MHz SDRAM. The shared-bus
runner checked 27 C MMIO transactions, free-slot arbitration, stretched transfers, and
rejection of unsupported opcodes. [COPY-only profile](../../archive/adr/0043-copy-only-fpga.md).

## Earlier multi-command channel on the shared MMIO bus

CPU reads and writes use the existing 32-bit address and data paths. The executor owns the
channel bank at `F005E100–F005E150`. Writes to CONTROL, EVENT_ACK and PCM_TAIL take effect
on the accepting edge. The CPU receives the selected register on its return bus and the RAM
command stays idle during a channel access. Timing inputs and endpoint handshakes still feed
WAIT, timed writes, stream service and publication while the CPU can be using the bus.

| Same top, device, seed and 35 ns clock | External configuration baseline | Shared MMIO |
| --- | ---: | ---: |
| Executor module input / output bits | 429 / 286 | 288 / 145 |
| CPU port wrapper input / output bits, including clock | 502 / 322 | 292 / 151 |
| Quartus virtual / physical pins | 823 / 1 | 442 / 1 |
| ALMs placed / needed | 1,213 / 1,587 | 1,543 / 1,742 |
| Registers | 443 | 572 |
| M10Ks / DSPs | 0 / 4 | 0 / 4 |
| Worst internal setup / hold slack, ns | +9.387 / +0.117 | +9.497 / +0.118 |

The earlier fit received stable configuration through input ports. The new fit includes a
writable register bank, generation counter, access response and readback mux. Quartus
attributes 283.8 placed ALMs to the MMIO bank including 20 ALMs for 512 bits of distributed
memory. That memory holds configuration bits read only by software. Working address, count
and permission bits reside in the registers the FSM uses. The fitted bus latch takes 49.5
ALMs and carries a two-bit saturating age. Software admits ranges and aligned COPY descriptors.
This checkpoint implements the one-list channel bank. Global registers and system-job launch
remain with the existing machine implementation.

The command runner checks 45 CPU-bus register transactions from the C oracle, 7,727
execution edges over 26 programs, event notification and register readback. The SDRAM
runner checks 4,724 edges over 11 cases, including six refresh overlaps on reads and
31 on writes in that earlier fit.

## Earlier fit with external configuration

The standalone fit uses `cons32_single_cpu_port`, which contains the single-list executor
and its CPU-owned bus latch. Quartus Lite 23.1std.1 build 993 fitted the COPY-enabled design
on 5CSEBA6U23I7 with seed 1 and a 35 ns clock. In that baseline, 823 virtual bits exposed the block for
measurement. The clock is its only physical pin.

The [CPU package](../processor/cons32_processor.sv) has 13 input bits, eight output bits and
64 bidirectional bits, totaling 85. The current [MiSTer machine](cons32_machine.sv) uses the
four-channel list engine. Its `sys_top` fit uses 145 board pins and zero virtual pins.
The post-fit board check verifies every fitted design pin name and location against the two
board constraint files from the pinned MiSTer template and checks the virtual-pin count.

## Placed ALMs

| Exclusive hierarchy in the COPY-enabled fit | Placed ALMs | Registers | Main hardware |
| --- | ---: | ---: | --- |
| Controller outside its children | 515.8 | 168 | Issue address, operand/fault data mux, flow control, events and progress |
| Instruction pair decoder | 64.5 | 34 | Header, argument, permission and second-word checks |
| WAIT outside reservation spacing | 141.6 | 34 | Current and previous deadlines, wake, eligible and expired conditions |
| Reservation spacing | 176.0 | 0 | Same-unit and mixed clock/sample comparisons, four DSPs |
| STREAM ring | 123.7 | 65 | Head, tail, occupancy, priority and end conditions |
| Shared descriptor reader | 87.4 | 76 | Bases, word count, direction and STREAM range/length checks |
| CPU bus latch | 84.8 | 66 | Saved address, elapsed wait count, arbitration and CPU/list bus muxes |
| CPU port wrapper outside children | 17.8 | 0 | Qualified 32-bit fault-address output |
| **Whole design, fitter total** | **1,213** | **443** | **Zero M10Ks, four DSPs** |

The displayed exclusive entries sum to 1,211.6. Quartus reports fractional entity allocations
and a separate whole-design placement total. About 1.4 ALMs remain between the two measures.
Of the 1,213 physical ALMs, 992 hold LUT logic only, 144 hold logic and registers, and 77 hold
registers only. Quartus computes 1,587 ALMs needed as 1,213 placed minus 70 potentially
recoverable by denser packing plus 32 unavailable due to LAB input limits plus 412 unavailable
due to virtual I/O. The 412 belongs to the capacity estimate and must not be subtracted from 1,213.

### Inside the controller

Tracing each post-fit combinational cell in the controller and pair decoder forward to the
first register, hard block or observable output gives these disjoint counts. Each cell reaching
two or more destination groups appears once in the shared row. These are fitted combinational
cells, which can share ALMs.

| Destination group | Cells |
| --- | ---: |
| Several destination groups | 391 |
| Bus issue address | 142 |
| State and bus service | 101 |
| Operand or fault writeback | 100 |
| Sticky events | 51 |
| Instruction, validity and wait operands | 36 |
| PC, LOOP and COPY progress | 34 |
| Stream outputs | 18 |
| Frame publication outputs only | 7 |
| **Total** | **880** |

Examples from the same netlist show what the muxes actually do. The issue path has 45 cells
named for base selection, 49 for offset selection and 22 in the address addition feeding the
bus latch. The held-word input has 65 cells named for its next value. The frame deadline
subtraction alone spans 33 cells driven by the operand and frame counter. Those cells also
feed error or control logic, so the seven publication-only cells do not measure all of PUBLISH.
Of the 391 shared cells, 39 feed PC/progress, writeback, events and state/service together,
and 33 feed writeback, events and state/service together. These examples overlap the table.

Of the bus latch's 66 registers, 32 store the granted address, 32 count waiting edges and two
store owner/write flags. The three 32-bit output muxes select address, data and wait count.
The fitted design has 32 bus-latch logic cells named for each of those outputs.

## The 823 virtual signal bits

| Function at the standalone port | Inputs | Outputs |
| --- | ---: | ---: |
| CPU, shared memory bus and arbitration | 139 | 106 |
| Stable admitted configuration | 120 | 0 |
| Guest status, commands, event acknowledgement and tail/finish admission | 60 | 178 |
| Guest clocks, samples and sound phase/tick | 83 | 0 |
| Video, publication and queue status | 73 | 34 |
| Audio FIFO handshakes and occupancy | 24 | 4 |
| Reset and advance | 2 | 0 |
| **Total excluding the physical clock** | **501** | **322** |

All 501 fitted virtual input cells have fanout and all 322 virtual output cells have a driver.
That establishes connectivity at this test boundary. Guest reads of STATE/ERROR, EVENTS, PC,
PROGRESS, ERROR_ADDRESS, PCM_HEAD, PCM_TAIL and PCM_CAPACITY account for 176 parallel output bits.
The other two bits in that group accept or refuse TAIL and FINISH. The four-channel implementation
already selects one register onto the shared 32-bit read bus. [v12 MMIO map](../../spec/devices/mmio-v12.md)

The four aligned configuration addresses each use 22 word-address bits for a 24-bit, 16 MiB
guest byte address space. The count and authority fields make the configuration total 120.
The eight voice bits are an MMIO permission mask. The single physical clock drives registers;
the two 32-bit time values are the live counters against which a list compares its deadline.
Putting the observer beside those counters keeps a wait independent of available RAM slots.

## Diagnostic fits

Each row changes one thing relative to the COPY-enabled baseline. All use the same device,
clock and seed. Differences include repacking.

| Standalone diagnostic | Virtual bits | ALMs placed | ALMs needed | Registers | DSPs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original measurement boundary | 823 | 1,213 | 1,587 | 443 | 4 |
| One MMIO status read bus, retain state and an event-pending bit | 684 | 1,262 | 1,580 | 443 | 4 |
| Two-bit saturating bus age at both sides of the latch | 763 | 1,194 | 1,528 | 413 | 4 |
| Omit mixed-unit reservation overlap checks only | 823 | 1,134 | 1,523 | 443 | 0 |
| Omit fault-address capture and reporting only | 823 | 1,142 | 1,516 | 443 | 4 |
| Put all the original signals behind serial stimulus/capture registers | 0 | 1,341 | 1,229 | 1,324 | 4 |

The MMIO diagnostic selects eight words with the existing CPU address, while retaining live
state and event notification for control. It removes 139 output bits and 70 ALMs of virtual
I/O allowance, and adds 49 placed ALMs including the read mux and repacking. The admitted
configuration is external in both fits. A complete integrated MMIO design also owns the
configuration registers. This diagnostic does not measure the cost of admitting jobs.

The age diagnostic preserves the three values the [SDRAM controller](cons32_machine.sv)
consumes (0, 1, 2 or more). It removes 60 interface bits, 30 registers and 19 placed ALMs.
It requires the CPU-side count to arrive saturated. The full reference bus trace can still
record exact wait lengths in simulation. The diagnostic passed the 7,727-edge command suite
and the timed/critical service test, including a three-wait write.

The mixed-unit comparison contributes 79 incremental placed ALMs and all four DSPs in its
diagnostic, and fault-address handling contributes 71 incremental placed ALMs in its separate
fit. Both features have specified behavior. These measurements change that behavior and
cannot be added to predict a production saving.

The four-pin serial fixture gives independent access to every original port bit. The fitter
attributes 1,019.7 placed ALMs to the internal CPU port and 320.8 to the fixture itself.
Optimization and packing cross the fixture boundary. Only integration with the real consumers
can establish the one-list cost in the complete MiSTer image.
