<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0066. Split CPU execution from physical bus service

## Decision

Use a 32 MHz CPU and a 32 MHz CSC on the same PLL output. This supersedes
the 16 MHz frequency and edge ratios in [0055](0055-compact-board-clocks.md)
for the compact build. Keep its PLL clock ownership. One rising guest edge
spans four controller clocks and two SDRAM pin clocks. Graphics and synthesis
remain at 64 MHz. The reference emulator retains its 16 MHz guest clock.

The [CSC contract](../../fpga/mister/csc-io.md) gives CPU requests a
registered reply. The CSC owns physical decode, the shared RAM cache,
two list engines and the four peripheral slots. A list uses the same address
map and cannot drive a device directly. CPU execution never consumes a live
device reply. The [isolation check](../../fpga/mister/report-isolation.tcl)
applies even to paths with positive slack.

Use the [v7 private operand file](../../spec/isa/native-v7.md) with explicit
save and restore. Implicit eviction could generate memory traffic in the
middle of a register operation. The [ABI](../../spec/abi/c-calling-v7.md)
makes the compiler responsible for saving live values. The kernel must
handle a full operand file on interrupt entry. Rebuild software together.
Keep the original CPU and its v6 reference tests separate.

## Consequences

[Build 67](../../fpga/mister/compact-67.md) separated execution and I/O.
[Build 70](../../fpga/mister/compact-70.md) still spent six guest clocks per
word on the two bus handoffs in a copy. [Build 71b](../../fpga/mister/compact-71b.md)
starts RAM service on the acceptance edge and overlaps adjacent reads using
a four-word buffer inside the memory controller. The hit continuation
decision is registered. A store, MMIO side effect or list operation cannot
be launched speculatively.

Check effective throughput and contention along with clock frequency.
Variable service times prevent a fixed grant interval in guest clocks.
The next [MMU](../research/compact-mmu-software.md) must check user accesses
before issue while keeping the CSC cache and list addresses physical.
The current system still uses one privileged flat address space.
