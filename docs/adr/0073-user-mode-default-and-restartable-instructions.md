<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0073. Run programs in user mode and make every user instruction restartable

Status: proposed. Extends [0069](0069-resumable-protected-entry.md).

## Acceptance proposal

The three prerequisites below have been exercised with the protected default.
The MMU model and compact RTL suites pass with 16 and 32 MiB of RAM, including
the protected kernel. The protected GUI, graphics, audio and input run through
the driver services. Pair storage and its cursor belong to the process.
[Kernel v19](../../spec/abi/kernel-v19.md) specifies the launch boundary and
shared address space of threads with private stacks. The supervisor fixture
is reserved for checks that deliberately require physical or interrupt access.

## Context

[ADR 0069](0069-resumable-protected-entry.md) made user exits resumable and added RESUME and
SYSCALL. It allowed a retry at PC only for single-access instructions and terminated a task
on any other fault. The [native v6 specification](../../spec/isa/native-v6.md) and
[kernel ABI v16](../../spec/abi/kernel-v16.md) say the same: no fault is repaired, and no
multiword instruction is retried.

Two things follow that the owner does not accept for a machine with an MMU:

- The kernel cannot page. Lazy allocation, stack growth and copy-on-write all need a fault
  that the kernel repairs and resumes. Any of them can fault inside a block move or SAVE.
- Programs launched from the shell still run in supervisor mode. `start_program` in
  `kernel/load.c` makes privileged physical tasks. Only the protected test kernel calls
  `protected_run`, and the protected code is not linked into the default kernel.

### What a fault leaves behind today

A failed bus word commits nothing, including its pop or push. Earlier accesses of the same
instruction stay done. The fault entry saves PC (the instruction address), NPC, the stacks,
the bounds and the live operands. It does not save microcode scratch registers, which hold
loop progress. The instructions that do more than one guest access in user mode are:

| Instructions | Accesses | Effect of a retry at PC today |
|---|---|---|
| CONS 12 | Two stores in one aligned pair | Safe: both words share a page, so the second cannot fault after the first succeeded |
| STOREH 1D | Two byte stores in one halfword | Safe for the same reason |
| ENTER, LEAVE, CALL, CALLI, RET | One access, with the stack pointer change in the same microword or after it | Safe |
| SAVE 3B | Up to 64 stores, then a count store, 260 bytes, at most two pages | Unsafe: each store pops its operand, so a fault after k stores loses k operands |
| RESTORE 50 | A count load, then up to 64 loads | Unsafe: a result word is popped into a scratch register before the loads, and the fault entry overwrites it |
| MOVEW, MOVEB (3E, 3F) | Up to 32 load and store pairs per chunk | Replays the chunk. Wrong when the ranges overlap by less than one chunk |
| FILLW, FILLB, OUTW (40–42) | Up to 32 stores per chunk | Replays the chunk. Harmless for RAM |
| MOVER, FILLR, MOVEK (46–48) | Descriptor loads, a chunk of transfers, then progress stores into the descriptor | Replays the chunk, which is safe because overlap is refused. A descriptor that straddles a page can be left half updated |

Block operations already end each chunk by writing their residual operands or descriptor
progress and redispatching at the instruction address. A chunk boundary is therefore an
architectural restart point. The only gap is a fault inside a chunk.

## Decision

### Every user-mode instruction is restartable

After any fault in user mode, the frame and memory must be such that the kernel can repair
the cause and RESUME at PC, and the program then reaches exactly the state of an
uninterrupted run. Progress lives only in architectural state: stack operands, the
descriptor in memory, and memory already written that a retry writes again with the same
value. All changes are in microcode and match in the emulator and the C reference model.
The RTL does not change.

1. **SAVE: write the count first.** Store the count word at the lowest address before the
   payload. The payload then starts at the highest address. These two stores touch both
   pages the frame can span, and neither pops. If either faults, nothing has changed. Once
   both succeed, no later store can fault. This adds no access.
2. **RESTORE: probe the top before the pop.** After the count load, load the highest payload
   word before popping the result word. Both pages are then proven readable before any
   operand changes. This adds one load.
3. **Line moves: commit progress on a fault.** When a user data fault interrupts a MOVEW or
   MOVEB loop, vector 7 first writes the residual operands for the faulting unit, exactly as
   a chunk end does. The faulting unit itself is not done, so a retry starts with it. The
   write goes only to the operand file and cannot fault. This makes moves precise per unit
   on a fault, which removes the overlap hazard. No marker is needed, so the normal path pays
   nothing: `block_operands` already records the instruction address in A37, only a move
   holds a nonzero source offset in M6, and a fetch exit is told apart by its status bit 4.
   ENTER and RESUME clear A37. Fills and OUTW keep the chunk's starting operands, since a
   replay stores the same values again.
