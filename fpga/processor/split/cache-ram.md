<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CPU cache RAM interface

The [split CPU](integration.md) keeps the existing physical addresses,
one bus owner and 2 KiB per cache. The structural reference is
[UltraEmbedded RISC-V](../../../docs/provenance/sources.md#cpu-cache-reference).
The CPU owns both caches. No signal crosses the CSC interface differently.

## Instruction side

Like the reference, look up two ways in parallel from synchronous tag
and data memories. The physical tag includes ROM selection. Use 16 bits
at either RAM size with a zero extension for 16 MiB. Four validity bits
allow short CSC replies. The 20-bit record is replicated for the two
fetch reads and both lines of a store snoop. A fifth read uses the
registered refill address at the falling edge. One refill writes the
same entry to all copies on the rising edge. The cache owns replacement,
reset and invalidation. CPU stores and aligned DMA transfers remove only
the matching tag. A one-cycle snoop comparison masks the hit before the
next issue. Reset and unaligned DMA ranges discard all live entries.

The read replicas use synchronous rising-edge lookups with explicit
forwarding on an address collision. The head and successor are indexed
by page offsets before translation. Physical tags are checked separately
after translation, including a 48-bit instruction spanning pages.
A canceled or failed refill writes no storage. Faults remain precise.

## Data side

The four banks keep independently tagged words for the DMA probe.
The valid and dirty fields form a single eight-bit tag-state RAM word.
The falling-edge lookup selects all four lanes. At the rising edge the
selected lane or probe mask updates the row. Local stores and refills
target the sampled row, including replacement of an acknowledged victim
at the same index. A resettable first-use map suppresses stale RAM bits.
A dirty-row count gives the CSC an exact nonempty signal without reading
the entire table. An idle lookup needs no state write.

## Microcode response

Build 79 changes the internal [data path](../compact/cons32_data_path.sv).
Its public CPU and CSC ports are unchanged. The internal multiply input
is gone. The CPU receives response_valid and response_data[32] in
addition to the cache port for victims, page walks and coherent refills.

| Edge | Local hit | Read miss |
|---|---|---|
| Falling | Sample the physical cache row | Sample the physical cache row |
| Rising | Capture the load word or perform the local store and latch its acknowledgement | Request a CSC transfer when granted |
| Bus reply | No transfer | Capture the returned word on success |
| Next active rising | Consume the response | Consume the response |

A local store updates the cache exactly once on acceptance. A dirty
replacement waits for a successful victim write first. A read reply
supplies the same operand register on hits and misses. A fault suppresses
the response. The held microinstruction cannot repeat a lookup or issue
a second transaction. Reset clears pending validity. A host stall or a
DMA invalidation preserves an already captured word until retirement.
DMA probes and instruction refills keep their original service edges.

The native RET handler uses PASS_M A0 RPOP to write NPC. For this
flag-preserving transfer the registered word goes directly to the
fetch unit and the ALU M input is zero. Other legal uses of RPOP can
compute on the registered word, including multiply. Only retirement
advances RSP. A failed read leaves the stack pointer unchanged.

## Internal bank contract

The existing physical cache bank also serves the following two cases.
Each bank accepts clk and write (one bit each), lookup and dest (six
bits for instruction refill, seven for data state), data (20 or eight
bits respectively) and returns q with the data width. The lookup samples
on the falling edge and write commits on the rising edge. There are no
stalls, extra clocks or exception outputs. The owning cache handles reset.
See the [physical bank protocol](mmu.md#physical-cache-bank-interface)
and [generated ports](../../mister/compact-ports.md).
