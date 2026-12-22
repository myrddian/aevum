<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v16 · Protected programs and system calls (ADR 0069, first release)

**First release.** This is stage 3 of [ADR 0069](../../archive/adr/0069-resumable-protected-entry.md),
step 1 and the start of steps 3 to 5 of the [migration plan](../../archive/research/compact-mmu-software.md).
It adds no export and moves none: [kernel v15](kernel-v15.md) and every earlier version are
unchanged, and the default kernel still boots in physical mode on the stock microcode. A kernel
built with `KERNEL_PROTECTED_SOURCES` (today only `build/kernel-protected-test.c32n`) can also run
protected programs, on the split native CPU with the `stack-v6-mmu` microcode only.

A protected program runs in user mode in an address space of its own. It cannot reach the kernel,
another program or a device. It reaches the kernel only with `SYSCALL`, through the stubs below.

## Errors

Three error values join [kernel v1's](kernel-v1.md#errors), in `kernel.h`:

| Value | Name | Meaning |
| --- | --- | --- |
| -12 | `KERR_NO_SERVICE` | The service number is no kernel export |
| -13 | `KERR_REFUSED` | The export exists but protected programs may not call it |
| -14 | `KERR_FAULT` | A pointer argument is not mapped user memory with the access the service needs |

A call with the wrong number of argument words returns `KERR_INVALID` (-4). None of these, and no
pointer, ever ends the caller or the kernel.

## System calls

Service *n* is kernel export *n*, in the order of [exports.c](../../kernel/exports.c) for the
profile build: the index that the shim at `00002000 + 8n` has always had. There is no second
numbering.

A call is `SYSCALL` (opcode `52`, [native v6](../isa/native-v6.md#optional-protected-cpu-profile))
with the service number on top of the operand stack and the service's arguments below it, oldest
deepest, in [v7 calling](c-calling-v7.md) order. Nothing else may be live: the kernel consumes
every live word and leaves exactly one, the result, then the program continues after the
`SYSCALL`. A stub is called as the export itself would be, so at its entry only the arguments are
live, and it pushes its number:

| Address | Bytes | Instructions |
| --- | --- | --- |
| Slot *n*, `00002000 + 8n` | `43 00 FE 0E` *target* | `NOP`, long `JMP` to stub *n* |
| Stub *n*, `00003000 + 16n` | `43 00 FE 01` *n* `52 00` … | `NOP`, long `LIT n`, `SYSCALL`, then `RET` or, for a void export, `DROP; RET` |

Slots 0 to 255 have stubs. A slot whose number is no export still reaches the kernel and gets
`KERR_NO_SERVICE`. Slots 256 to 511 hold `HALT`, which ends the program. The slot and stub pages are
the same for every process, mapped executable and read-only. A program links against the export
names as before: the loader resolves each undefined name to its export's slot, and refuses any
other name.

Results are canonical 32-bit words. A refused or unknown service returns its error word whatever
the export's own type, so a program should only call the services below. A void service returns
nothing to its caller, so one with a bad pointer does nothing.

## Services

These exports are services. Every other export is refused.

| Index | Export | Pointer arguments |
| ---: | --- | --- |
| 3 | `cons32_putc` | |
| 4 | `cons32_puts` | String copied in, 63 bytes at a time, up to the first unreadable page |
| 5 | `cons32_set_attr` | |
| 7 | `TaskExit` | |
| 9 | `TaskYield` | |
| 10 | `TaskSleep` | |
| 12 | `TaskId` | None; [fast](#entry-and-exits) |
| 13 | `TimeMs` | None; fast |
| 18 | `FileSize` | Path copied in, at most 255 bytes, else `KERR_INVALID` |
| 24 | `TaskInfo` | Record copied out after the call, destination checked before it |
| 27 | `KeyAvail` | |
| 38 | `ConGoto` | |
| 39 | `ConClear` | |
| 40 | `ConPutAt` | |
| 41 | `ConSize` | Two words copied out |
| 42 | `MemInfo` | Record copied out, destination checked first |
| 45 | `EventAvail` | |
| 64 | `ConWhere` | Two words copied out, destinations checked first |
| 92 | `DiskFree` | |

The exports are refused for these reasons until each has a wrapper:

| Reason | Exports |
| --- | --- |
| Hands a user address to a device, or to the kernel unchecked | `DiskRead`, `PairArenaConfigure`, the `Sound`, `Graphics`, `Scene`, `Seq`, `Palette` and `Blit` calls, `ConCells`, `ConCreatePixels`, `ConSurface`, `ConDamage` and `ConDamageTake` |
| Returns or takes a kernel or physical address | `KernelRelease`, `DirCurrent`, `TaskArgv`, `SessionPath`, `SymLookup`, `SymName`, `TaskSpawnFn`, `PagesTake`, `PagesTakeCode`, `PagesGive`, `TaskMem`, `TrapGuard`, `TrapTake` and their v2 forms, `DeviceFaultStrict` |
| Acts on another task | `TaskKill`, `TaskWait`, `TaskForeground`, the `TaskRun` calls, the pipe, port, message and shared memory calls, `ProgramLock`, `ProgramUnlock`, `ConPush`, `ConShow`, `ConPointer`, `ConFree`, `ConChildren` |
| Variadic, or a buffer not yet wrapped | `Print`, `cons32_print`, `cons32_vprint`, the file calls but `FileSize`, the directory calls, `GetChar`, `GetEvent`, the remaining console calls, the timing calls `TimeEdges` to `SoundWait` |

## Pointers

The kernel never follows a user pointer physically. Copy-in and copy-out walk the calling
process's directory and leaf table in software, as the MMU walks them, and check every page the
range covers before any byte moves: present, user, and writable for a copy-out. A range that wraps
past `FFFFFFFF` and any byte in virtual page zero are refused. A string is copied a page at a time
and may end just before an unmapped page. Records are copied out from a kernel copy after the
export has run. The first release maps every page at load and has one thread per process, so no
checked page can be unmapped while a service runs; a later release must pin a range across a
blocking call.

## Programs

A protected program is an ELF program object (spec/abi/elf-v1.md) built with `-nostart`, so its
entry `__cc_entry` calls `_start`. It is not linked with the C library, whose start-up and heap
use refused services. The loader places it in frames its task owns, clears them, starts `.data`
on a page and links it for its virtual address. Nothing is paged on demand.

| Virtual address | Contents | Access |
| --- | --- | --- |
| `00000000`–`00001FFF` | Unmapped, page zero included | |
| `00002000`–`00002FFF` | Slots | Execute, read |
| `00003000`–`00003FFF` | Stubs | Execute, read |
| `00010000` | `.text` | Execute, read |
| next page after `.text` | `.data`, then `.bss` | Read, write |
| `00300000`–`00300FFF` | Parameter page | Read, write |
| `00380000`–`00383FFF` | Data stack: DS_LIMIT, DS_BASE | Read, write |
| `003C0000`–`003C3FFF` | Return stack: RS_LIMIT, RS_BASE | Read, write |

Every other address is unmapped, so the stacks have guard holes on both sides. The image may
extend to `002FFFFF`. The program starts at `__cc_entry` in user mode with interrupts enabled, one
live operand, the parameter page's address, which `_start` receives as its argument, and the
`TaskExit` slot as the return address on its return stack. The starter's words fill the start of
the parameter page. A protected task exits with `TaskExit`; a return from `__cc_entry` reaches its
`HALT`, which ends the task.

## Entry and exits

User mode is entered only by `RESUME` (`WRCTX 30`) of the process's frame, also for the first
entry. The kernel makes that frame the trap frame just before, so every exit from user mode is
delivered, with its live operands, into the process's own frame and to the kernel's user exit
vector, on exit stacks the processes share, with interrupts off. The vector answers some system
calls itself; for every other exit it restarts the task's kernel side on its own stack slot with
interrupts enabled:

| Exit | MMU status | Kernel action |
| --- | --- | --- |
| `SYSCALL` of a fast service, or one answered with an error | `86` | In the vector: write the result, RESUME the frame at NPC |
| Any other `SYSCALL`, frame REASON 16 | `86` | The task performs the call, then resumes at NPC |
| Interrupt | `97` | The interrupt is served by the ordinary handler, which may switch tasks; resume at PC |
| Any fault, privileged or illegal instruction | Other | `TRAP task` line, the task ends with -1 |

The kernel writes ROOT when it enters a process other than the one last loaded, and after any
table edit, which empties both TLBs. Translations otherwise survive every exit and entry, as the
ADR keeps them. A system call can block, sleep or be preempted like any kernel call. No fault is
repaired and no multiword instruction is retried in this release.

The fast services, `TaskId` and `TimeMs`, never block, open no interrupt window and take no
fault, so the vector runs them on the exit stacks with interrupts off. An unknown or refused
service number and a wrong argument count are answered there too. The fast path leaves the
vector, ROOT and both TLBs as they are. An interrupt that arrives meanwhile is taken at the user
PC as a new exit, so it still preempts the program.

A null system call, `TaskId` through its stub, costs 481 clocks from one user entry to the next on
the compact RTL, 446 of them outside user mode, and 559 on the C reference model. The same call
performed by the task, as every other service is, costs about 1,700 clocks outside user mode. The
bare microcode round trip, a guest that only RESUMEs, is 209.

## Tests

`build/kernel-protected-test.c32n` is the real kernel with [a test KernelMain](../../tests/kernel/protected/main.c)
and an embedded [protected program](../../tests/kernel/protected/ptest.c). It runs the program
once to store into its own text, which must end it with -1 while the kernel goes on, then again
for system calls with and without arguments, a burst of null calls, copy-in and copy-out across
page boundaries, seven refused pointers, unknown, raw and refused services, a wrong argument
count, and a computation that timer interrupts preempt in user mode. It halts with 1 only if all
pass. `sh fpga/test/compact/test.sh --mmu` runs it on the RTL at 16 and 32 MiB and
`make test-mmu-kernel-model` on the C reference model.

## Not in this release

Trapped and shadowed devices, demand paging, threads, more than one 4 MiB leaf, the C library,
the shell and loading from disk. `KERR_FAULT` and the other new errors only arise in protected
programs.
