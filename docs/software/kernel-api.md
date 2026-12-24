<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Kernel API

The kernel API is the set of functions that every ÆVUM program calls to print, run tasks, read and write files, take memory, wait for time or input, and share the graphics and sound devices. The kernel exports 130 functions, numbered by a fixed table. A program reaches them by name: the kernel's loader binds each name when it starts the program. Programs run as protected processes, so a bound call lands on a slot in the program's own address space, and the slot's stub enters the kernel with `SYSCALL`. This page is the one current reference for those calls. The specs under `spec/abi/kernel-v1.md` to `kernel-v20.md` are deltas, each adding to the one before, and they hold the exact rules. How the kernel works inside is in [Boot and kernel](boot-and-kernel.md). The C library, LIBGFX and the other libraries above it are in [Libraries](libraries.md).

![The path of one kernel call from a protected program: the program calls FileRead, the CALL lands on slot 14 at 00002070, which jumps to stub 14 at 000030E0; the stub pushes 14 and executes SYSCALL; the kernel's user exit restarts the task in supervisor mode, the FileRead wrapper copies the path in and stages the buffer, the file system reads sectors through the I/O adapter, the wrapper copies the data out, and RESUME returns one result word after the SYSCALL](../diagrams/kernel-call.svg)

## How a program reaches the kernel

### Headers and types

| Header | On the machine | Declares |
| --- | --- | --- |
| `kernel/include/kernel.h` | `/SYS/INCLUDE/KERNEL.H` | Every kernel call except the console exports and the sequencer, the `KERR_` codes and the records the calls fill |
| `compiler/runtime/include/aevum.h` | `/SYS/INCLUDE/AEVUM.H` | The console exports `Print`, `aevum_print`, `aevum_vprint`, `aevum_putc`, `aevum_puts` and `aevum_set_attr`, the device addresses and the event type numbers |
| `kernel/seq_abi.h` | Not installed | The sequencer calls, a private interface between the kernel and the device libraries |

`kernel.h` is plain C, so C and HolyC32 programs both include it. The specs write signatures with the HolyC32 type names of [HolyC32 v1](../../spec/lang/holyc32-v1.md#types), and so do the tables below:

| HolyC32 | C | Size |
| --- | --- | --- |
| `U0` | `void` | none |
| `U8`, `I8` | `uint8_t`, `int8_t` | 1 byte |
| `U32`, `I32` | `uint32_t`, `int32_t` | 4 bytes |
| `Bool` | `bool` | 1 byte, passed as a word |
| `U8 *path`, `name`, `args` | `const char *` | A NUL-terminated string |
| `U8 *buf` | `uint8_t *` | A byte buffer |

`CC` searches `/SYS/INCLUDE` after its `-I` directories, so `#include <kernel.h>` works on the machine as on the host ([CC.TXT](../../system/help/CC.TXT)).

### The export table, slots and shims

`kernel/exports.c` lists every export in a fixed order, and `kernel/profile_exports.h` adds nine entries in the middle. `aevumcc` always defines `__AEVUM_PROFILE__`, so the profile entries are always present and the table always has 130 entries. Entry *i* is service number *i*, and its call address is `00002000 + 8·i` in every program. So `Print`, entry 0, is at `00002000`, and `FileRead`, entry 14, is at `00002070`. There is no second numbering.

What sits at that address depends on how the program runs:

| Caller | At `00002000 + 8·i` | What the call costs |
| --- | --- | --- |
| A protected program, the normal case | Slot *i*: a NOP and a long JMP to stub *i* at `00003000 + 16·i`. The stub pushes *i* with a long LIT and executes `SYSCALL`, then `RET` (or `DROP; RET` for a `U0` export) | A user exit, the service, and a `RESUME` |
| The kernel's own tasks and a program started with `TASK_RUN_PRIVILEGED` | Shim *i*: a NOP, a long JMP header (the word `0x0EFE0043`) and the kernel function's address ([packed native v6](../../spec/abi/packed-native-v6.md#kernel-shims-and-audited-leaves)) | One JMP |

The slot and stub pages are the same for every process, mapped executable and read-only. Slots 0 to 255 have stubs, and a slot whose number is no export still enters the kernel and gets -12. Physical shims live in the kernel's shim block, whose symbol table holds 1,024 entries; a privileged program may export its own functions into it.

The order only grows. A new kernel version appends its calls, so no existing slot or shim moves. The `#` column below is the entry index.

### Binding at load time

1. `aevumcc` compiles a call to `FileRead` as a `CALL` whose target word is the undefined global symbol `FileRead`, with an `R_AEVUM_32` relocation on that word ([ELF objects v1](../../spec/abi/elf-v1.md#relocations)).
2. `ld` merges the program's objects and the C library `/SYS/LIB/LIBC.O`. It resolves every name that some object defines. A name that nobody defines stays undefined: it is a kernel import ([merged objects](../../spec/abi/elf-v1.md#merged-objects)).
3. `TaskRun` (or `TaskRunWith`, `TaskRunArgs`, `TaskRunPipe`) reads the object and makes a new protected process for it. The loader links the image for its virtual address and gives each undefined symbol the slot of the kernel export of that name, never a kernel address (`kernel/load.c`, `kernel/protected/image.c`). A privileged launch instead takes a code block from the page pool and binds each name to its physical shim.
4. A name that nobody exports fails the whole run with -10 (`KERR_UNRESOLVED`) and the console shows `TaskRun: unresolved symbol NAME`. A global function whose name is exported already fails with -2. Nothing runs half-linked.

The declaration in `kernel.h` names the kernel function, and the bound `CALL` goes to its slot. A protected program's own functions are not published in the symbol table. The string functions, `malloc`, `free`, `realloc`, `calloc`, `abs`, `exit` and `abort` are not kernel calls: they are the C library's, linked into every program, and `malloc` grows its heap with `PagesTake` ([the C library](../../spec/abi/elf-v1.md#the-c-library)). See [Pages only, and a libc in every program](../decisions.md#pages-only-and-a-libc-in-every-program) and [Programs are ELF objects linked by the kernel](../decisions.md#programs-are-elf-objects-linked-by-the-kernel).

A program that must also run where a call may be missing looks it up instead of importing it: `SymLookup("SoundDspVersion")` returns the call address or 0, and the program calls through a function pointer. For a protected caller it returns 0 for an export that protected programs may not call. The device libraries reach the sequencer calls this way.

### System calls from user mode

A protected program reaches the kernel only with `SYSCALL`, through the stubs ([kernel v16](../../spec/abi/kernel-v16.md#system-calls)). At the `SYSCALL` the service number is on top of the operand stack and the arguments lie below it, oldest deepest. The kernel consumes every live word and leaves exactly one, the result, then the program continues after the `SYSCALL`.

- **The exit.** `SYSCALL` leaves user mode into the process's own frame and the kernel's user exit vector, with interrupts off. A fast service (`TaskId`, `TimeMs`, `TimeEdges`, `GraphicsEpoch`, `GraphicsOwned`, `SceneLessee`, `ConChanged`, `GraphicsUploadOpen`), an empty `MsgReceive` poll, a few short graphics driver requests, an unknown or refused number and a wrong argument count are answered there, and the frame resumes at once.
- **Every other service** restarts the task's kernel side on its own stack slot with interrupts on. The service runs as the task, so it can block, sleep or be preempted like any kernel call, and then `RESUME`s the frame after the `SYSCALL`.
- **Pointers.** A service never follows a user pointer physically. It walks the process's page tables in software, checks every page the range covers (present, user, and writable for a copy-out) and copies in or out. A path is copied in and must fit 256 bytes. A file buffer is staged in kernel pages, so a write commits all of its bytes or none. A pointer into an untouched stack, heap or image page maps that page first. A bad pointer returns -14 and ends nothing.
- **Refused calls.** `DeviceFaultStrict`, `TrapGuardDevice` and `TrapTakeV2` (55 to 57) are refused with -13. Every other export is a service. The wrappers live in `kernel/protected/services*.c`, `files.c` and `vxd_dma.c`.

Device registers are reached differently: no device page is mapped for a protected program, so a device load or store traps, and a trapped-device driver performs it on the real register when the caller holds the device's claim ([boot-and-kernel.md](boot-and-kernel.md#trapped-devices-and-driver-requests)). Work that would take many trapped accesses goes through `DriverRequest` ([below](#driver-requests)).

### Calling convention

Kernel functions are ordinary C compiled by `aevumcc`, so a kernel call follows the [C and HolyC32 calling convention for native ISA v7](../../spec/abi/c-calling-v7.md):

- The CPU keeps operands in 64 private registers. The caller saves any values it needs after the call (with `SAVE`, or in frame slots), then pushes the arguments.
- A call with at most 16 argument words passes them in source order in the operand registers. A variadic call, such as `Print`, passes one pointer to an argument block in the caller's frame.
- The slot's JMP and the stub touch no argument, so the kernel function sees exactly the words the caller pushed. The stub adds the service number on top, which the kernel consumes.
- The callee consumes its inputs and leaves one word for a scalar result, none for `U0`. A returned pointer is one word too.
- A call that blocks (a file call, `TaskWait`, `GetEvent`, `MsgReceive` with wait) lets other tasks run. The calling task resumes with its own interrupt state.

### Errors

A call that fails returns a negative code. `kernel.h` defines them:

| Code | Name | Meaning |
| ---: | --- | --- |
| -1 | `KERR_NOT_FOUND` | Not found, or not the owner |
| -2 | `KERR_EXISTS` | Already exists |
| -3 | `KERR_NO_SPACE` | No space, no free slot or no pool run |
| -4 | `KERR_INVALID` | Invalid argument, bad buffer, or not available on this machine |
| -5 | `KERR_IO` | Disk transfer failed |
| -6 | `KERR_BUSY` | Busy, held by another task, or a full queue |
| -7 | `KERR_TOO_MANY` | 64 tasks exist |
| -8 | `KERR_CORRUPT` | Corrupt disk data or object, or no disk mounted |
| -9 | `KERR_NOT_PROGRAM` | The file is not a program object |
| -10 | `KERR_UNRESOLVED` | An import nobody exports, or a call through a withdrawn shim |
| -11 | `KERR_BAD_RUN` | Only an exit code: the task gave back a page run it did not take |
| -12 | `KERR_NO_SERVICE` | The service number is no kernel export, or a driver request names no driver or operation |
| -13 | `KERR_REFUSED` | The export exists but protected programs may not call it, or the caller lacks the claim it needs |
| -14 | `KERR_FAULT` | A pointer argument is not mapped user memory with the access the call needs |

Some codes are also exit codes. A trap or an unrepaired fault and `TaskKill` end a task with -1, misuse of `ProgramLock` with -4, a bad `PagesGive` in a privileged program with -11, and a call through a shim whose program has ended with -10. None of -12, -13 and -14 ever ends the caller.

### Rules that hold for every call

- **Buffers.** From a protected program a pointer is a virtual address in its own space, checked as [above](#system-calls-from-user-mode); a bad one returns -14. From a privileged task a pointer must name RAM, and a bad one returns -4. Either way a failed check writes nothing, and the kernel never touches the device range for a caller.
- **Separate address spaces.** Each program sees only its own image, stacks, heap, arguments and the views the kernel maps for it. Ownership of devices, consoles, ports and shared memory is checked by task id and handle. The kernel takes the caller's identity from the scheduler, never from user memory.
- **The idle task never blocks.** Calls that would sleep return at once or return -4 from it.
- **The program lock.** `ProgramLock` is recursive to 16 levels and serialises a program's threads. A contender sleeps while the holder runs.
- **Task end.** However a task ends (exit, `TaskKill` or a trap), the kernel releases its page runs, consoles, ports, shared-memory references, pipes and device claims. A program's exported functions are withdrawn, and its threads end with it.

## The calls

Each table gives the entry index, the name, the signature, what the call does, its results, and the spec version that added it. Where a later version changed a call, the meaning given is the current one.

### Console text

These write at the cursor of the calling task's [virtual console](../decisions.md#virtual-consoles-are-the-only-console-model-owner), or to its pipe when the task's output is a pipe. Interrupts are off only for short runs of at most 32 characters. Positions are a column x and a row y from 0, 0 at the top left.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 0 | `Print` | `I32 Print(U8 *fmt, ...)` | Formats and writes text, as `printf` does | Characters written | [v1](../../spec/abi/kernel-v1.md#exports) |
| 1 | `aevum_print` | `I32 aevum_print(U8 *fmt, ...)` | Same as `Print` | Characters written | [v1](../../spec/abi/kernel-v1.md#exports) |
| 2 | `aevum_vprint` | `I32 aevum_vprint(U8 *fmt, va_list ap)` | `Print` with a `va_list` | Characters written | [v1](../../spec/abi/kernel-v1.md#exports) |
| 3 | `aevum_putc` | `U0 aevum_putc(I32 c)` | Writes one character; newline, return, tab and backspace move the cursor | none | [v1](../../spec/abi/kernel-v1.md#exports) |
| 4 | `aevum_puts` | `U0 aevum_puts(U8 *s)` | Writes a string, adding no newline | none | [v1](../../spec/abi/kernel-v1.md#exports) |
| 5 | `aevum_set_attr` | `U0 aevum_set_attr(U8 attr)` | Sets the attribute byte for later output | none | [v1](../../spec/abi/kernel-v1.md#exports) |
| 38 | `ConGoto` | `U0 ConGoto(I32 x, I32 y)` | Moves the cursor; off the grid changes nothing | none | [v1](../../spec/abi/kernel-v1.md#console-output) |
| 39 | `ConClear` | `U0 ConClear()` | Blanks the grid with the current attribute, cursor to 0, 0 | none | [v1](../../spec/abi/kernel-v1.md#console-output) |
| 40 | `ConPutAt` | `U0 ConPutAt(I32 x, I32 y, U8 ch, U8 attr)` | Writes one CP437 cell without moving the cursor | none | [v1](../../spec/abi/kernel-v1.md#console-output) |
| 41 | `ConSize` | `U0 ConSize(I32 *w, I32 *h)` | Stores the console's width and height | none | [v1](../../spec/abi/kernel-v1.md#console-output) |
| 64 | `ConWhere` | `I32 ConWhere(I32 *x, I32 *y)` | Stores the caller's cursor position | 0, -4 | [v5](../../spec/abi/kernel-v5.md#conwhere) |

### Virtual consoles

A console is a grid of cells (CP437 byte and attribute byte), at most 128 × 64, with its own cursor, input queue, foreground task and change counter. Ids are 1 to 64, and console 1 is the system console, which no task owns. A console belongs to the task that made it and is freed when that task ends. A pixel console adds a surface of one palette byte per pixel. The GUI draws its panes from these calls. See [kernel v5](../../spec/abi/kernel-v5.md#virtual-consoles) and [kernel v6](../../spec/abi/kernel-v6.md#pixel-consoles).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 65 | `ConCreate` | `I32 ConCreate(I32 w, I32 h)` | Makes a blank console owned by the caller; 0 for a side takes 80 or 30 | Id, -3, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 66 | `ConFree` | `I32 ConFree(I32 id)` | Frees a console the caller made; its tasks move to the system console | 0, -1, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 67 | `ConChildren` | `I32 ConChildren(I32 id)` | Picks the console for tasks the caller starts from now on; 0 for its own | 0, -1, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 68 | `ConCells` | `I32 ConCells(I32 id, U8 *buf, U32 len)` | Copies any console's grid, row by row | Grid size in bytes, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 69 | `ConChanged` | `U32 ConChanged(I32 id)` | The console's change counter; compare for inequality only | Counter, 0 for no console | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 70 | `ConPush` | `I32 ConPush(I32 id, U32 event)` | Queues a key, pointer or character event on a console | 0, -1, -3, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 71 | `ConShow` | `I32 ConShow(I32 id)` | Makes the console the one on the text screen | 0, -1, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 72 | `ConPointer` | `I32 ConPointer(I32 id, I32 on)` | Opts the console in to pointer events, or out with 0 | 0, -1, -4 | [v5](../../spec/abi/kernel-v5.md#the-console-calls) |
| 93 | `ConResize` | `I32 ConResize(I32 id, I32 w, I32 h)` | Resizes a console the caller made, keeping its bottom rows, and queues a type-8 event | 0, -1, -3, -4, -6 | [v6](../../spec/abi/kernel-v6.md#console-size-and-cursor) |
| 94 | `ConCursor` | `I32 ConCursor(I32 id, I32 *x, I32 *y)` | Reads any console's cursor | 0, -4 | [v6](../../spec/abi/kernel-v6.md#console-size-and-cursor) |
| 107 | `ConRows` | `I32 ConRows(I32 id, U8 *buf, U32 len, ConRowsInfo *info)` | Copies only the rows written since `info->since` | Grid size in bytes, -4 | [v6](../../spec/abi/kernel-v6.md#reading-changed-rows) |
| 123 | `ConScrollback` | `ConHistory *ConScrollback(I32 id)` | Enables and maps 128 rows of history on a text console the caller owns | Read-only mapping, or NULL | [v12](../../spec/abi/kernel-v12.md) |
| 95 | `ConCreatePixels` | `I32 ConCreatePixels(I32 w, I32 h)` | Makes a pixel console with a zeroed surface; w a multiple of 4 up to 1024, h up to 768 | Id, -3, -4 | [v6](../../spec/abi/kernel-v6.md#pixel-consoles) |
| 96 | `ConSurface` | `I32 ConSurface(I32 id, U8 **pixels, I32 *w, I32 *h)` | Gives the surface to its owner and the tasks on it; id 0 is the caller's own console | 0, -1, -4 | [v6](../../spec/abi/kernel-v6.md#pixel-consoles) |
| 97 | `ConDamage` | `I32 ConDamage(I32 id, I32 x, I32 y, I32 w, I32 h)` | Merges a changed rectangle into the damage box | 0, -1, -4 | [v6](../../spec/abi/kernel-v6.md#pixel-consoles) |
| 98 | `ConDamageTake` | `I32 ConDamageTake(I32 id, I32 *rect)` | Owner only: reads x, y, w, h and clears the box | 1, 0 for none, -1, -4 | [v6](../../spec/abi/kernel-v6.md#pixel-consoles) |

### Input

Key, character and pointer events go to the shown console, and there to its one foreground task. Each console queues up to 256 events. An event word is `type << 24 | payload`: 1 key, 2 and 3 pointer, 4 to 6 controller (only while the foreground task owns graphics), 7 character, 8 resize, 9 graphics hand-over ([console events](../../spec/abi/kernel-v6.md#console-events)). Ctrl+Alt+F1 always shows the system console. The hardware side is in [Input](../hardware/devices.md#input).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 26 | `GetChar` | `I32 GetChar()` | Waits for the next character, skipping other events; reads a pipe when input is one | Code point, -1 at end of pipe, -4 in idle | [v1](../../spec/abi/kernel-v1.md#console-input) |
| 27 | `KeyAvail` | `Bool KeyAvail()` | Whether `GetChar` would return at once; drops key events ahead of it | True or false | [v1](../../spec/abi/kernel-v1.md#console-input) |
| 37 | `GetEvent` | `I32 GetEvent()` | Waits for the next event of any kind | Event word, -1 at end of pipe, -4 in idle | [v1](../../spec/abi/kernel-v1.md#console-input) |
| 45 | `EventAvail` | `Bool EventAvail()` | Whether `GetEvent` would return at once; drops nothing | True or false | [v1](../../spec/abi/kernel-v1.md#console-input) |
| 25 | `TaskForeground` | `I32 TaskForeground(I32 id)` | Makes task id the reader of the caller's console and empties its queue | 0, -1, -4 | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |

### Tasks

Up to 64 tasks run at three priorities: 0 system, 1 interactive, 2 background. Within a priority they take turns each 10 ms tick ([Preemptive tasks](../decisions.md#preemptive-tasks)). Task 0 is the idle task. A thread made by `TaskSpawnFn` belongs to its program: it shares the program's image, arguments and heap, has its own stacks, and ends with the program ([kernel v19](../../spec/abi/kernel-v19.md#threads)).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 6 | `TaskSpawnFn` | `I32 TaskSpawnFn(U0 (*fn)(), U8 *name, I32 priority, U32 heap_pages)` | Starts a thread of the caller's program running fn, which must lie in its text; priority 1 or 2 from a protected program; heap_pages is only a hint there | Task id, -3, -4, -7, -14 | [v1](../../spec/abi/kernel-v1.md#tasks-and-time), [v19](../../spec/abi/kernel-v19.md#threads) |
| 7 | `TaskExit` | `U0 TaskExit(I32 code)` | Ends the caller with code | Does not return | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 8 | `TaskKill` | `I32 TaskKill(I32 id)` | Ends a task with exit code -1; a task in a file call ends when the call completes. Refuses the idle task, the kernel task, the service's supervisor and kernel workers | 0, -1, -4 | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 9 | `TaskYield` | `U0 TaskYield()` | Lets other ready tasks of the same priority run | none | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 11 | `TaskWait` | `I32 TaskWait(I32 id)` | Waits for a task to end | Its exit code, -1, -4 | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 12 | `TaskId` | `I32 TaskId()` | The caller's id | Id | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 24 | `TaskInfo` | `I32 TaskInfo(I32 id, KTaskInfo *out)` | Copies one 64-byte task table entry: state, priority, name, heap, entry, exit code, parent. For a protected program the entry is 0 and the heap counts all its reserved virtual pages | 0, -1, -4, -14 | [v1](../../spec/abi/kernel-v1.md#task-table), [v19](../../spec/abi/kernel-v19.md#threads) |

### Programs and pipelines

A program is one ELF object file. These calls load and link it ([binding at load time](#binding-at-load-time)) and start it as a new task named after the file, in the caller's current directory, in a new protected address space of its own. A privileged caller can add `TASK_RUN_PRIVILEGED` (`0x100`) to the priority of `TaskRun` or `TaskRunWith` to start a program in supervisor mode instead; a protected caller cannot, and may start programs only at priorities 1 and 2. A text pipeline connects one task's output to another's input through a 1,024-byte stream. There are 16 streams.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 23 | `TaskRun` | `I32 TaskRun(U8 *path, I32 priority)` | Runs a program with no arguments and the default heap | Task id, or -1 to -10 but -6 | [v1](../../spec/abi/kernel-v1.md#programs) |
| 35 | `TaskRunWith` | `I32 TaskRunWith(U8 *path, U8 *args, I32 priority, U32 heap_pages)` | Runs a program with args split at spaces; heap is the larger of heap_pages (16 for 0) and the program's request | As `TaskRun` | [v1](../../spec/abi/kernel-v1.md#programs) |
| 88 | `TaskRunArgs` | `I32 TaskRunArgs(U8 *path, U8 *args, U32 length, I32 priority, I32 input, I32 output)` | Runs a program with packed NUL-separated arguments; nonzero endpoints bind pipes and wait for `PipeStart` | As `TaskRun` | [v5](../../spec/abi/kernel-v5.md#exports) |
| 36 | `TaskArgv` | `U8 **TaskArgv(I32 *argc)` | The caller's argv, mapped at `00340000` in a protected program; `main(argc, argv)` gets it through this. A thread gets no arguments | argv | [v1](../../spec/abi/kernel-v1.md#programs), [v19](../../spec/abi/kernel-v19.md#additional-mappings) |
| 82 | `PipeCreate` | `I32 PipeCreate()` | Reserves a stream for the caller | Handle, -3 | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 83 | `PipeClose` | `I32 PipeClose(I32 id)` | Releases a reservation, ending tasks still prepared on it | 0 or a negative code | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 84 | `TaskRunPipe` | `I32 TaskRunPipe(U8 *path, U8 *args, I32 input, I32 output)` | Prepares a program with pipe endpoints (0 is the console; at least one nonzero) | Task id or a `TaskRun` code | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 85 | `PipeStart` | `U0 PipeStart()` | Makes the caller's prepared pipeline tasks ready | none | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 86 | `PipeWait` | `I32 PipeWait(I32 id, Bool reader)` | Waits for the reader or writer task of a stream | Its exit code | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 87 | `PipeInput` | `Bool PipeInput()` | Whether the caller's input is a pipe | True or false | [v5](../../spec/abi/kernel-v5.md#text-pipelines) |
| 89 | `PipeToFile` | `I32 PipeToFile(I32 input, U8 *path, Bool append, Bool report_errors)` | Prepares a kernel reader that writes a stream to a file | 0 or a negative code | [v5](../../spec/abi/kernel-v5.md#file-output-streams) |
| 90 | `PipeOutput` | `I32 PipeOutput(I32 id)` | Sends the caller's own output to a stream it owns; 0 returns it to the console | 0, -4 | [v5](../../spec/abi/kernel-v5.md#file-output-streams) |
| 108 | `PipeOutputAttached` | `Bool PipeOutputAttached()` | Whether the caller's output goes to a pipe | True or false | [v8](../../spec/abi/kernel-v8.md#exports) |

### Files and directories

The file system is FAT v3 on the disks of the I/O adapter, one volume per mounted target: the system volume at `/`, and others at `/BOOT`, `/HOME` and `/DISK3` to `/DISK9` ([FAT v3](../../spec/disk/fat-v3.md), [kernel v20](../../spec/abi/kernel-v20.md#disk)). A path is absolute, or relative to the caller's current directory, and its first name picks the volume. A rename cannot cross volumes. Names are 1 to 40 printable bytes, found without regard to case. One task at a time uses the file system: a call sleeps while another runs, and the I/O adapter raises IRQ 3 at each step of a transfer ([Interrupt-driven sector I/O](../decisions.md#interrupt-driven-sector-io)). A call checks everything before it changes the disk, so a failed call changes nothing.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 14 | `FileRead` | `I32 FileRead(U8 *path, U8 *buf, U32 max)` | Copies up to max bytes from the start of a file | Whole file size (above max means short), or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 30 | `FileReadAt` | `I32 FileReadAt(U8 *path, U8 *buf, U32 max, U32 offset)` | Copies up to max bytes from offset | Whole file size, or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 15 | `FileWrite` | `I32 FileWrite(U8 *path, U8 *buf, U32 size)` | Creates a file or replaces its data | 0 or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 16 | `FileAppend` | `I32 FileAppend(U8 *path, U8 *buf, U32 size)` | Appends, creating a missing file | 0 or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 17 | `FileDelete` | `I32 FileDelete(U8 *path)` | Deletes a file or an empty directory | 0 or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 18 | `FileSize` | `I32 FileSize(U8 *path)` | A file's size | Size or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 33 | `FileStat` | `I32 FileStat(U8 *path, KFileStat *out)` | Size, change stamp and whether it is a directory | 0 or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 34 | `FileRename` | `I32 FileRename(U8 *from, U8 *to)` | Moves or renames a file or directory within one volume | 0, -2 if to exists, other codes | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 19 | `DirMake` | `I32 DirMake(U8 *path)` | Makes a directory | 0 or a negative code | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 20 | `DirList` | `I32 DirList(U8 *path, U8 *buf, U32 max)` | Writes one `NAME` or `NAME/` line per entry, then a NUL. Leaves out entries with damaged names | Entry count, -3 if it does not fit | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 21 | `DirChange` | `I32 DirChange(U8 *path)` | Sets the caller's current directory | 0, -1, -4, -8 | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |
| 22 | `DirCurrent` | `U8 *DirCurrent()` | The caller's current directory, such as `/SYS/BIN` | String | [v1](../../spec/abi/kernel-v1.md#files-and-directories) |

### Disk

There is no raw write. Every change goes through the file calls.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 48 | `DiskRead` | `I32 DiskRead(U32 target, U32 lba, U8 *buf)` | Copies one 512-byte sector of adapter target 0 to 9, or of the system volume for `DISK_ROOT` (`FFFFFFFF`), under the file-system lock, for checkers such as `FSCK` | 0, -1 for a target absent at boot, -4, -5, -8, -14 | [v2](../../spec/abi/kernel-v2.md#disk), [v20](../../spec/abi/kernel-v20.md#disk) |
| 92 | `DiskFree` | `U32 DiskFree()` | Free 512-byte data clusters | Count, 0 with no disk | [v6](../../spec/abi/kernel-v6.md#diskfree) |

### Memory

The kernel hands out only 4 KiB pages. For a protected program `PagesTake` reserves a run of virtual addresses from `40000000` up to `F0000000`, highest first, and each page gets a zeroed frame from the pool on first touch, so a reservation may exceed RAM ([kernel v18](../../spec/abi/kernel-v18.md#heap-and-libc)). A run belongs to the program, at most 64 runs per program, and its frames return to the pool when that program ends. The C library builds `malloc` on these calls. Shared memory carries bulk data between programs ([Message ports and shared memory](../decisions.md#message-ports-and-shared-memory)).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 46 | `PagesTake` | `U32 PagesTake(U32 pages)` | Reserves a run; with `PAGES_FOR_PAIRS` (`40000000`) or-ed in, from the pair window `00400000–007FFFFF`. A privileged task takes it from the high end of the pool | Base address, 0 on failure | [v2](../../spec/abi/kernel-v2.md#page-runs), [v18](../../spec/abi/kernel-v18.md#heap-and-libc), [v19](../../spec/abi/kernel-v19.md#additional-mappings) |
| 47 | `PagesGive` | `U0 PagesGive(U32 base)` | Gives a `PagesTake` run back. A protected program's other bases are ignored; in a privileged task a bad base ends the caller with -11 | none | [v2](../../spec/abi/kernel-v2.md#page-runs), [v18](../../spec/abi/kernel-v18.md#heap-and-libc) |
| 49 | `PagesTakeCode` | `U32 PagesTakeCode(U32 pages)` | A run for code a program generates. In a protected program the first fetch from a page seals it executable and read-only | Base address, 0 on failure | [v3](../../spec/abi/kernel-v3.md#page-and-pair-services), [v19](../../spec/abi/kernel-v19.md#additional-mappings) |
| 50 | `PairArenaConfigure` | `I32 PairArenaConfigure(U32 base)` | Binds the task's pair arena (Lisp conses) to one of its runs, or clears it with 0 | 0, -4, -6 | [v3](../../spec/abi/kernel-v3.md#page-and-pair-services) |
| 53 | `ProgramLock` | `U0 ProgramLock()` | Takes the C library's heap lock, nesting up to 16 levels | none | [v2](../../spec/abi/kernel-v2.md#program-lock) |
| 54 | `ProgramUnlock` | `U0 ProgramUnlock()` | Gives one level back; misuse ends the caller with -4 | none | [v2](../../spec/abi/kernel-v2.md#program-lock) |
| 42 | `MemInfo` | `I32 MemInfo(KMemInfo *out)` | Pool pages, used pages, largest free run, code pages, system heap bytes | 0, -4 | [v1](../../spec/abi/kernel-v1.md#memory-queries) |
| 43 | `TaskMem` | `I32 TaskMem(I32 id, KTaskMem *out)` | One task's first heap run, code block and stacks; a protected program may ask only for itself and gets virtual addresses | 0, -1, -4, -13 | [v1](../../spec/abi/kernel-v1.md#memory-queries), [v18](../../spec/abi/kernel-v18.md#heap-and-libc) |
| 119 | `ShmCreate` | `I32 ShmCreate(U32 bytes)` | Makes a zeroed shared buffer of 1 byte to 2 MiB; 32 at most | Handle, -3, -4, -6 | [v10](../../spec/abi/kernel-v10.md#shared-memory) |
| 120 | `ShmMap` | `U0 *ShmMap(I32 handle, U32 offset, U32 bytes)` | Maps a range of a buffer and holds a reference for the caller; in a protected program the view lies in `30000000–33FFFFFF` | Pointer, or NULL | [v10](../../spec/abi/kernel-v10.md#shared-memory), [v19](../../spec/abi/kernel-v19.md#additional-mappings) |
| 121 | `ShmClose` | `I32 ShmClose(I32 handle)` | Drops the caller's reference; the last one frees the pages | 0, -4 | [v10](../../spec/abi/kernel-v10.md#shared-memory) |

### Message ports

A port is a named or anonymous queue owned by one task. Each message is 64 bytes: sender, token, type, size and 48 bytes of data. The kernel fills in the sender and the reply token and never reads the payload. There are 20 ports of 8 messages each. A full queue returns -6 at once; nothing is dropped. See [kernel v10](../../spec/abi/kernel-v10.md#ports).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 113 | `PortCreate` | `I32 PortCreate(U8 *name)` | Makes a port owned by the caller; NULL for an anonymous one | Handle, -2, -3, -4 | [v10](../../spec/abi/kernel-v10.md#ports) |
| 114 | `PortFind` | `I32 PortFind(U8 *name)` | Looks up a named port | Handle, -1 | [v10](../../spec/abi/kernel-v10.md#ports) |
| 115 | `PortClose` | `I32 PortClose(I32 port)` | Closes a port, waking unanswered callers with -1 | 0, -4 | [v10](../../spec/abi/kernel-v10.md#ports) |
| 116 | `MsgSend` | `I32 MsgSend(I32 port, KMessage *request, KMessage *reply)` | Posts (reply NULL) or calls and sleeps until the reply | 0, -1, -4, -6 | [v10](../../spec/abi/kernel-v10.md#sending-and-receiving) |
| 117 | `MsgReceive` | `I32 MsgReceive(I32 port, KMessage *out, I32 wait)` | Takes the oldest message; `MSG_POLL` or `MSG_WAIT` | 0, -4, -6 for an empty poll | [v10](../../spec/abi/kernel-v10.md#sending-and-receiving) |
| 118 | `MsgReply` | `I32 MsgReply(U32 token, KMessage *reply)` | Answers one received call | 0, -4 | [v10](../../spec/abi/kernel-v10.md#sending-and-receiving) |

### Time and waiting

`TimeMs` advances by 10 on each Timer 0 tick. The edge clock is the machine timebase, one 64-bit count of 16 MHz edges since reset, which both timers step with. On the board it advances every second clock of the 32 MHz CPU, so guest time matches the reference emulator. The deadline calls run on Timer 1 ([Timers and the scheduling tick](../hardware/devices.md#timers-and-the-scheduling-tick)).

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 13 | `TimeMs` | `U32 TimeMs()` | Milliseconds since boot, in 10 ms steps, wrapping at 2^32 | Time | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 10 | `TaskSleep` | `U0 TaskSleep(U32 ms)` | Sleeps at least ms, rounded up to ticks; 0 yields | none | [v1](../../spec/abi/kernel-v1.md#tasks-and-time) |
| 58 | `TimeEdges` | `U32 TimeEdges()` | Low word of the edge clock | Count | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |
| 59 | `TimeEdges64` | `I32 TimeEdges64(U32 *hi, U32 *lo)` | Both words of one sample | 0, -4 | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |
| 60 | `SleepEdges` | `I32 SleepEdges(U32 edges)` | Sleeps at least edges clock edges | 0, -4 above `7FFFFFFF` | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |
| 61 | `SleepUntil` | `I32 SleepUntil(U32 deadline)` | Sleeps until the low clock word reaches deadline | 0, -4 | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |
| 62 | `WaitFrame` | `U32 WaitFrame()` | Sleeps until the next vertical blank | Frame counter | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |

### Graphics ownership and hand-over

One task at a time owns the graphics device. The kernel's graphics driver passes a protected program's register accesses only while it holds the claim. The kernel saves the display controls when a task first claims, and restores them when the owner ends, however it ends. The owner can lend its single raster once to a full-screen program, which gives it back with `GraphicsReturn`; the owner then repaints from RAM ([Graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff), [Ownership](../hardware/graphics.md#ownership)). A program normally reaches these calls through LIBGFX or LIBG2, not directly.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 32 | `GraphicsAcquire` | `I32 GraphicsAcquire()` | Claims graphics, or takes an offered raster | 0, -4 in idle, -6 if held | [v1](../../spec/abi/kernel-v1.md#graphics-device-ownership) |
| 109 | `GraphicsEpoch` | `U32 GraphicsEpoch()` | Owner changes since boot; recheck after any wait | Count | [v9](../../spec/abi/kernel-v9.md#exports) |
| 110 | `GraphicsOwned` | `I32 GraphicsOwned()` | Whether the caller owns graphics now | 1 or 0 | [v9](../../spec/abi/kernel-v9.md#exports) |
| 111 | `GraphicsWait` | `U32 GraphicsWait(U32 published)` | Sleeps until the published-frame counter differs from published, or the epoch changes | Counter | [v9](../../spec/abi/kernel-v9.md#graphicswait) |
| 112 | `GraphicsRestores` | `I32 GraphicsRestores(I32 on)` | The owner declares that it rebuilds its own state after losing the device | 0, -1, -4 | [v9](../../spec/abi/kernel-v9.md#exports) |
| 125 | `GraphicsYieldOnAcquire` | `I32 GraphicsYieldOnAcquire(I32 on)` | Offers the owner's raster to the next `GraphicsAcquire`, once; needs `GraphicsRestores(1)` | 0, -1, -4 | [v14](../../spec/abi/kernel-v14.md) |
| 122 | `GraphicsReturn` | `I32 GraphicsReturn()` | A borrower gives the raster back and keeps running | 0, -1 | [v11](../../spec/abi/kernel-v11.md) |
| 100 | `GraphicsLend` | `I32 GraphicsLend(I32 on)` | Compatibility profiles: lets a borrower take the screen under a hold key | -4 for 1 on V2, 0, -1 | [v6](../../spec/abi/kernel-v6.md#lending-the-screen) |
| 101 | `GraphicsResume` | `I32 GraphicsResume(I32 task)` | Restores a held borrower; V2 has no held borrower | 0, -4, -5, -6 | [v6](../../spec/abi/kernel-v6.md#graphicsresume) |
| 102 | `SceneLease` | `I32 SceneLease(I32 task)` | Compatibility profiles: lends the scene engine | -4 on V2 | [v6](../../spec/abi/kernel-v6.md#the-scene-lease) |
| 103 | `SceneReturn` | `I32 SceneReturn()` | Gives a scene lease back | 0 or a negative code | [v6](../../spec/abi/kernel-v6.md#the-scene-lease) |
| 104 | `SceneLessee` | `I32 SceneLessee()` | The lessee's id | Id, or 0 (always 0 on V2) | [v6](../../spec/abi/kernel-v6.md#the-scene-lease) |
| 73 | `BlitWait` | `I32 BlitWait()` | Waits until the graphics device is quiet: on V2, frame, commit and upload idle ([v9](../../spec/abi/kernel-v9.md#blitwait)) | 0, -6 after 64 blanks | [v6](../../spec/abi/kernel-v6.md#blitwait) |
| 99 | `PaletteSet` | `I32 PaletteSet(I32 index, U32 rgb)` | Writes a raster palette entry; 0 to 15 only for the owner | 0, -1, -4 | [v6](../../spec/abi/kernel-v6.md#paletteset) |
| 126 | `GraphicsCommit` | `U32 GraphicsCommit()` | Writes COMMIT through the kernel's page tracker; call with interrupts off. A protected caller needs the graphics claim | The COMMIT_SEQ read after it, 0 on V1, -13 | [v15](../../spec/abi/kernel-v15.md) |
| 127 | `GraphicsUploadOpen` | `U32 GraphicsUploadOpen(U32 vram, U32 bytes)` | Writes one upload OPEN, or refuses when a live set holds a page of the range | 0 to 4 (4: locked), 3 on V1, -13 | [v15](../../spec/abi/kernel-v15.md) |
| 128 | `GraphicsLocks` | `I32 GraphicsLocks(U32 shadow, U32 *stats)` | Copies the tracker's eight counters and sets shadow mode; from user mode only for the owner | 0, -13 | [v15](../../spec/abi/kernel-v15.md#the-page-tracker) |

A hand-over queues a type-9 event on the lender's console: `0900xx01` lent and `0900xx03` returned, with the borrower's id in `xx`. Events can be dropped, so the lender checks `GraphicsEpoch` and `GraphicsOwned` as well.

LIBGFX and LIBG2 make every COMMIT and every upload OPEN through `GraphicsCommit` and `GraphicsUploadOpen`. The kernel tracks which 64 KiB VRAM pages each committed set holds, and an upload never opens over a page in use. When the device reports LOST, the kernel acknowledges it, empties the tracker and raises the epoch once.

### Sound

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 31 | `SoundAcquire` | `I32 SoundAcquire()` | Claims the PCM voices and synth together; the sound driver passes register accesses only for the owner | 0, -4 in idle, -6 if held or still going quiet | [v1](../../spec/abi/kernel-v1.md#sound-device-ownership) |
| 63 | `SoundWait` | `I32 SoundWait(U32 mask)` | Sleeps until a selected voice ends, and clears those bits | Bits, -4, -6 without the claim | [v4](../../spec/abi/kernel-v4.md#clock-and-device-wait-exports) |
| 124 | `SoundDspVersion` | `U32 SoundDspVersion()` | The synth DSP's device ID cached at boot, no claim needed | `44535002`, `44535001` or 0 | [v13](../../spec/abi/kernel-v13.md) |

When the owner ends, the kernel stops PCM, disables the filter and puts the synth into QUIET. The hardware is in [Sound](../hardware/sound.md).

### Sequencer jobs

The sequencer calls hand a list of device jobs to the kernel, which copies and checks it and runs it on one of four sequencer channels ([kernel v7](../../spec/abi/kernel-v7.md)). For a protected program the kernel copies the configuration, list and descriptors in, translates its DATA offsets and maps only the job's private data at `00800000` plus 1 MiB per channel ([kernel v17](../../spec/abi/kernel-v17.md#sequencer-jobs)). They live in the private `kernel/seq_abi.h`, and libraries find them with `SymLookup`. The V2 board's list ports do not implement this protocol, so there a valid open returns -6.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 74 | `SeqOpen` | `I32 SeqOpen(SeqConfig *config)` | Checks and copies a job and starts its channel | Handle, -1, -3, -4, -6 | [v7](../../spec/abi/kernel-v7.md) |
| 75 | `SeqClose` | `I32 SeqClose(U32 handle)` | Revokes the job and stops its channel | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 76 | `SeqStatus` | `I32 SeqStatus(U32 handle, SeqStatusInfo *out)` | Copies the job's status | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 77 | `SeqWait` | `I32 SeqWait(U32 handle, U32 mask, U32 timeout_ms, SeqStatusInfo *out)` | Waits for matching events and consumes them | 0, 1 on timeout, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 78 | `SeqData` | `I32 SeqData(U32 handle, U32 *base, U32 *bytes)` | The job's writable data range | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 79 | `SeqPublish` | `I32 SeqPublish(U32 handle, U32 tail)` | Publishes a PCM stream tail | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 80 | `SeqFinish` | `I32 SeqFinish(U32 handle)` | Seals the PCM stream | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 91 | `SeqStopStatus` | `I32 SeqStopStatus(U32 handle, SeqStatusInfo *out)` | Stops a sample-batch job and returns its final status | 0, -4 | [v7](../../spec/abi/kernel-v7.md) |
| 105 | `SeqPrepareGraphics` | `I32 SeqPrepareGraphics(SeqConfig *config, U0 *source)` | Reserves a graphics job and copies its data without starting it | Handle or a negative code | [v7](../../spec/abi/kernel-v7.md) |
| 106 | `SeqStartGraphics` | `I32 SeqStartGraphics(U32 handle)` | Starts a prepared graphics job | 0, -4, -6 | [v7](../../spec/abi/kernel-v7.md) |

### Driver requests

`DriverRequest` asks a kernel driver to do device work that would otherwise take many trapped accesses, or that needs a check only the kernel can make ([ADR 0076](../../archive/adr/0076-driver-requests.md), [kernel v17](../../spec/abi/kernel-v17.md#graphics), [kernel v19](../../spec/abi/kernel-v19.md#device-requests-and-shared-views)). The driver and operation numbers are in `kernel/include/driver_ops.h`. The libraries make these calls; a program rarely does.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 129 | `DriverRequest` | `I32 DriverRequest(U32 driver, U32 op, U32 a, U32 b, U32 c)` | Runs operation op of a driver with three argument words | Per operation; -12 for an unknown driver or operation, -13 without the claim, -14 for a bad pointer | [v17](../../spec/abi/kernel-v17.md#graphics) |

| Driver | Operations |
| --- | --- |
| 1 Graphics | 0 `PROBE` (1 for a protected caller, 0 for a privileged one), 1 `UPLOAD`, 2 `RESULT`, 3 `DOWNLOAD`, 4 `SESSION`, 5 `PATCH`, 6 `ROUTE`, 7 to 9 glyph column, paint and read, 10 `DESKTOP_RGB`, 11 `FENCE`, 12 `SPRITE`, 13 `GATES`, 14 `PUSH`, 15 `POLL`, 16 `TAKE`, 17 `SUBMIT`, 18 `GLYPH_ROWS`, 19 `SETTLE`, 20 `RAW`, 21 `BANK`. All but `PROBE` and `DESKTOP_RGB` need the graphics claim |
| 2 Sound | 0 `STEP`, a legacy synth voice's frequency, volume and gate; 1 `NOTE`, a whole voice set and gated in one critical section. Both need the sound claim |
| 3 Sequencer | 0 `STATE`, a job's low status byte without consuming its events |
| 4 Input | 0 `IDLE_EDGE`, a `TimeEdges` sample when the caller has no pending console input |

### Traps and device refusals

A trap normally ends the task with a crash record, and the system runs on. `TrapGuard` and `TrapTake` let a runtime such as the Lisp world recover from one expected fault at an exact PC, in a protected program too. The device-refusal calls choose how a refused device access is reported to a privileged task: flagged (the default) or strict, which traps ([Flagged and strict refusal modes](../hardware/devices.md#flagged-and-strict-refusal-modes)). Protected programs may not call them: a refused trapped access ends a protected program.

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 51 | `TrapGuard` | `I32 TrapGuard(KTrapGuard *guard)` | Arms a one-shot recovery for one PC and reason mask; NULL disarms | 0, -4, -6 | [v3](../../spec/abi/kernel-v3.md#trap-guard) |
| 52 | `TrapTake` | `I32 TrapTake(KTrapResult *out)` | Copies and consumes the recovered trap record | 0, -1 none, -4 | [v3](../../spec/abi/kernel-v3.md#trap-guard) |
| 55 | `DeviceFaultStrict` | `I32 DeviceFaultStrict(U32 strict)` | Selects flagged (0) or strict (1) refusals for the caller; privileged only | Previous mode, -4, -13 | [v4](../../spec/abi/kernel-v4.md#exports) |
| 56 | `TrapGuardDevice` | `I32 TrapGuardDevice(KDeviceTrapGuard *guard)` | Arms recovery from one strict device refusal; privileged only | 0, -4, -6, -13 | [v4](../../spec/abi/kernel-v4.md#exports) |
| 57 | `TrapTakeV2` | `I32 TrapTakeV2(KTrapResultV2 *out)` | `TrapTake` plus the exact refusal cause; privileged only | 0, -1, -4, -13 | [v4](../../spec/abi/kernel-v4.md#exports) |

### System information and symbols

| # | Call | Signature | Meaning | Returns | Since |
| ---: | --- | --- | --- | --- | --- |
| 81 | `KernelRelease` | `U8 *KernelRelease()` | The release string, `major.minor.patch+build` | String | [v5](../../spec/abi/kernel-v5.md#exports) |
| 44 | `SessionPath` | `U8 *SessionPath()` | The session program that `/SYS/BOOT.CFG` names | String | [v1](../../spec/abi/kernel-v1.md#session) |
| 28 | `SymLookup` | `U32 SymLookup(U8 *name)` | The call address of an exported name; for a protected caller only a callable export's slot | Address, or 0 | [v1](../../spec/abi/kernel-v1.md#symbol-calls), [v19](../../spec/abi/kernel-v19.md#shell-monitor) |
| 29 | `SymName` | `U8 *SymName(U32 address, U32 *offset)` | The symbol an address belongs to, and the offset into it; for a protected caller only a slot, with the name copied to `00310004` in the caller's read-only page | Name, or NULL | [v1](../../spec/abi/kernel-v1.md#symbol-calls), [v19](../../spec/abi/kernel-v19.md#shell-monitor) |

## Planned

- **A new file system.** FAT v3 will be replaced by an ext2-like file system under its own spec. The file calls above are expected to keep their names.

## Where it lives

| What | Path |
| --- | --- |
| Kernel ABI specs, deltas v1 to v20 | `spec/abi/kernel-v1.md` … `spec/abi/kernel-v20.md` |
| Object format, ld and the C library | `spec/abi/elf-v1.md` |
| Calling convention | `spec/abi/c-calling-v7.md` |
| Shim layout | `spec/abi/packed-native-v6.md` |
| Export table | `kernel/exports.c`, `kernel/profile_exports.h` |
| System calls, slots and stubs, services | `kernel/protected/syscall.c`, `kernel/protected/image.c`, `kernel/protected/services*.c`, `kernel/protected/uaccess.c` |
| Driver requests | `kernel/driver_request.c`, `kernel/include/driver_ops.h`, `kernel/protected/vxd_*.c` |
| Program-facing header | `kernel/include/kernel.h` |
| Console exports header | `compiler/runtime/include/aevum.h` |
| Sequencer header | `kernel/seq_abi.h` |
| Symbol table and shims | `kernel/symbols.c` |
| Program loader and relocation | `kernel/load.c`, `kernel/elf.c`, `kernel/reloc.c`, `kernel/protected/process.c` |
| Linker | `tools/ld/` |
| C library start-up | `compiler/runtime/libc_start.c` |
| Kernel unit tests | `kernel/test/symbols_test.c`, `kernel/test/load_test.c`, `kernel/test/ipc_test.c` |
| Integration tests | `tests/integration/kernel/symbols.sh`, `tests/integration/kernel/cc_ld.sh`, `tests/integration/kernel/console_api.sh` |
| On-machine help | `system/help/CC.TXT`, `system/help/LD.TXT` |

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
