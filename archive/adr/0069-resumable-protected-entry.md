<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0069. Make protected entry resumable and keep translations across traps

## Context

The [split CPU MMU](../../fpga/processor/split/mmu.md) is in the build 86 bitstream.
Page walks, permissions, user entry and fault records pass the `--mmu` simulation
suite. The kernel still boots in physical identity mode, and the
[migration plan](../research/compact-mmu-software.md) has not started. Four
properties of the current hardware and microcode stop that plan from producing a
usable protected system.

1. **No exit from user mode can resume.** Every user fault, software trap and
   interrupt leaves through vector 7. [trap.uasm](../../microcode/native/trap.uasm)
   then discards the private operand file, and recovery runs on fresh stacks. The
   frame keeps PC, NPC, DSP, RSP, FP, the stack bounds, IE and the fault address,
   but not the live operands. ENTER can only start a new continuation. A system
   call cannot return a result, a timer cannot preempt a user task, and the kernel
   cannot emulate a faulting access. The RTL preserves operands on a fault, as
   [protection.md](../../fpga/processor/split/protection.md) requires. The
   microcode discards them afterwards.
2. **Every privilege change empties both TLBs.**
   [cons32_mmu.sv](../../fpga/processor/compact/cons32_mmu.sv) invalidates on
   `leave` and `enter` as well as on ROOT and CTRL writes. The supervisor always
   uses physical addresses, so these flushes remove nothing it could misuse. After
   each system call or interrupt, every page the task touches again costs a
   directory read and a leaf read. The same boundary clears the branch predictor
   and return history.
3. **User programs cannot reach any device.** This is correct for isolation, but
   every graphics, sound and list operation must then cross into the kernel.
   Programs that write device registers directly cannot run protected.
4. **Multiword instructions have no restart point.** A fault part-way through a
   block move, SAVE or RESTORE cannot be retried without risking a duplicated
   store. Demand paging, copy-on-write and fault-based dirty tracking all depend
   on retry.

Programs call the kernel today by branching to the
[exported shims](../../kernel/exports.c) at `0x2000 + 8i`. A protected program
cannot use them. No native opcode distinguishes a system call from any other
privileged instruction: all report reason 6.

## Decision

The changes below apply to the split native profile with the `stack-v6-mmu`
microcode. The standard `stack-v6` image and supervisor-mode traps keep their
current behaviour.

### Resumable user exits

When vector 7 is taken from user mode, save the live operand count and words into
the trap frame instead of discarding them. The frame is kernel-owned physical
memory, never the user's DSP. Append one count word and 64 operand words after the
existing fields.

Add a privileged RESUME on WRCTX selector 30, which is currently reserved. It
consumes a frame address. In one microcode sequence it restores the operands,
DSP, RSP, FP, bounds and IE from that frame, clears the frame's busy status and
enters user mode at the frame's PC word. The kernel chooses the continuation by
editing that word:

| PC word | Use |
|---|---|
| Unchanged | Retry the faulting instruction after the kernel repairs a mapping |
| Copied from NPC | Continue after the kernel has performed or emulated the instruction |
| Any user address | Start a handler, such as a signal or task-exit path |

A fault while RESUME reads the frame stops the machine, as a fault on the frame
does today. ENTER remains the way to start a fresh task.

### System calls

Define SYSCALL as a short opcode in the next native ISA revision, in the
unassigned range from `52`, outside the opcodes the fetch unit restricts in user
mode. Its microcode sets a new trap reason and enters the existing trap path with
the frame PC set to NPC. Writing zero to FAULT_VECTOR in that path already makes
the RTL leave user mode with MMU reason 6. The frame's REASON word, not the MMU
status, identifies a system call. In supervisor mode SYSCALL raises trap 11.

Protected stubs replace the shims. A stub pushes its service number and executes
SYSCALL. Under the [v7 ABI](../../spec/abi/c-calling-v7.md) a callee receives
only its arguments, so the live depth at that point is the arguments plus the
service number. The kernel reads them from the saved operands, writes the results
back into the frame, sets the count and resumes at NPC. It rejects unknown service
numbers and never follows a user pointer physically: copy-in and copy-out walk the
calling process's tables and check every page.

### Keep translations across privilege changes

This is the only RTL change, and it affects speed, not correctness. Invalidate
both TLBs only on reset, ROOT writes, a CTRL write with FLUSH set and
a CTRL write that clears ENABLE. Keep cancelling an outstanding walk on `leave` and
`enter`, as now, so a reply issued under the old privilege never installs an entry.
Clear the predictor and return history only when ROOT changes. Prediction stays
advisory, because resolution already checks every target. The kernel must still
flush after any page-table edit, as the MMU contract requires.

A system call, interrupt or trapped device access then returns to warm TLBs. A
switch to another process still writes ROOT and flushes.

### Trapped devices

Give protected programs devices through virtual device drivers in the kernel, in
the style of trap-and-emulate port drivers such as Windows VxDs. Device-numbered
virtual pages are either left unmapped or backed by process-private shadow RAM.
Graphics already work by doorbell, so most traffic needs no trap:

