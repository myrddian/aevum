<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Protected addresses on the compact CPU

This is a software migration plan. Build 71b still boots in the existing flat address
space. No new opcode, page permission, system call number or file version is assigned
here. The first protected guest should print a line and exit while another process
continues to run. It must fail to write the kernel, its neighbour or a device.

## Hardware status

The [split CPU MMU](../../fpga/processor/split/mmu.md) has RTL and a
standalone and integrated simulation suite for both physical RAM sizes.
It uses hardware refill and separate 16-entry instruction and data TLBs.
The [privileged context controls](../../fpga/processor/split/mmu.md#cpu-control-abi)
are implemented in the CPU and the opt-in stack-v6-mmu microcode.
The kernel still boots in physical identity mode.
The software migration below still requires a protected kernel ABI.
[ADR 0069](../adr/0069-resumable-protected-entry.md) makes user exits
resumable, adds SYSCALL, keeps translations across traps and defines trapped
devices. The stack-v6-mmu microcode implements resumable exits, RESUME and
SYSCALL. The C reference model and the emulator run that image with
`cons32-monitor --native GUEST --mmu build/native-stack-v6-mmu.c32u`
([protected profile v1](../../spec/microarchitecture/protected-profile-v1.md)),
and `make test-mmu-model` runs the RTL suite's guests on it. Step 1 below follows it.
[Kernel v16](../../spec/abi/kernel-v16.md) is the first release of step 1 and the start of
steps 3 to 5: a system call dispatcher, checked copy-in and copy-out, and protected processes
mapped at load, built only into a test kernel so the default kernel still boots physical.

## Hardware contract

Use two privilege levels, kernel and user. Each process addresses **4 GiB**
through the CPU's existing 32-bit byte addresses. Keep the [4 KiB allocator
and 16 MiB physical RAM layout](../adr/0016-memory-layout.md). A virtual
address spans 0x00000000 through 0xFFFFFFFF. Access still requires a valid
mapping and permissions. The kernel boots in physical identity mode.

| Concern | Proposed first implementation |
|---|---|
| Reset and kernel | Boot in physical, privileged mode. Keep the kernel, exception vector, map controls and entry stacks resident. |
| User mapping | Use all 20 VPN bits. Keep virtual page zero invalid. High virtual addresses can map RAM. Unmapped pages fault, including addresses numerically equal to MMIO or ROM. |
| Entry | A 32-bit leaf entry holds a 20-bit physical frame number in bits 31–12. Bits 3–0 are executable, writable, user and valid respectively. Bits 11–4 are reserved. Valid user pages are readable. Reject W+X. Only trusted software can assign frames. |
| Storage | Use sparse two-level tables in protected RAM. Keep a root per process and cache translations inside the CPU. |
| Bus | Translate inside the CPU before the [physical CSC request](../../fpga/mister/csc-io.md). Preserve the registered reply and 32-bit physical bus. The CSC cache and controller FIFO stay physical. DMA never consumes a user pointer. |
| Trap | Capture virtual byte address, instruction PC, next PC, previous privilege, access type and failure reason. Distinguish missing page, permission, privileged operation and physical bus fault. |

### Sparse translation proposal

| Address bits | Purpose | Cost |
|---|---|---|
| 31–22 | Select one of 1,024 directory entries. Each valid entry identifies a resident leaf frame. | One 4 KiB root of 32-bit entries |
| 21–12 | Select one of 1,024 leaf entries covering a 4 MiB region. | One 4 KiB frame per populated region |
| 11–0 | Preserve the byte offset within a 4 KiB page. | No translation |

A flat table would consume 4 MiB per process. A sparse map with one
populated region requires two physical frames including the root. Allocate
another leaf only when a new region is used. Keep tables privileged,
resident and outside user and DMA reach. Validate physical frames before
installing entries. The CPU must also reject physical frames outside main
RAM before accepting a hit or issuing an access. For contiguous RAM at
zero the exclusive limit is 4,096 frames for 16 MiB or 8,192 for 32 MiB.
Never truncate a physical frame to fit. Device-owned SDRAM partitions
such as PCM storage are outside this count. Address space size does not
guarantee backing storage.

Test separate instruction and data translation lookaside buffers (TLBs)
in parallel with local cache indexing. A hit still requires permissions
and the correct physical tag. A TLB miss requires a refill, and a missing
page is a separate fault. Measure refill, trap and switch costs before
committing to hardware or software refill. A rejected access must have
no target side effect, including a cache write or device FIFO pop.
Validate the complete byte range for wraparound at the top of the address
space before a multi-byte operation.

## Migration order

1. **Freeze the privilege and restart ABI.** Use the CPU control ABI and extend
   the RTL fault cases with shared C test vectors. Audit the [context handlers](../../microcode/native/context.uasm)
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

Drain committed traffic, discard pending speculative replies, flush queued
instructions and stop user issue before switching roots. Invalidate both TLBs
on a root switch and invalidate affected translations on permission or map
changes. Prevent old refills from reinstalling entries. Remain privileged
on failure. Threads in one process may keep the same root and translations.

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
  write-protected text, page zero, page-table controls, unmapped high aliases and raw device
  registers. Check that denied addresses never reach the CSC. Include the three
  physical alias cases in the FPGA address check. Independently map the
  virtual pages holding 0x0005A004, 0x0105A004 and 0xF005A004. Exercise
  the last byte at 0xFFFFFFFF and reject spans wrapping to zero.
- Compare emulator and RTL at trap entry, faulting PC, memory side effects and
  return. Repeat with refresh, DMA, pending interrupts and the maximum live register
  set. Run the isolation audit, all timing corners and the board pin checks.
- Only enable the protected profile by default after the kernel, loader, SDK and
  common applications pass these tests. Publish measured switch latency, copy
  throughput and fitted memory cost alongside the privilege contract.
