<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Protected profile v1 of the reference model

The C reference model implements the protected profile of the split native CPU, the
[split CPU MMU](../../fpga/processor/split/mmu.md) with the resumable exits of
[ADR 0069](../../archive/adr/0069-resumable-protected-entry.md). It runs the `stack-v6-mmu`
handlers and the guests of `fpga/test/compact/test.sh --mmu`, which `make test-mmu-model`
runs on the emulator. The RTL (`cons32_mmu.sv`, `cons32_fetch.sv`, `cons32_cpu.sv`) is the
reference. This page states what the model reproduces and where it differs.

## Configuration

`cons32_cpu_configure_mmu(state, ram_bytes)` of [ABI v23](../abi/c-odin-v23.md) selects the
profile for a machine with `ram_bytes` of RAM, a size the RAM-size rules accept. The frame limit
is `ram_bytes / 4096`. Zero removes the profile unless the loaded control store needs it.
`cons32_cpu_init` removes it. Reset and program loads keep it and reset the MMU state.

Without the profile nothing changes: the decoder rejects context selectors 24–29, no address is
translated and the snapshot words are zero. The standard stack-v6 path is bit for bit the same.

With the profile the decoder accepts what `cons32_word_valid` accepts with MMU=1: CTX reads of
24–29 and CTX writes of 24 (ROOT), 25 (ENTER) and 29 (CTRL).

## Privilege and context

Reset enters supervisor mode with ROOT, CTRL, the trap record and both TLBs zero. In supervisor
mode CTX reads give ROOT (24), STATUS (25), VA (26), PC (27), NEXT (28) and `{ENABLE}` (29).
CTX writes are ignored in user mode.

- A ROOT write sets ROOT, cancels a walk and invalidates both TLBs.
- A CTRL write sets ENABLE from bit 0. Bit 1 (FLUSH) or a clear bit 0 invalidates both TLBs.
- ENTER with ENABLE set flushes fetch, cancels a walk, sets NPC to the value, sets native mode
  and enters user mode. With ENABLE clear the word stops the machine with Micro_Trap.

Translations survive ENTER and every user exit. Only reset, ROOT, FLUSH and a CTRL write
that clears ENABLE invalidate them.

## Translation

A supervisor address is physical. A supervisor fetch outside main RAM and ROM appends a
poisoned queue word without a bus read and faults like a bus error at dispatch
(`cons32_fetch.sv executable`).

A user lookup returns, in this order:

1. ABSENT (2) for VA page 0.
2. RANGE (4) when ROOT has offset bits or lies beyond RAM.
3. MISS (1) when the slot `VA[15:12]` of the TLB is invalid or holds another tag `VA[31:16]`.
4. The cached status of a failed walk.
5. DENIED (3) for a data write to an entry without W.
6. OK with the physical address `frame << 12 | VA[11:0]`.

Code and data each have 16 direct-mapped entries. Data lookups use the data TLB, fetches the
code TLB.

## Walker

A user miss starts a walk when the walker is idle. The directory word is read at
`ROOT[31:12] << 12 | VA[31:22] << 2`, the leaf word at `dir[31:12] << 12 | VA[21:12] << 2`.
Each read is one full-word `BUS_WALK` read on the CPU bus, latched only when the bus is free
after the microword's own access. The result of a word, in order:

1. BUS (5) for a bus error.
2. ABSENT for bit 0 clear.
3. RANGE for a frame at or beyond the limit.
4. DENIED for a directory word with bits 11–1, or a leaf word with bits 11–4, without U, with
   W and X, or without X for a code walk.

A directory success continues to the leaf. Any other result fills the requesting TLB slot with
the tag and status. Only a success keeps the frame and W.

User exits, ENTER, ROOT and invalidating CTRL writes cancel a walk. A fetch redirect cancels a
code walk. A cancelled read latched on the bus is dropped.

## User exits

Every exit leaves user mode, latches STATUS, VA, PC and NEXT, clears IE, cancels the walk and
flushes fetch. STATUS is `0x80 | fetch << 4 | write << 3 | reason`.

| Event | Vector | VA | PC | NEXT | Reason |
| --- | --- | --- | --- | --- | --- |
| Memory_Error of the microword's access | 7 | data VA | IR address | NPC | lookup status, or 5 for a bus error |
| Interrupt at dispatch | 7 | NPC | NPC | NPC | 7, fetch |
| Odd or rejected head, rejected long tail | 7 | head or tail word | NPC | NPC | poison status, 5 for a bus error, fetch |
| Bad slot, missing dispatch entry | 7 | NPC | NPC | NPC | 6 for a restricted opcode, else 3, fetch |
| Restricted opcode | 7 | NPC | NPC | NPC | 6, fetch |
| Stack vector of the microword | 1 or 2 | IR address | IR address | NPC | 6 |
| FAULT_VECTOR written with bit 0 clear | none | IR address | IR address | NPC | 6 |

The restricted opcodes are 0, 0x35–0x3A, 0x3C, 0x3D, 0x45 and 0x51. A data exit also sets
FAULT_ADDRESS to the VA and FAULT_PC to the IR address. A fetch exit sets them to the fault VA
and NPC. The write bit marks STORE, STOREB and RPUSH and is never set for a fetch exit.

User fetch reads the next page only when the head instruction is long and needs it, as the RTL's
`need_tail`. A user write snoops the fetch queue by physical address.

## Snapshot

CPU block v10 of [format v22](../snapshots/format-v22.md) holds the profile in its last 64 words.
The host-only `MMU_WALK_READS` count is not saved.

## Differences from the RTL

The guests pass with the same results and trap records. The retain guest's page-table reads per
user residency match the RTL's: 6, 0, 4, 4, 4. Three kinds of difference remain.

**Timing.** The model is the sequential microcoded CPU, not the split pipeline. Clock counts
differ: the null system call takes 224 clocks per call once warm, 213 of them in supervisor mode,
against the RTL's 209 and 200. A translation fault is found when the microword's access would
latch, not one stage earlier.

**Walk scheduling.** The model never makes the speculative walks of the RTL's branch predictor.
A cancelled read already on the bus is dropped where the RTL drains it. A walk that the model
starts for a fetch when the bus is free may come one edge later than the RTL's. These change no
TLB content seen by a guest, so the read counts agree for the RTL suite.

**Range check.** The RTL tests `frame >> (RAM_BITS - 12)`. The model compares with the frame
limit, which is the same for 16 and 32 MiB and also covers RAM sizes that are not powers of two.