| Region | Mapping | Driver action |
|---|---|---|
| Descriptor, command and Copper windows | Private RAM, read and write | None until a doorbell |
| COMMIT and other doorbells | Unmapped | Validate the shadow descriptors, translate and pin every RAM extent, copy them to the physical window, write the real doorbell, resume at NPC |
| Status and event registers | Read-only shadow page updated from interrupts, or unmapped | Emulate a read only where a shadow value could be stale |
| Upload FIFOs | Private staging buffer and a flush doorbell | Copy or list-transfer the staged words |

A trapped access never reaches the bus, so the driver performs it exactly once.
The driver reads the opcode at the frame PC through the process's tables to find
the access width. For a store, the value is in the saved operands. For a load, the
driver writes the result where the load would have left it. The driver owns the physical device
and arbitrates between processes. The focused program owns the display. A
multiword instruction that faults on a device page terminates its program.

Translating descriptors at the doorbell is also the security boundary. A user
descriptor holds virtual addresses. Only the driver can turn them into the
physical extents a list engine consumes.

### Restartable faults

With RESUME, a faulting single-word access is retryable. Its effects are
suppressed until commit, so the kernel can map the page or grant write access
and resume at PC. Multiword instructions stay excluded until each records precise
progress and a retry provably cannot duplicate a store. Until then:

- The first release maps every page of a process at load time and terminates a
  task on any unrepaired fault.
- Lazy allocation, stack growth, copy-on-write and fault-based accessed and dirty
  tracking wait for multiword restart. Each could otherwise fault inside a block
  move.

### Deferred

- **Address-space identifiers.** A process switch still flushes. Measure refill
  cost on the first multitasking workload before tagging the 32 TLB entries.
- **Direct device grants.** Leaf bits 11–4 stay reserved. If trapped-device cost
  proves too high for a single fullscreen program, one bit may later grant direct
  access to chosen device pages.
- **Hardware accessed and dirty bits.** These are unnecessary until demand paging
  exists. The reserved leaf bits leave room.

## Consequences

- Resumable exits, RESUME, SYSCALL and trapped devices need no RTL change. The
  RTL already keeps the operand file on a user exit: `discard_operand` clears only
  the fetch unit's decoded immediate, which a retry fetches again. Leaving user
  mode, the PC and NPC records and the reason are all in place. The build 86
  bitstream can run the functional version with new microcode and kernel code.

  | Piece | Where | Size |
  |---|---|---|
  | Save operands on a user exit | `trap.uasm` user branch, MMU image only | Tens of words |
  | RESUME | WRCTX 30 (dispatch `0x16e`), reusing the ENTER sequence | Tens of words |
  | SYSCALL | A new opcode in `52`–`ff` | A few words |
  | Trapped devices, system calls, copy-in and copy-out | Kernel | Software |
  | Keep TLBs across traps | `cons32_mmu.sv` invalidate condition | One line |
  | Keep the predictor across traps | `cons32_fetch.sv` predictor and tracking resets | Two terms |

  The MMU image uses about 1,040 of 4,096 control words, so space is not a
  limit. The instruction cache flush on `leave` only suppresses an outstanding
  fill and needs no change.
- The two RTL changes are optional and need a new fit, because the FPGA is 98%
  full with +0.031 ns SDRAM setup slack. Measure the microcode version first.
- Retry at PC is safe for single-access instructions, whose memory access and
  operand write share one microinstruction. Instructions with several accesses,
  such as CONS, SAVE, RESTORE, frame operations and block moves, stay excluded.
  Audit every opcode before enabling retry.
- Each thread's trap frame grows by 260 bytes. A system call costs the trap, a
  save of its few live words and RESUME, with no TLB refill afterwards.
- Specifications to update: RESUME in the control ABI of
  [mmu.md](../../fpga/processor/split/mmu.md), user-mode trap semantics in the
  native ISA, and service numbers in a new kernel ABI version. Step 1 of the
  [migration plan](../research/compact-mmu-software.md) follows this record.
- The emulator and C reference model must match the new frame, RESUME and
  SYSCALL before the RTL lands.

### Verification

Extend `sh fpga/test/compact/test.sh --mmu` with these cases:

- A system call round trip at live depths 0, 1, 63 and 64, checking the result,
  stacks, bounds and IE after RESUME.
- A timer interrupt inside a user loop, resumed, reaching the same final state as
  an uninterrupted run.
- A trapped COMMIT that validates shadow descriptors and commits the physical
  copy, and one with a forged extent that the driver rejects.
- Trapped byte, halfword and word loads and stores, emulated at the decoded width.
- Page-walk counts across a warm system call, which must be zero, and after a
  ROOT write, which must refill.
- A fault while RESUME reads its frame, and a nested fault, both stopping the machine.
- A multiword instruction faulting on a device page, which terminates.

Record clocks for a null system call before and after keeping translations.
