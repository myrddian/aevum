<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0067. Overlap PP64 sampling and reuse the compact memory interfaces

Experimental extension of [0064](0064-four-lane-pp-compute.md).

The reference already allows many tagged replies but holds the sampler until the final
address sum. Let normalisation release the coordinate unit to the next group. Keep the
old slot, binding, format and stride with the row product and final address. Freeze a
pending offer until accepted. Keep slow modulus and full precision seed arithmetic.
A register coordinate read can share the instruction selection clock when R is empty.
Record safe future texture positions during configuration and stop before control flow.

All PP, TRAM and board port deltas are zero bits. The sampler continues to own its
registered request on the rising graphics edge. Reset drops reservations and pending
offers. An accepted request returns in order through the existing tag queue.
Use verification hierarchy for measurements. Require a complete new fit before
recommending deployment. See the [experiment log](../research/machine-review/pp-evolution.md).

## Scope and decisions

The PP changes leave each baseline's clocks, memory map, SDRAM, DDR3,
display, Copper and four lanes unchanged. The original experiments used
the 16 MHz board CPU. The merged target follows [ADR 0066](0066-compact-csc.md)
and [build 71b](../../fpga/mister/compact-71b.md) with the 32 MHz CPU and
CSC, 64 MHz graphics and 128 MHz memory. The emulator remains at 16 MHz.
The [data paths](../research/machine-review/pp-evolution-diagrams.md)
show what changes. Keep the existing two sample slots per context. Only issue
a second sample when the current slot is reserved or the current instruction
has no sample. During configuration, compare the previous FETCH and ALU
destinations with both full REG selectors. Neither compare nor OUT writes
a coordinate. Since there is at most one arithmetic instruction in flight
per group, a comparison with that pair suffices for PC+1. PC+2 accepts
only independent coordinates across an empty texture position. Never
speculate across a control pair. Resolve all back edges at retirement.
This leaves the long producer chains and the shared operand ports as limits.

Keep the two-way directory and direct set selection for now. The folded
experiment changes neither the tag width nor the data capacity. It wins
on aligned Chrome, costs two extra refills on the shipped title and
slightly slows the staggered Chrome shader. For
equal-sized arrays, vary the starting set before buying extra RAM.
A second miss queue would also need ordered exceptions and handling
of a scratch claim, write snoop or reset while a hit passes a miss.
Existing requests already merge matching lanes and accept one queued lookup.

Use unused TEX map bits for signed and wide inputs, gated by capability
bit 4. The byte view preserves the existing address and coherence checks.
The eight slices can service at most eight distinct byte reads in a clock
and conflicts can require more cycles. A full four-lane word request needs
sixteen bytes. Route typed programs through the general sampler, reusing
the existing byte request, error and response paths. Only publish the
assembled register after all responses. This saves code space but costs
cycles on the measured kernels. Keep byte assembly available.

Retain the 32-bit band writer. The short kernel is ALU limited for byte
and halfword exports. At 32 bits the single port sets the sustained
limit even when ready is asserted continuously. An extra queue cannot
raise that limit. A wider port would require changing the band banks,
blitter and masked writes. Direct export also has to preserve ENDB and
ordered partial writes. Neither change has a complete fit.

Use two independent COPY operand flags for post-direction source and
destination stepping. Existing COPY lists specify zero. Expose the feature
with bit 3 of the compact capability register. Wait for FIFO credit in the
guarded software owner. The two list engines retain their ordinary MMIO
handshake and cannot hold an empty FIFO indefinitely by design of this
driver. Release, timeout and cancellation keep using their existing paths.

Route the existing F005C370–F005C38C PP register block through the
compact CSC. The 71b decoder stopped at F005C36C, so a test driving
the graphics endpoint directly could pass even though the CPU and
list engines could not reach the job registers. Retain full address
checks, the neighbouring hole and the normal service handshake.
This change does not alter CSC arbitration or RAM scheduling.

Keep palette and table lifetimes with CoreResource and CoreView. These
already provide allocation, subviews, upload, pinning and loss handling.
Switch VTAB when a binding changes and stage VPAL with the frame. No
additional palette API or second owner is needed. For the same reason
keep one standalone compute token per working bank. Record producer and
consumer dispatches together when they can share one completion. The
existing range checks reject a managed feedback alias and each numerical
pass retains its FENCE. Concurrent allocation of this bank to a second
submitter would break descriptor pinning and guarded download ownership.

Track the highest sampled slot plus one when validating each CORE
program. Use this bound to shorten draw checks and command generation.
Keep the three scene overrides reserved even when unused. Check every
old bound slot during feedback alias removal. This preserves the CP's
view of the complete input set and avoids redundant scans per sprite.

Use unmodified integer instructions for the SDK's packed wrap operations.
An isolated hardware experiment explores other families. It allocates no
guest opcode. See the [packed semantics](../research/machine-review/pp-evolution.md#packed-integers).
Keep Q1.15 arithmetic separate from table-defined I4 and custom four-bit
codebooks. Table entries remain bytes. Wider values can already be loaded
from a managed surface. The cost of more simultaneous REMAP ports and
wider results is unqualified.
