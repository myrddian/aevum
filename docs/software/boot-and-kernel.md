<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Boot and the kernel

The ÆVUM kernel is a small preemptive multitasking kernel written in C and compiled by `cons32cc`. It owns the CPU's single interrupt line, the timers, the disk, console input and the ownership of graphics and sound. It runs up to 64 tasks in one shared address space, loads programs as ELF objects and links them itself, and hands each program pages of RAM that the program's own C library turns into a heap. The kernel does not use the MMU. Everything above it, the shell, the object desktop, the Lisp world and the tools, is ordinary programs. This page explains how the machine gets from power-on to a shell prompt and how the kernel then runs tasks, memory, consoles, files and programs. For the call-by-call reference see [kernel-api.md](kernel-api.md).

## From power-on to the shell prompt

Starting takes four stages: the microcode, a boot stage at address 0, the kernel's own start, and the session program that the kernel supervises.

![Power-on to shell prompt in four stages: the host or MiSTer menu loads microcode and the native image, reset microcode sets the default stacks and jumps to address 0, the boot stage validates and relocates the kernel object to the top of RAM, the kernel prepares memory, tasks, traps and the disk and starts the scheduler, and the kernel task reads BOOT.CFG and runs the session program, normally SHELL or GUI](../diagrams/boot-sequence.svg)

### 1. Loading the images

Two images must be in place before the CPU runs:

| Image | Format | What it is |
| --- | --- | --- |
| Microcode | C32U, version 4 header | The control store and dispatch table that define the native instruction set ([format v4](../../spec/microcode/format-v4.md)) |
| Native image | C32N, version 7 header | `build/kernel.c32n`: the boot stage with the whole kernel object embedded in it, loaded at address 0 |

