<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Protected addresses on the compact CPU

This is a software migration plan. Build 71b still boots in the existing flat address
space. No new opcode, page permission, system call number or file version is assigned
here. The first protected guest should print a line and exit while another process
continues to run. It must fail to write the kernel, its neighbour or a device.

## First hardware contract to model

Use two privilege levels, kernel and user. Keep the [4 KiB allocator and 16 MiB
layout](../adr/0016-memory-layout.md). Start with the [single active map
proposal](../../fpga/mister/compact-expansion.md#1-mmu). This gives independent virtual
addresses and permissions without requiring demand paging or a hardware page walker.

| Concern | Proposed first implementation |
|---|---|
| Reset and kernel | Boot in physical, privileged mode. Keep the kernel, exception vector, map controls and entry stacks resident. |
| User mapping | Check all 32 address bits before indexing. Map only the low 16 MiB. Reject high addresses, ROM and MMIO in user mode. Never truncate a high address to select a low page. |
| Entry | One 16-bit entry per virtual page. Twelve frame bits and four flags for valid, user, writable and executable. A valid user page is readable. Reject writable executable mappings. Check the installed frame range. |
| Storage | 4,096 entries occupy 8 KiB per saved map. The estimated eight M10Ks cover one active map only. Keep inactive maps in protected RAM. Measure switch cost before choosing a TLB, ASIDs or another map bank. |
| Bus | Translate inside the CPU before the [physical CSC request](../../fpga/mister/csc-io.md). Preserve the registered reply and 32-bit physical bus. The CSC cache and controller FIFO stay physical. DMA never consumes a user pointer. |
| Trap | Capture virtual byte address, instruction PC, next PC, previous privilege, access type and failure reason. Distinguish missing page, permission, privileged operation and physical bus fault. |

Compare an extra lookup clock with an overlapped lookup using the existing registered
CPU issue stage. Keep the memory port independent of the permission lookup. A rejected
request must produce no transaction, including no FIFO pop or partial write. Do not
promise a zero-cost translation before timing and copy tests.

## Migration order

1. **Freeze the privilege and restart ABI.** Write the ISA supplement and shared C
   test vectors before RTL. Audit the [context handlers](../../microcode/native/context.uasm)
   and every privileged state change, including interrupt control, trap vectors,
   return from exception, map writes and pair arena configuration. Define a single
   controlled user entry and a privileged return. No instruction sequence or writable
   frame may manufacture kernel mode. Keep current boot and legacy binaries privileged
   until explicitly converted.
2. **Implement entry and switching in the model first.** On a trap, latch the old
   state and switch to protected storage before reading either user stack. Save the
   live count and only those private operands, plus PC, flags, FP, DSP, RSP, stack
   bounds and map identity. Test depths 0, 1, 63 and 64. Restore using the
   [v7 context rules](../../spec/abi/c-calling-v7.md) with interrupts inhibited.
   Never make entry depend on an empty operand or a readable user stack. Give
   nested kernel faults an independent fail-stop path.
3. **Create an address-space owner.** Extend [memory.c](../../kernel/memory.c) with
   frame ownership, share counts and DMA pin counts. A process owns its map. Threads
   of that process share it. [slots.c](../../kernel/slots.c) assigns each thread its
   data and return stacks. Give both stacks unmapped guard pages using virtual holes,
   independent of the current contiguous physical slots. Zero a reused frame before
   exposing it. Map changes and teardown must hold references until all users finish.
4. **Protect the loader and kernel interface.** In [elf.c](../../kernel/elf.c) load
   into private frames, apply relocations through the kernel mapping, then publish
   executable read-only text and non-executable data. Teach the linker to split text
   and writable data at page boundaries. Keep page zero invalid. Replace the physical
   info block at 0x1000 with a sanitized read-only page. Keep the existing 8-byte shim
   slots at 0x2000–0x3fff and [export order](../../kernel/exports.c). Protected stubs
   enter the kernel by a checked service number instead of branching to an exported
   kernel pointer. Start with write, exit and a bounded allocation call. Reject
   unsupported services explicitly. Keep raw kernel pointers out of user code.
5. **Make crossing the boundary explicit.** Implement checked copy-in, copy-out and
   bounded strings. Validate wraparound, every covered page and write permission.
   Pin or hold the mapping over a blocking operation. Marshal records and variadic
   arguments according to the v7 ABI. Audit callbacks, task startup, console buffers,
   message ports, the debugger, Lisp runtime and shared memory. Replace borrowed
   pointers with handles or intentionally shared frames. Port one shell command
   before moving the shell, GUI or games.
6. **Move device authority into drivers.** Keep direct graphics, disk, sound and list
   MMIO in trusted code. Validate and copy lists and descriptors into protected
   storage. Translate each buffer extent, split at noncontiguous physical runs and
   preserve overlap direction. Reject untrusted device destinations and list jumps.
   Pin until final completion or confirmed cancellation, including the write snoop.
   Defer frame release on task death. Start with kernel bounce buffers. Introduce
   shared submission queues only after measuring the extra copy.
7. **Enable protection per executable.** Give the linker and loader an explicit
   protected ABI marker and enforce it before user entry. A user process must not
   be able to request a legacy privileged launch. Keep the existing toolchain for
   trusted programs. Add a separate protected runtime and a user-safe SDK. Version
   the trap record, debugger view and serializable machine state together. Add
   snapshot validation for saved privilege, generation and pending faults wherever
   full snapshots are supported.

## Switching and fault rules

Drain committed traffic, discard pending speculative replies, flush queued instruction
words and stop user issue before replacing a map. Clear entries absent from the new
map. Change the active identity only after all writes are visible. Remain privileged
on load failure. Avoid rewriting the map for a thread switch inside one process.
Benchmark full replacement, then changed entries only. A 4,096-entry reload at one
entry per 32 MHz clock already costs 128 microseconds before software or RAM traffic.

Preserve the virtual address and access kind until a physical reply retires. A
speculative execute fault becomes visible only if that instruction is consumed.
Test a long instruction split across pages, including redirect before consumption.
Tag instruction words physically for snooping or invalidate them conservatively.
Invalidate or drain the physical stream buffer before reusing a frame. Map edits
must never permit data from another identity to retire.

For the first release, terminate the offending user task on an access violation.
Record the fault in [trap.c](../../kernel/trap.c) and schedule another task. Never
silently restart a partially completed block move, a SAVE or RESTORE, or an MMIO
operation. Before adding recoverable page faults, define precise progress for
multiword instructions and prove that retry cannot duplicate a store. Demand paging,
swap and copy-on-write can follow that work.

## Release tests

- Boot the existing privileged disk with identity mapping. Compare the 71b OFFSET
  matrix, instruction fetch, CPU/DMA contention, interrupt cost and context switches.
- Run two processes with the same virtual address backed by different patterned
  frames. Switch repeatedly, redirect prefetched instructions and recycle pages
  while a DMA buffer remains pinned. Check both private and shared mappings.
- Reject user access to the kernel, both other stacks, a non-executable heap,
  write-protected text, page zero, page-table controls, high aliases and raw device
  registers. Check that denied addresses never reach the CSC. Include the three
  physical alias cases in the FPGA address check.
- Compare emulator and RTL at trap entry, faulting PC, memory side effects and
  return. Repeat with refresh, DMA, pending interrupts and the maximum live register
  set. Run the isolation audit, all timing corners and the board pin checks.
- Only enable the protected profile by default after the kernel, loader, SDK and
  common applications pass these tests. Publish measured switch latency, copy
  throughput and fitted memory cost alongside the privilege contract.