4. **Rectangles: make the descriptor update unable to fault.** When the descriptor crosses a
   page, the entry stores words 6 and 0 back with the values just loaded. This proves both
   descriptor pages writable before the first transfer, so the chunk-end progress stores
   cannot fault after one of them succeeded. A fault in a transfer replays the chunk from the
   descriptor, which is safe because overlap is refused. This costs three microwords per
   instruction, and the two stores only for a descriptor that crosses a page.
5. **Everything else** is already restartable, as the table shows. Each opcode's entry in the
   specification states which rule applies.

### User addresses are not bounded by installed RAM

The [MMU description](../../fpga/processor/split/mmu.md) says the user address space covers
4 GiB regardless of physical RAM size. The microcode broke that. SAVE, RESTORE, the rectangle
blocks and OUTW compare guest addresses with the installed RAM size, kept in scratch
register A20, and trap when an address lies above it. A user stack at 80000000 could
not use SAVE at all, and a program's usable addresses depended on whether the machine had
16 or 32 MiB installed. Avoiding that limit is the point of the MMU.

In user mode these checks compare against 4 GiB instead. ENTER and RESUME copy A20 to A54
and set A20 to all ones. The user exit restores A20 before anything else reads it. The page
tables alone limit a user address. A supervisor task, which runs untranslated, keeps the RAM
checks unchanged. The checks for stack direction, alignment, wrap and the descriptor and
opcode overlaps stay in both modes. A snapshot keeps both registers, so a machine saved in
user mode resumes with the same bound. The physical frame check of the page walk, which keeps
every frame inside installed RAM, is unchanged.

Device pages are never mapped in user mode under 0069. A block operation that reaches one
faults before the device access. A move commits exact progress under rule 3. A trapped-device
driver may complete the operation or terminate the task.

### Programs run in user mode by default

The shell and the disk loader start every program as a protected process. Supervisor mode
is kept for kernel tasks and for programs the owner marks as privileged at launch. Flip the
default only after:

1. the restart rules above pass in RTL, emulator and model;
2. graphics, sound and input work from user mode, through trapped-device drivers (0069) or
   library calls that enter the kernel; otherwise every demo that drives G2 directly is
   terminated on its first device access;
3. the kernel keeps per-process pair-heap state (HP and the pair context scratch). PAIRSET is
   privileged, and these registers are outside the trap frame.

### Kernel faults that become repairable

Kernel ABI v17 replaces the v16 rule that no fault is repaired. On a user fault, the kernel
may map the page or grant write access and RESUME at PC. Lazy allocation, stack growth and
copy-on-write become possible. Each is its own later change.
[Kernel ABI v17](../../spec/abi/kernel-v17.md) is the first: it maps only the top page of each
stack at start and maps the rest on first touch. Everything else is still mapped at load.

## Consequences

- No RTL change and no refit. The microcode costs one more load for each RESTORE and three
  microwords for each rectangle instruction, plus two stores when its descriptor crosses a
  page. SAVE and the line blocks cost nothing more. Bus-fault delivery takes two more
  microwords in the protected image and one in the plain image. The MMU image
  grows by 36 control words, 20 of them the fault entry for moves.
- The precise-unit rule of native v5.1 returns for line moves on user faults only. The relaxed
  chunk progress of ADR 0029 stays on the normal path.
- The retry and frame rules in `spec/isa/native-v6.md`, `spec/microcode/format-v4.md` and
  `fpga/processor/split/mmu.md` now describe these rules, and kernel ABI v17 uses them.
- The emulator and the C reference model run the same microcode image, so they change with
  it.

### Verification

`sh fpga/test/compact/test.sh --mmu` (RTL) and `tests/integration/mmu-model.sh` (C model) run
these guests at 16 and 32 MiB. Each faults once on a user page that is unmapped or read-only,
checks the frame the fault left, maps the page writable, resumes at PC and compares the
result with an uninterrupted run:

- `mmu_restart.py`: SAVE of 64 operands with the frame across a page boundary, faulting on
  each page, and RESTORE of 63 operands and a result word, faulting on the top page. The
  stack lies at 80004000, above installed RAM.
- `mmu_blocks.py`: MOVEW forward with a one-word overlap faulting on the source, forward
  faulting on the destination, forward with the destination page read-only, and backward
  with a one-word overlap. MOVEB forward and backward at odd byte offsets across the
  boundary, in the second chunk. FILLB across the boundary, which keeps its chunk's starting
  operands. MOVER and MOVEK of two chunks with the descriptor across the boundary and its
  upper page read-only, and both again with the source's last row on an unmapped page, so
  the fault comes inside a transfer. The handler checks the exact operands each fault
  committed.
- The [protected kernel test](../../tests/kernel/protected/ptest.c) runs a real program whose
  locals, `FILLW` and `MOVEW` fault on untouched stack pages that kernel v17 maps.

Without rule 3 all six moves fail, and without rule 4 the MOVER and MOVEK guests fail.
The protected device tests also exercise trapped block transfers.