The reference emulator carries the microcode built in and loads the native image into RAM from the command line, for example `build/cons32-desktop --disk build/desktop-v2.img build/kernel.c32n`. On the MiSTer board you mount the disk image, load `Kernel.c3n`, then load the microcode last. The CPU starts as soon as a valid microcode image is accepted ([mister.md](../hardware/mister.md#reset-and-start-up)).

The 128 KiB ROM at `FFFE0000` takes no part in starting the kernel. No boot ROM reads code from the disk.

### 2. Reset microcode

Micro-address 0 is the reset vector ([cpu.md](../hardware/cpu.md#vectors)). The shipped microcode reads `RAM_SIZE` (call it `T`), sets the default stacks in the top 2 MiB of RAM (data stack from `T − 2 MiB` to `T − 1 MiB`, return stack from `T − 1 MiB` to `T`) and jumps to native code at address 0. See `microcode/native/init-read-ram.uasm` and `init-ram-layout.uasm`.

### 3. The boot stage

`boot/stage.c` is a small C program compiled into the C32N image. It carries the kernel as one relocatable ELF object, generated into `build/kernel_object.c` by `scripts/words2c.sh`. It:

1. Starts the startup text console and prints `boot: validating kernel image`.
2. Parses the kernel object with the same ELF checker the kernel uses for programs (`kernel/elf.c`).
3. Rejects any import other than the five layout names (`__kernel_start`, `__bss_start`, `__bss_end`, `__heap_start`, `__heap_end`).
4. Places the kernel just below the stack slots: text, data and BSS, then a 1 MiB system heap, rounded up to whole 4 KiB pages.
5. Relocates the object there (`kernel/reloc.c`) and calls its entry.

Any failure prints `boot:` and a reason and halts with `424F4F54` ("BOOT") on top of the stack. The kernel's size does not depend on `T`, so the kernel always starts the same distance below the top of RAM.

### 4. The kernel's start

`_start` in `kernel/boot.c` runs on the default stacks just long enough to:

- clear the info block's magic word, so a stale block from an earlier run is never trusted;
- fill the null page with `FFFFFFFF`, so a call through a NULL function pointer traps;
- compute the 64 stack slots from `T` and switch onto slot 0.

From there `boot()` continues as task 0, the idle task. It runs with interrupts off and:

1. hands the system heap to the runtime allocator and empties the page pool;
2. creates the system console and the text palette;
3. makes the task table, with itself as task 0, `idle`;
4. prints the banner `CONS-32 kernel MAJOR.MINOR.PATCH+BUILD` and the memory sizes;
5. builds the symbol table and its shims, writes the info block and installs the trap handler;
6. mounts the disk (below);
7. enables console input, starts Timer 0 and the other interrupt sources, and turns interrupts on (`sched_start`);
8. spawns task 1, `kernel`, at system priority to run `KernelMain`, and yields to it.

The idle task then loops for ever: it finishes any console repaint that is due, resumes the input drain if it paused, and otherwise parks the CPU with `WAITIRQ` until the next interrupt ([WAITIRQ](../decisions.md#waitirq)).

A typical boot log on the system console:

```
boot: validating kernel image
boot: native ISA 7, 16 MiB RAM, kernel ELF <bytes> bytes
boot: relocating kernel to <address>
boot: transferring control to kernel
CONS-32 kernel <release>
boot: memory and tasks ready (16 MiB RAM)
boot: page pool <n> KiB, kernel heap <n> KiB
boot: <n> kernel exports, debugger info and traps ready
boot: mounting FAT-simple disk
boot: FAT-simple mounted (65536 sectors)
boot: starting scheduler and console input
boot: starting session
boot: launching /BIN/SHELL
```

### Mounting the disk

The kernel mounts the FAT-simple v3 file system on the 32 MiB disk. A medium that is missing, not v3 or has an impossible layout is reported as `disk: not mounted, error N` with the boot-block field that failed. The kernel still boots, and every file call then returns the mount's error. The on-disk format and the controller are described in [devices.md](../hardware/devices.md#disk-controller) and [devices.md: FAT v3](../hardware/devices.md#fat-v3).

### BOOT.CFG and the session

Task 1 runs `kernel_run_session` (`kernel/session.c`). It reads the first 512 bytes of `/SYS/BOOT.CFG`, a text file of `KEY=VALUE` lines. The kernel reads only the first line that begins `SESSION=`. Other keys belong to the session program; the GUI, for example, reads `USER=`, `THEME=` and `DESKTOP=` ([GUI.TXT](../../system/help/GUI.TXT)).

| Disk image | `BOOT.CFG` | Session |
| --- | --- | --- |
| `build/shell.img` | `SESSION=/BIN/SHELL` | The command shell on the system console |
| `build/desktop-v2.img`, `build/default.img` | `SESSION=/BIN/GUI`, `USER=USER`, `THEME=FRIENDLY`, `DESKTOP=ON` | The V2 object desktop |

The kernel task then **supervises** the session program (`kernel/shell.c`):

- It runs the program with `TaskRun` at interactive priority, named for its file, and makes it the *home task* of console input, so it gets the keyboard back whenever a program it started ends.
- When the program ends it runs it again. A program that ended within one second is restarted only after a one-second pause. After five such quick ends in a row, supervision gives up.
- A run that fails because 64 tasks exist (-7) or the pool is full (-3) is retried every second.

If `BOOT.CFG` is missing, names nothing, or the named session cannot start or keeps failing, one line says why and `/BIN/SHELL` runs instead. SHELL is the lowest point of access. If even SHELL cannot run, the kernel prints the reason and leaves the machine to the idle task. `SessionPath()` tells a program which session was booted. See [Sessions and SHELL](../decisions.md#sessions-and-shell).

## Tasks and the scheduler

A task is a thread of execution with its own stacks, console, current directory and exit code. All tasks share one physical address space. Task *i* has control block *i*, task table entry *i* and stack slot *i*, so there are at most 64 tasks, including the idle task. See [Preemptive tasks](../decisions.md#preemptive-tasks).

![Tasks on three priority ready queues and a sleep list feed the scheduler; Timer 0 and device interrupts enter one interrupt handler, which wakes sleepers and blocked tasks onto the ready queues and asks the scheduler to switch; a task in a file call holds the file-system lock and blocks on the disk until IRQ 3 wakes it](../diagrams/kernel-tasks.svg)

### Task states

| State | Value | Meaning |
| --- | --- | --- |
| `TASK_FREE` | 0 | The slot is unused. It keeps the last task's name and exit code until the id is reused |
| `TASK_READY` | 1 | On a ready queue, waiting for the CPU |
| `TASK_RUNNING` | 2 | The task on the CPU |
| `TASK_BLOCKED` | 3 | Waiting for an event: a disk sector, a key, another task's end, a message, a frame |
| `TASK_SLEEPING` | 4 | On the sleep list until a tick |
| `TASK_HELD` | 5 | Stopped by the screen-lending hold key. Only the compatibility graphics profiles use it |

Ids are handed out in turn, so a waiter that arrives after a task ended still finds its exit code. `TaskInfo` copies a 64-byte table entry: id, state, priority, name, heap pages, entry address, exit code and parent.

### Priorities and time slices

| Priority | Value | Used by |
| --- | --- | --- |
| `TASK_SYSTEM` | 0 | The kernel task and kernel workers |
| `TASK_INTERACTIVE` | 1 | The session program and what it starts |
| `TASK_BACKGROUND` | 2 | Work that should run only when nothing else wants the CPU |

There is one first-in, first-out ready queue per priority. The scheduler always runs the first task of the highest non-empty queue. Within a priority, tasks take turns: Timer 0 ticks every 10 ms, and each tick ends the running task's one-tick slice. Priorities are strict, so a ready task of a higher priority always runs first and a lower one can starve. When no queue holds a task, the idle task runs. The tick also advances `TimeMs` by 10 ([devices.md](../hardware/devices.md#timers-and-the-scheduling-tick)).

### Creating and ending tasks

| Call | Effect |
| --- | --- |
| `TaskSpawnFn(fn, name, priority, heap_pages)` | A new task that calls `fn` and exits with 0 when it returns. A thread of a program shares that program's heap |
| `TaskRun`, `TaskRunWith`, `TaskRunArgs`, `TaskRunPipe` | Load and start a program ([below](#loading-and-running-programs)) |
| `TaskExit(code)` | End the caller with `code` |
| `TaskKill(id)` | End task `id` with exit code -1 |
| `TaskWait(id)` | Block until `id` ends and return its exit code |
| `TaskYield()` | Go to the back of the caller's ready queue |
| `TaskSleep(ms)` | Sleep for at least `ms`, rounded up to whole 10 ms ticks |

A new task starts in its parent's current directory, writes to its parent's console, and is ready at once. If it outranks its creator it runs immediately. The idle task, the kernel task and the graphics save worker cannot be killed (-4). A kill aimed at a task inside a file call is deferred until the call completes, so a kill never leaves the disk half changed.

When a task ends, however it ends, the kernel releases everything it held, in steps with interrupt windows between them: it leaves the scheduler and every wait list, gives up sound, graphics, pipes, ports and shared memory, unloads its program if it was one, returns its pages to the pool, frees the consoles it made, gives back the console foreground, frees its table entry and wakes the tasks waiting for it.

### Blocking and waking

A task blocks by setting its state to `TASK_BLOCKED` and calling the scheduler with the kernel lock held. It stays off every ready queue until a waker calls `sched_ready` on it. The waker is either another task (a message, a pipe write, another task's end) or the interrupt handler (a disk sector, a key, a frame, a sound event, a timer alarm). After a wake the kernel checks whether the woken task outranks the running one and, if so, switches at once. A sleeping task sits on the sleep list, which is sorted by wake tick; each Timer 0 tick moves every sleeper whose tick has come onto its ready queue.

Timer 1 serves finer deadlines. `SleepEdges` and `SleepUntil` take times in CPU clock counts, and the kernel arms Timer 1 for the earliest alarm.

### Interrupts and the single handler

The CPU has one interrupt line and one interrupt-enable bit (IE), and the kernel installs a single handler, `sched_interrupt`, for every source ([devices.md](../hardware/devices.md#interrupt-controller)). It reads the pending sources once and serves them in a fixed order:

1. disk ready (IRQ 3): wake the task waiting for the sector;
2. input FIFO (IRQ 2): drain events into the shown console's queue and wake its foreground reader; take the console-switch keys;
3. Timer 0 (IRQ 0): one tick, which wakes sleepers, steps console repaints and ends the slice;
4. Timer 1 alarms (IRQ 1), sound (IRQ 5), vertical blank (IRQ 6), the list-engine sequencer (IRQ 8) and frame published (IRQ 10), each waking its waiters.

Then it makes one scheduling decision: if the slice has ended it switches to the next task, otherwise it switches only when a woken task outranks the running one.

**The kernel lock.** On one CPU the kernel lock is simply interrupts off. `kernel_lock` disables interrupts and counts a nesting depth; `kernel_unlock` enables them again when the depth returns to zero. The depth belongs to the running task and is saved and restored with it, so a task that blocks while holding the lock resumes holding it. Long kernel operations, such as ending a task or scanning the page pool, open short *windows* between consistent steps (`kernel_window`): pending interrupts are served there, but no task switch happens until the operation lets the lock go.

### Traps

A task that traps (stack overflow, illegal instruction, bad memory access, divide fault and so on) is ended with exit code -1, and the system keeps running. The kernel writes a crash record with a backtrace of up to 13 return addresses and prints a line such as `TRAP task 3 divider: reason 9 at 0000bd44`. A trap in the idle task is a kernel panic, which halts with `50414E43` ("PANC"). A program can catch its own traps with `TrapGuard` and `TrapTake`. Tasks start with refused device accesses flagged rather than trapping; `DeviceFaultStrict(1)` turns a refusal into a trap that names the access ([devices.md](../hardware/devices.md#flagged-and-strict-refusal-modes)).

## Memory

The kernel uses physical addresses only. The RAM layout is fixed at both ends, and everything between is one pool of 4 KiB pages ([Fixed ends, one page pool](../decisions.md#fixed-ends-one-page-pool), [memory-and-bus.md](../hardware/memory-and-bus.md#kernel-memory-layout)).

| Range (T = `RAM_SIZE`) | Use |
| --- | --- |
| `00000000–00000FFF` | Null page, every word `FFFFFFFF` |
| `00001000–000010FF` | Info block: where the debugger and MCP find the task table, crash record and symbols |
| `00002000–00003FFF` | Shim block: 1,024 eight-byte jump stubs, one per symbol table entry |
| `00004000` to `__kernel_start` | Page pool |
| `__kernel_start` to `T − 200000h` | Kernel text, data and BSS, then the 1 MiB system heap |
| `T − 200000h` to `T − 100001h` | 64 data-stack slots of 16 KiB |
| `T − 100000h` to `T − 1` | 64 return-stack slots of 16 KiB |

`RAM_SIZE` is a whole number of MiB from 16 to 256; the default machine has 16 MiB.

### The page pool

The pool is a bitmap of pages with summary words, so a scan skips 32 full or empty words at a time. Code blocks and file buffers take the **lowest** run of free pages that fits; heaps, arguments and `PagesTake` runs take the **highest**. The two kinds grow toward each other, which is the main defence against fragmentation because placed memory never moves.

A task holds at most 64 runs. Runs belong to the *program* whose code asked for them, not to the thread that ran the call, so a program's threads share one set of runs, and all of it returns to the pool when the program ends. The kernel offers only three page calls ([Pages only, and a libc in every program](../decisions.md#pages-only-and-a-libc-in-every-program)):

| Call | Effect |
| --- | --- |
| `PagesTake(n)` | `n` contiguous pages from the high end, or 0 |
| `PagesTakeCode(n)` | `n` contiguous pages from the low end, for code that a program generates |
| `PagesGive(base)` | Give a run back. Giving a run the program did not take ends it with -11 |

`MemInfo` reports the pool's size, use and largest free run; `TaskMem` reports a task's heap, code block and stack slots.

### The system heap and program heaps

The **system heap** is the 1 MiB after the kernel's BSS. The kernel's own allocations and its own tasks (which have no heap pages) use it.

Each **program heap** is the program's own. `ld` links the C library into every program, and its `malloc` is a binary buddy allocator over page runs. The task's first heap run (16 pages by default, or the program's `__cc_heap_pages` if larger) is the first arena; when that fills, the library takes larger arenas with `PagesTake`, doubling from 16 to 256 pages, and gives empty ones back. A request over 512 KiB is a run of exactly its pages. Heap misuse, such as a double free, calls `abort` and ends only that program. The heap calls hold `ProgramLock`, which nests, so a program's threads can share its heap. See [libraries.md](libraries.md) for the C library.

### Shared memory

`ShmCreate` makes a reference-counted shared buffer of up to 2 MiB from the pool, and another task that is given the handle reaches a range of it with `ShmMap`. Bulk data between programs, such as GUI window surfaces, travels this way ([Message ports and shared memory](../decisions.md#message-ports-and-shared-memory)).

## Consoles, virtual consoles and sessions

Every task writes text to a **virtual console**, a kernel-owned grid of cells (a code page 437 byte and an attribute byte each) with its own cursor, input queue, foreground task and change counter. The rows form a ring, so scrolling moves a pointer rather than the grid. There are up to 64 consoles, each up to 128 × 64 cells. Console 1 is the system console: the kernel and the session program write to it, and no task owns it. See [Virtual consoles are the only console model](../decisions.md#virtual-consoles-are-the-only-console-model-owner).

- **Output.** `Print`, `ConGoto`, `ConPutAt`, `ConClear` and the C library's `printf` write the caller's console. A new task inherits its parent's console, or the console its parent picked with `ConChildren`.
- **The screen.** The text screen mirrors one console, the *shown* one. Writes to it go straight through to text RAM, and scrolls are repainted a row per tick.
- **Input.** The interrupt handler drains the input FIFO into the shown console's queue of 256 events. Only that console's *foreground* task reads it, with `GetChar`, `GetEvent`, `KeyAvail` or `EventAvail`; a reader blocks until an event arrives. `TaskForeground` passes the foreground to another task. When the foreground task ends, the console's *home* task gets it back. Pointer events reach a console only after `ConPointer` opts in ([devices.md](../hardware/devices.md#input)).
- **Console keys.** Ctrl+Alt+F1 to F9 show text consoles 1 to 9 full screen, over any graphics. Ctrl+Alt+F12 returns to the graphics owner. A hung GUI can therefore always be escaped to the system console.
- **GUI panes.** The desktop makes a console per window with `ConCreate` (or `ConCreatePixels` for an 8-bit pixel surface), sizes it with `ConResize`, copies only the rows that changed with `ConRows`, and feeds it input with `ConPush`.

A **session** is the program the kernel task supervises: the shell on `shell.img`, the object desktop on the standard image. The session runs at interactive priority as the home task of console 1's input. The shell starts programs as child tasks and waits for them; the desktop starts each application as a task with a console of its own. See [programs.md](programs.md) for the shell, the desktop and the Lisp shell.

## The file system as the kernel sees it

The kernel implements FAT-simple v3 itself, in `kernel/fat.c`, `kernel/fs.c` and the files around them. The calls work on whole paths; there are no open file handles.

| Call | Effect |
| --- | --- |
| `FileRead`, `FileReadAt` | Read a whole file, or from an offset, into a buffer |
| `FileWrite`, `FileAppend` | Replace a file's contents, or add to its end |
| `FileDelete`, `FileRename` | Remove a file or an empty directory; rename or move a file or a directory |
| `FileSize`, `FileStat` | Size, change stamp and whether it is a directory |
| `DirMake`, `DirList` | Make a directory, or list its names, one per line with `/` after a directory |
| `DirChange`, `DirCurrent` | Set or read the caller's current directory |
| `DiskFree`, `DiskRead` | Free clusters, and a raw sector read for checkers such as `fsck` |

**Paths.** A name is 1 to 40 printable bytes without `/`. Names keep the case they were written in and compare without regard to the case of a–z. A path that starts with `/` is absolute; any other is relative to the task's current directory. `.` and `..` are resolved by text before any lookup, and a canonical path fits in 256 bytes. Each task keeps its current directory as a canonical absolute path; a new task starts in its parent's.

**One task at a time.** There is no separate file-system server task. The task that makes a file call runs the FAT code itself, after it takes the **file-system lock**. A task that finds the lock taken sleeps a tick at a time, so a lower-priority owner still gets the CPU. Before a call changes anything it checks that the caller's buffer lies wholly inside RAM, so the copy later cannot trap halfway.

**Waiting for the disk.** The disk runs one sector command at a time and raises IRQ 3 when it finishes. The lock holder writes the command, enables IRQ 3, marks itself blocked and calls the scheduler, so other tasks run while the medium works. The interrupt handler acknowledges IRQ 3 and makes the waiter ready again; it then copies the sector out of the controller's buffer. Before the scheduler starts, boot polls the status instead ([Interrupt-driven sector I/O](../decisions.md#interrupt-driven-sector-io)). Where the list-engine sequencer is available, the kernel can hand the sector copy to a sequencer job ([memory-and-bus.md](../hardware/memory-and-bus.md#list-engines)).

**Kills and traps.** A kill of the lock holder waits until its call ends. A trap cannot wait, so the only caller memory a call reads after it starts changing the disk is what it has already checked. A task that traps inside a call gives up the lock as it ends.

The error codes are shared by every kernel call:

| Code | Name | Meaning |
| --- | --- | --- |
| -1 | `KERR_NOT_FOUND` | No such file, directory, task or symbol |
| -2 | `KERR_EXISTS` | The name exists already |
| -3 | `KERR_NO_SPACE` | No room on the disk, in the pool or in a table |
| -4 | `KERR_INVALID` | A bad argument, or a file call on a directory |
| -5 | `KERR_IO` | A disk transfer failed |
| -6 | `KERR_BUSY` | The device or resource is in use |
| -7 | `KERR_TOO_MANY` | 64 tasks exist |
| -8 | `KERR_CORRUPT` | The disk or the object is corrupt |
| -9 | `KERR_NOT_PROGRAM` | The file is not a program object |
| -10 | `KERR_UNRESOLVED` | A program imports a name nobody exports |
| -11 | `KERR_BAD_RUN` | A task gave back a page run it did not take |

## Loading and running programs

A program is an ELF32 relocatable object (`e_machine` `0xC032`) linked with the C library by `ld`. There is no executable format and no fixed load address: the kernel is the only runtime linker ([Programs are ELF objects linked by the kernel](../decisions.md#programs-are-elf-objects-linked-by-the-kernel), [elf-v1](../../spec/abi/elf-v1.md)).

`TaskRunWith(path, args, priority, heap_pages)` does the following, holding the kernel lock where it matters so that a failed run changes nothing:

1. Checks that `path` and `args` are strings in RAM.
2. Reads the file into the lowest pool run that holds it.
3. Validates the object (`kernel/elf.c`): headers, sections, symbols and relocations must all stay inside the file, and `__cc_entry` must start `.text`.
4. Places `.text`, `.data` and `.bss` in one *code block*, another low run, and clears `.bss`.
5. Resolves each undefined name through the symbol table to a **shim**, an 8-byte jump stub at `00002000 + 8i`, and applies the relocations (`kernel/reloc.c`). A name nobody exports fails the run with -10.
6. Exports the program's own global functions, other than `__cc_entry` and `main`, so other programs can call them. A name exported already fails with -2.
7. Puts the arguments into a run of their own and starts the task, named for the file without its extension, uppercased, at most 15 bytes.
8. Frees the file's run.

Because every call goes through a shim, a kernel function or a program export can move without relinking its callers. When a program ends, its exports are withdrawn and their shims jump to a stub that ends any stale caller with -10.

**Arguments.** `TaskRunWith` splits `args` at runs of spaces; there is no quoting. `argv[0]` is the path and `argv[argc]` is NULL. The program's `main(argc, argv)` gets them through `__cc_entry`, and any task can read its own with `TaskArgv`. `TaskRunArgs` takes packed arguments, one NUL-terminated string each, so empty arguments survive, and names the input and output pipes. `TaskRun(path, priority)` is `TaskRunWith` with no arguments and the default heap.

**Exit codes.** The task calls `__cc_entry`, which runs the C library's start-up and then `main`, and exits with `main`'s result. A program can also end with `exit` or `TaskExit`. The kernel sets -1 for a kill or a trap, -4 for misuse of `ProgramLock`, -10 for a call to a withdrawn symbol and -11 for a bad `PagesGive`. A parent reads the code with `TaskWait`.

**Threads and unloading.** A task whose entry lies inside a program's code block is a thread of that program. When the program's main task ends, the kernel ends its threads with -1, withdraws its exports and frees its code block and page runs. A thread inside a file call finishes the call first and keeps the block alive until it ends.

**Pipes and messages.** `PipeCreate` and `TaskRunPipe` connect one program's output to another's input, which the shell uses for `|`. Named message ports (`PortCreate`, `MsgSend`, `MsgReceive`, `MsgReply`) carry 48-byte messages with a reply, and are how the desktop talks to its applications. See [kernel-api.md](kernel-api.md).

## Graphics and sound ownership

The kernel does not draw or play anything. It only decides which task may use the devices, and cleans up after it ([Graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff)).

- **Graphics.** `GraphicsAcquire` makes the caller the one graphics owner, or returns -6 when another task owns it. The kernel saves the display controls it found. When the owner exits, is killed or traps, the kernel cancels its pending work and restores the saved display, so the text console comes back. Every change of owner raises the graphics *epoch* (`GraphicsEpoch`, `GraphicsOwned`), so a program can tell that it lost and regained the screen. `WaitFrame` and `GraphicsWait` block until the next frame.
- **Handing over the raster.** V2 has one raster. The owner can offer it once with `GraphicsYieldOnAcquire(1)`; the next task to call `GraphicsAcquire` takes it, and the lender gets a "lent" event. The borrower gives it back with `GraphicsReturn` or by ending, and the lender gets a "returned" event and repaints from RAM. Nothing is saved for the lender. This is how the desktop runs a full-screen program ([kernel-v14](../../spec/abi/kernel-v14.md)).
- **Sound.** `SoundAcquire` gives one task a cooperative claim on the sound device. When the owner ends, the kernel silences the voices and releases the claim. `SoundWait` blocks until a sound event.

The libraries that drive the devices once they are owned are described in [libraries.md](libraries.md), and the hardware in [graphics.md](../hardware/graphics.md#ownership) and [sound.md](../hardware/sound.md).

## Limits

| Limit | Value |
| --- | --- |
| Tasks | 64, including the idle task |
| Stack per task | 16 KiB data stack and 16 KiB return stack |
| Page runs per program | 64 |
| Symbol table | 1,024 entries; 126 are kernel exports |
| Consoles | 64, each up to 128 × 64 cells |
| Message ports | 16, each a queue of 8 messages of 48 bytes |
| Shared buffers | 32, each up to 2 MiB |
| Path | 255 bytes and a NUL; names 1 to 40 bytes |
| Scheduling tick | 10 ms, one tick per slice |

There is no memory protection between tasks: a stray write in one program can damage another or the kernel. The kernel does not check a task's stack headroom before a kernel call.

## Planned

- **ext2-like file system.** FAT-simple v3 is to be replaced by an ext2-like file system under its own specification. Not started.

## Where it lives

| Part | Path |
| --- | --- |
| Kernel ABI specs (deltas, v1 to v14) | [spec/abi/kernel-v1.md](../../spec/abi/kernel-v1.md), [kernel-v2.md](../../spec/abi/kernel-v2.md), [kernel-v14.md](../../spec/abi/kernel-v14.md) |
| Program objects and the C library | [spec/abi/elf-v1.md](../../spec/abi/elf-v1.md) |
| Disk format | [spec/disk/fat-v3.md](../../spec/disk/fat-v3.md) |
| Reset microcode | [microcode/native/init-ram-layout.uasm](../../microcode/native/init-ram-layout.uasm) |
| Boot stage | [boot/stage.c](../../boot/stage.c) |
| Kernel start and session | [kernel/entry.c](../../kernel/entry.c) (`_start`, `boot`), [kernel/session.c](../../kernel/session.c), [kernel/shell.c](../../kernel/shell.c) |
| Scheduler, tasks and queues | [kernel/sched.c](../../kernel/sched.c), [kernel/queue.c](../../kernel/queue.c), [kernel/task.c](../../kernel/task.c), [kernel/task_end.c](../../kernel/task_end.c), [kernel/task_wait.c](../../kernel/task_wait.c) |
| Memory | [kernel/memory.c](../../kernel/memory.c), [kernel/heap.c](../../kernel/heap.c), [kernel/slots.c](../../kernel/slots.c), [compiler/runtime/buddy.c](../../compiler/runtime/buddy.c) |
| Program loader | [kernel/load.c](../../kernel/load.c), [kernel/elf.c](../../kernel/elf.c), [kernel/reloc.c](../../kernel/reloc.c), [kernel/symbols.c](../../kernel/symbols.c), [kernel/args.c](../../kernel/args.c) |
| File system | [kernel/fs.c](../../kernel/fs.c), [kernel/fat.c](../../kernel/fat.c), [kernel/disk.c](../../kernel/disk.c), [kernel/path.c](../../kernel/path.c) |
| Consoles and input | [kernel/vcon.h](../../kernel/vcon.h), [kernel/input.c](../../kernel/input.c), [kernel/console_switch.c](../../kernel/console_switch.c) |
| Devices and ownership | [kernel/graphics.c](../../kernel/graphics.c), [kernel/graphics_lend.c](../../kernel/graphics_lend.c), [kernel/sound.c](../../kernel/sound.c), [kernel/timing/events.c](../../kernel/timing/events.c) |
| Public header | [kernel/include/kernel.h](../../kernel/include/kernel.h) |
| Host loading | [simulator/machine/native.odin](../../simulator/machine/native.odin), [fpga/mister/](../../fpga/mister/) |
| Tests | [kernel/test/](../../kernel/test/), [tests/kernel/](../../tests/kernel/), [tests/integration/kernel/](../../tests/integration/kernel/) |
