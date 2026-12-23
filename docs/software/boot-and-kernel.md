<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Boot and the kernel

The ÆVUM kernel is a small preemptive multitasking kernel written in C and compiled by `aevumcc`. It runs in supervisor mode on physical addresses. It owns the CPU's single interrupt line, the timers, the I/O adapter and its disks, console input, the MMU and the ownership of graphics and sound. It runs up to 64 tasks. Every program runs in user mode as a protected process, in an address space of its own that the kernel builds with the MMU. A program reaches the kernel only with system calls, and reaches devices only through the kernel's trapped-device drivers. Everything above the kernel, the shell, the object desktop, the Lisp world and the tools, is ordinary programs. This page explains how the machine gets from power-on to a shell prompt and how the kernel then runs processes, tasks, memory, consoles, files and programs. For the call-by-call reference see [kernel-api.md](kernel-api.md).

## From power-on to the shell prompt

Starting takes four stages: the microcode, a boot stage at address 0, the kernel's own start, and the session program that the kernel supervises.

![Power-on to shell prompt in four stages: the host or MiSTer menu loads the MMU microcode and either the native image with the kernel inside or the disk loader; reset microcode sets the default stacks and jumps to address 0; the boot stage takes the embedded kernel object, or reads /KERNEL from disk target 0, validates and relocates it to the top of RAM; the kernel prepares memory, tasks, traps and the volumes and starts the scheduler; the kernel task turns on protected launch, reads BOOT.CFG and runs the session program as a protected process](../diagrams/boot-sequence.svg)

### 1. Loading the images

Two images must be in place before the CPU runs: the microcode and a native image at address 0. There are two native images.

| Image | Format | What it is |
| --- | --- | --- |
| Microcode | C32U, version 4 header | The control store and dispatch table that define the native instruction set ([format v4](../../spec/microcode/format-v4.md)). Protected programs need the `stack-v6-mmu` handlers, `build/native-stack-v6-mmu.c32u` |
| `build/kernel.c32n` | C32N, version 7 header | The boot stage with the whole kernel object embedded in it |
| `build/disk-loader.c32n`, copied as `boot0.rom` | C32N, version 7 header | The same boot stage without a kernel. It reads `/KERNEL` from disk target 0 |

Both native images end with the 16-byte suffix `CONS32:MMU:USER1`. The reference emulator carries both microcode images built in, and the suffix tells it to load the MMU handlers. Its `run-*` targets load `kernel.c32n`, for example `build/aevum-desktop --disk build/default.img --disk-volatile build/kernel.c32n`. On the MiSTer board the split images of `make CC=clang split-images` start the machine from disk: the board loads `boot0.rom` and then the microcode `boot1.rom`, and reads the kernel from the boot disk in `S0` ([kernel v20](../../spec/abi/kernel-v20.md#images), [The kernel lives on the boot disk](../decisions.md#the-kernel-lives-on-the-boot-disk-owner)). The CPU starts as soon as a valid microcode image is accepted ([mister.md](../hardware/mister.md#reset-and-start-up)).

The 128 KiB ROM at `FFFE0000` takes no part in starting the kernel.

### 2. Reset microcode

Micro-address 0 is the reset vector ([cpu.md](../hardware/cpu.md#vectors)). The shipped microcode reads `RAM_SIZE` (call it `T`), sets the default stacks in the top 2 MiB of RAM (data stack from `T − 2 MiB` to `T − 1 MiB`, return stack from `T − 1 MiB` to `T`) and jumps to native code at address 0 in supervisor mode. See `microcode/native/init-read-ram.uasm` and `init-ram-layout.uasm`.

### 3. The boot stage

`boot/stage.c` is a small C program compiled into the C32N image. In `kernel.c32n` it carries the kernel as one relocatable ELF object, generated into `build/kernel_object.c` by `scripts/words2c.sh`. The disk loader, `boot/disk_stage.c`, is the same program built with `AEVUM_DISK_LOADER`. Instead of an embedded object it reads the kernel file:

1. It prints `boot: loading KERNEL from target 0`, waits with TEST UNIT READY until target 0 has a medium, and reads its capacity and its FAT v3 boot block (`boot/disk.c`). It polls the adapter and never writes.
2. It finds `/KERNEL` in the root directory and reads its cluster chain, at most 1 MiB, into a buffer.
3. If that fails it prints `boot: KERNEL read error N` and tries `/KERNEL.OLD` the same way.

Either way the stage then:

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
4. prints the banner `AEVUM kernel MAJOR.MINOR.PATCH+BUILD` and the memory sizes;
5. builds the symbol table and its shims, writes the info block and installs the trap handler;
6. sets up the sequencer and the graphics device, and notes whether the machine has the I/O adapter;
7. probes the adapter's targets and mounts the volumes ([below](#volumes));
8. enables console input, starts Timer 0 and the other interrupt sources, and turns interrupts on (`sched_start`);
9. spawns task 1, `kernel`, at system priority to run `KernelMain`, and yields to it.

`KernelMain` (`kernel/main.c`) first turns on protected launch: `protected_init` builds the shared slot and stub pages, enables the MMU, and installs the protected loader, so every later program starts as a protected process. It then runs the session. If protected launch cannot start, the kernel panics.

The idle task then loops for ever: it finishes any console repaint that is due, resumes the input drain if it paused, and otherwise parks the CPU with `WAITIRQ` until the next interrupt ([WAITIRQ](../decisions.md#waitirq)).

A typical boot log on the system console:

```
boot: validating kernel image
boot: native ISA 7, 32 MiB RAM, kernel ELF <bytes> bytes
boot: relocating kernel to <address>
boot: transferring control to kernel
AEVUM kernel <release>
boot: memory and tasks ready (32 MiB RAM)
boot: page pool <n> KiB, kernel heap <n> KiB
boot: <n> kernel exports, debugger info and traps ready
boot: mounting FAT-simple disk
boot: FAT-simple mounted (65536 sectors)
boot: starting scheduler and console input
boot: starting session
boot: launching /BIN/SHELL
```

The disk loader adds `boot: loading KERNEL from target 0` before the first line.

### Volumes

At boot the kernel reads the capacity of each target 0 to 9 of the I/O adapter (`kernel/volume.c`). Target 1 is the system volume, `/`, when it answers, and target 0 otherwise. Every other ready target is mounted as a directory of the root:

| Target | Mounted at |
| --- | --- |
| 0, when target 1 is the root | `/BOOT` |
| 1, or 0 when 1 is absent | `/` |
| 2 | `/HOME` |
| 3 to 9 | `/DISK3` to `/DISK9` |

A mounted name hides a root entry of the same name. With a single disk, as in the emulator's run targets, everything is on `/`. Each volume is FAT-simple v3 of at most 65,536 sectors. A root medium that is missing, not v3 or has an impossible layout is reported as `disk: not mounted, error N` with the boot-block field that failed. The kernel still boots, and every file call then returns the mount's error. See [the I/O adapter](../hardware/devices.md#the-io-adapter) and [FAT v3](../hardware/devices.md#fat-v3).

When a medium is swapped, the adapter reports UNIT ATTENTION. The kernel marks that volume stale and forgets its cached directories. Before it next uses the volume it rereads the capacity, prints `disk: target N media changed, remounting` and reloads the FAT. A change during a transfer fails that call with -5; writes are never replayed. A swap does not move the root.

### BOOT.CFG and the session

Task 1 runs `kernel_run_session` (`kernel/session.c`). It reads the first 512 bytes of `/SYS/BOOT.CFG`, a text file of `KEY=VALUE` lines. The kernel reads only the first line that begins `SESSION=` and the first that begins `SERVICE=`. Other keys belong to the session program; the GUI, for example, reads `USER=`, `THEME=`, `DESKTOP=` and `TERM=` ([GUI.TXT](../../system/help/GUI.TXT)).

| Disk image | `BOOT.CFG` | Session |
| --- | --- | --- |
| `build/shell.img` | `SESSION=/BIN/SHELL`, `SERVICE=/BIN/OBJSERV`, `DESKTOP=ON`, `THEME=FRIENDLY`, `TERM=ON` | The command shell on the system console; `gui` starts the desktop with the other keys |
| `build/desktop-v2.img`, `build/default.img` | `SESSION=/BIN/GUI`, `SERVICE=/BIN/OBJSERV`, `USER=USER`, `THEME=FRIENDLY`, `DESKTOP=ON`, `TERM=ON` | The V2 object desktop |

The kernel task then **supervises** the session program (`kernel/shell.c`):

- It runs the program with `TaskRun` at interactive priority, as a protected process named for its file, and makes it the *home task* of console input, so it gets the keyboard back whenever a program it started ends.
- When the program ends it runs it again. A program that ended within one second is restarted only after a one-second pause. After five such quick ends in a row, supervision gives up.
- A run that fails because 64 tasks exist (-7) or the pool is full (-3) is retried every second.

If `BOOT.CFG` is missing, names nothing, or the named session cannot start or keeps failing, one line says why and `/BIN/SHELL` runs instead. SHELL is the lowest point of access. If even SHELL cannot run, the kernel prints the reason and leaves the machine to the idle task. `SessionPath()` tells a program which session was booted. See [Sessions and SHELL](../decisions.md#sessions-and-shell).

A `SERVICE=` line names a **service**, a program that runs beside the session. The shell and desktop images name `/BIN/OBJSERV`, the [object server](programs.md#the-object-server). Images that boot straight into a demo name none. Just before the session starts, the kernel task spawns a second system-priority task, `service`, which supervises that program by the same rules. The kernel task cannot watch both, because it blocks while it waits for the session.

- The session does not wait for the service, and the service's lines can appear anywhere in the session's output.
- The service never gets console input from the supervisor, so every key goes to the session.
- A service that is missing, cannot start or keeps failing gets one line that begins `service:`. Nothing runs in its place.
- `TaskKill` refuses the `service` task. The service itself can be killed, and is run again.

The exact messages are in [kernel v1](../../spec/abi/kernel-v1.md#session).

## Protected processes

A **process** is one running program: an address space with the program's image, its arguments, its heap reservations and the views the kernel maps for it. A process has one or more **tasks**: its first task, the *leader*, and the threads it starts. The kernel's own tasks (the idle task, the kernel task and kernel workers) run in supervisor mode and have no process. See [Programs run protected by default](../decisions.md#programs-run-protected-by-default-proposed) and [memory protection](../hardware/memory-and-bus.md#memory-protection).

### The address space

Each process has its own page directory and leaf tables in pool pages, and the MMU translates every user access through them. Pages are 4 KiB. Every page not listed is absent, page zero and every device address included ([kernel v18](../../spec/abi/kernel-v18.md#address-map), [kernel v19](../../spec/abi/kernel-v19.md#additional-mappings), [a program's address space](../hardware/memory-and-bus.md#a-programs-address-space)).

| Virtual address | Contents | Access |
| --- | --- | --- |
| `00002000`–`00003FFF` | Slots and stubs for kernel calls, the same pages in every process | Execute, read |
| `00010000`–`002FFFFF` | The program image: `.text`, then `.data` and `.bss` from the next page | Text execute and read; data read and write |
| `00300000` | Parameter page | Read, write |
| `00310000` | The task's own read-only page: its task id, and `SymName` results | Read |
| `00320000` | The task's pair page for `CONS` | Read, write |
| `00340000`–`0037FFFF` | Argument vector and strings | Read, write |
| `00380000`–`00383FFF`, `003C0000`–`003C3FFF` | Data stack and return stack, 16 KiB each, with guard holes | Read, write |
| `00400000`–`007FFFFF` | Pair reservations | Read, write |
| `00800000`–`00BFFFFF` | Sequencer DATA views, 1 MiB per channel | Read, write |
| `01000000`–`2FFFFFFF` | A large image that does not fit the small window | As the small image |
| `30000000`–`3FFFFFFF` | Shared memory views, console pixel views, read-only scrollback views | Per view |
| `40000000`–`EFFFFFFF` | Heap reservations from `PagesTake`, highest first | Read, write |

**Pages on first touch.** Nothing is loaded eagerly. The loader keeps a private relocated copy of the program's initialised bytes, and the first access to an image page gets a private frame from that copy, or a zero frame for `.bss`. A heap page gets a zeroed frame on its first touch, so a reservation may be larger than RAM. A stack starts with only its top page; a load or store to the next page down is repaired the same way, and the instruction runs again. A page once mapped stays until the process ends. A denied access, a hole, a fetch from a data page or a fault that finds no free frame ends the task with -1 and a `TRAP task` line, and the system runs on.

**Switching.** The kernel writes the MMU's ROOT when it enters a process other than the one last loaded, and after any table edit. Translations otherwise survive every exit and entry.

### Entering and leaving user mode

The kernel enters user mode only by `RESUME` of the process's frame, the first time too. Every exit from user mode, a `SYSCALL`, an interrupt or a fault, lands in that frame and the kernel's user exit vector, on exit stacks the processes share, with interrupts off ([kernel v16](../../spec/abi/kernel-v16.md#entry-and-exits), [Resumable user exits and system calls](../decisions.md#resumable-user-exits-and-system-calls)).

- A fast system call, such as `TaskId`, or one that only returns an error, is answered there and the frame resumes at once.
- Any other exit restarts the task's kernel side on its own stack slot with interrupts on. A system call runs there as the task, so it can block, sleep or be preempted. An interrupt is served by the ordinary handler, which may switch tasks. A fault is repaired, emulated by a driver, or ends the task.
- The task then resumes its frame: after the `SYSCALL` with the result in its operands, or at the interrupted instruction.

[kernel-api.md](kernel-api.md#system-calls-from-user-mode) explains the call itself: the slots, the stubs, the services and how pointers are checked.

### Trapped devices and driver requests

No device page is ever mapped for a program. A load or store at a device address leaves user mode as an absent access, and the kernel offers it to the **virtual device driver** (VxD) that owns the address ([kernel v17](../../spec/abi/kernel-v17.md#trapped-devices), [Trapped devices and driver requests](../decisions.md#trapped-devices-and-driver-requests)). The driver decodes the instruction at the frame's PC through the process's tables. If it allows the access, it performs it once on the real register and the frame resumes after the instruction with the operands it would have left. A program therefore writes device code exactly as a privileged one does.

| Driver | Device range | Allows an access when |
| --- | --- | --- |
| Sound | `F005B000`–`F005BFFF` | The task holds the sound claim |
| Graphics | The V2 registers, palette, Copper, slots and list, upload window and glyph map | The task holds the graphics claim. Without it a store is dropped and a load reads 0, so the program finds the loss at its next call. A store to `COMMIT` or the upload registers, or a disallowed `GFX_CONTROL` bit, ends the task |
| System | `IRQ_ENABLE`, `SYSTEM_FEATURES` and `RAM_SIZE` | Loads only |

A block instruction such as `MOVEW` or `FILLW` that faults on a driver's page is finished in the same exit, up to 4,096 units at a time. `DI`, `EI` and a few `RDCTX` reads are emulated too. Any other access ends the task.

Each trapped access costs a full user exit, which suits register traffic but not bulk data. For that, and for checks only the kernel can make, a program calls `DriverRequest(driver, op, a, b, c)`: the graphics driver uploads packed rows, submits and polls commits, patches slots and writes glyphs; the sound driver triggers a whole voice; the sequencer driver reports a job's state; and the input driver reports whether the caller has pending input ([kernel v19](../../spec/abi/kernel-v19.md#device-requests-and-shared-views)). The libraries make these requests. Keyboard and pointer input never go through a driver: the kernel drains the input FIFO and routes each event to a console.

### Threads

`TaskSpawnFn(fn, name, priority, heap_pages)` starts a thread of the caller's program at `fn`, which must lie in the program's text ([kernel v19](../../spec/abi/kernel-v19.md#threads), [Threads share their program](../decisions.md#threads-share-their-program-proposed)). All threads of a program share its image, its globals, its argument storage and its heap reservations. Each thread has its own stacks at the same virtual addresses, its own trap recovery record, its own pair page and its own read-only page with its task id. So an address on one thread's stack names a different object in another thread: pass data through a global or the heap. Only the leader gets arguments from `TaskArgv`. A thread that returns exits with 0. Ending the leader ends every thread of the program and frees all its pages.

## Tasks and the scheduler

A task is a thread of execution with its own kernel stack slot, console, current directory and exit code. Task *i* has control block *i*, task table entry *i* and stack slot *i*, so there are at most 64 tasks, including the idle task. A protected task's slot is the stack its system calls and faults run on; its program's own stacks live in user memory. See [Preemptive tasks](../decisions.md#preemptive-tasks).

![Tasks on three priority ready queues and a sleep list feed the scheduler; a protected task in user mode leaves through the user exit on a system call, interrupt or fault; Timer 0 and device interrupts enter one interrupt handler, which wakes sleepers and blocked tasks onto the ready queues and asks the scheduler to switch; a task in a file call holds the file-system lock and blocks on the I/O adapter until IRQ 3 wakes it](../diagrams/kernel-tasks.svg)

### Task states

| State | Value | Meaning |
| --- | --- | --- |
| `TASK_FREE` | 0 | The slot is unused. It keeps the last task's name and exit code until the id is reused |
| `TASK_READY` | 1 | On a ready queue, waiting for the CPU |
| `TASK_RUNNING` | 2 | The task on the CPU, in user or supervisor mode |
| `TASK_BLOCKED` | 3 | Waiting for an event: a disk block, a key, another task's end, a message, a frame |
| `TASK_SLEEPING` | 4 | On the sleep list until a tick |
| `TASK_HELD` | 5 | Stopped by the screen-lending hold key. Only the compatibility graphics profiles use it |

Ids are handed out in turn, so a waiter that arrives after a task ended still finds its exit code. `TaskInfo` copies a 64-byte table entry: id, state, priority, name, heap pages, entry address, exit code and parent. For a protected program the entry address reads 0.

### Priorities and time slices

| Priority | Value | Used by |
| --- | --- | --- |
| `TASK_SYSTEM` | 0 | The kernel task, the service's supervisor and kernel workers |
| `TASK_INTERACTIVE` | 1 | The session program, the service and what they start |
| `TASK_BACKGROUND` | 2 | Work that should run only when nothing else wants the CPU |

There is one first-in, first-out ready queue per priority. The scheduler always runs the first task of the highest non-empty queue. Within a priority, tasks take turns: Timer 0 ticks every 10 ms, and each tick ends the running task's one-tick slice. Priorities are strict, so a ready task of a higher priority always runs first and a lower one can starve. When no queue holds a task, the idle task runs. The tick also advances `TimeMs` by 10 ([devices.md](../hardware/devices.md#timers-and-the-scheduling-tick)). A protected program can start programs and threads only at priorities 1 and 2.

### Creating and ending tasks

| Call | Effect |
| --- | --- |
| `TaskSpawnFn(fn, name, priority, heap_pages)` | A new thread of the caller's program that calls `fn` and exits with 0 when it returns |
| `TaskRun`, `TaskRunWith`, `TaskRunArgs`, `TaskRunPipe` | Load and start a program in a new process ([below](#loading-and-running-programs)) |
| `TaskExit(code)` | End the caller with `code` |
| `TaskKill(id)` | End task `id` with exit code -1 |
| `TaskWait(id)` | Block until `id` ends and return its exit code |
| `TaskYield()` | Go to the back of the caller's ready queue |
| `TaskSleep(ms)` | Sleep for at least `ms`, rounded up to whole 10 ms ticks |

A new task starts in its parent's current directory, writes to its parent's console, and is ready at once. If it outranks its creator it runs immediately. The idle task, the kernel task, the service's supervisor, the worker that runs programs for MCP and the graphics save worker cannot be killed (-4). A kill aimed at a task inside a file call is deferred until the call completes, so a kill never leaves the disk half changed.

When a task ends, however it ends, the kernel releases everything it held, in steps with interrupt windows between them: it leaves the scheduler and every wait list, gives up sound, graphics, pipes, ports and shared memory, unmaps its views and frees its stacks and its pair page. When a program's leader ends, the kernel also ends the program's threads and frees the process's frames and page tables. It then frees the consoles the task made, gives back the console foreground, frees its table entry and wakes the tasks waiting for it.

### Blocking and waking

A task blocks by setting its state to `TASK_BLOCKED` and calling the scheduler with the kernel lock held. It stays off every ready queue until a waker calls `sched_ready` on it. The waker is either another task (a message, a pipe write, another task's end) or the interrupt handler (a disk block, a key, a frame, a sound event, a timer alarm). After a wake the kernel checks whether the woken task outranks the running one and, if so, switches at once. A sleeping task sits on the sleep list, which is sorted by wake tick; each Timer 0 tick moves every sleeper whose tick has come onto its ready queue.

Timer 1 serves finer deadlines. `SleepEdges` and `SleepUntil` take times in edges of the machine timebase, one 64-bit count of 16 MHz edges that both timers step with, and the kernel arms Timer 1 for the earliest alarm ([One machine timebase](../decisions.md#one-machine-timebase)).

### Interrupts and the single handler

The CPU has one interrupt line and one interrupt-enable bit (IE), and the kernel installs a single handler, `sched_interrupt`, for every source ([devices.md](../hardware/devices.md#interrupt-controller)). An interrupt that arrives in user mode first leaves user mode through the user exit, then reaches the same handler. It reads the pending sources once and serves them in a fixed order:

1. disk ready (IRQ 3): wake the task waiting for the adapter;
2. input FIFO (IRQ 2): drain events into the shown console's queue and wake its foreground reader; take the console-switch keys;
3. Timer 0 (IRQ 0): one tick, which wakes sleepers, steps console repaints and ends the slice;
4. Timer 1 alarms (IRQ 1), sound (IRQ 5), vertical blank (IRQ 6), the list-engine sequencer (IRQ 8) and frame published (IRQ 10), each waking its waiters.

Then it makes one scheduling decision: if the slice has ended it switches to the next task, otherwise it switches only when a woken task outranks the running one.

**The kernel lock.** On one CPU the kernel lock is simply interrupts off. `kernel_lock` disables interrupts and counts a nesting depth; `kernel_unlock` enables them again when the depth returns to zero. The depth belongs to the running task and is saved and restored with it, so a task that blocks while holding the lock resumes holding it. Long kernel operations, such as ending a task or scanning the page pool, open short *windows* between consistent steps (`kernel_window`): pending interrupts are served there, but no task switch happens until the operation lets the lock go.

### Traps

A task that traps (stack overflow, illegal instruction, bad memory access, divide fault and so on) or meets a fault the kernel cannot repair is ended with exit code -1, and the system keeps running. The kernel writes a crash record with a backtrace of up to 13 return addresses and prints a line such as `TRAP task 3 divider: reason 9 at 0000bd44`. A trap in the idle task is a kernel panic, which halts with `50414E43` ("PANC"). A program can catch its own traps with `TrapGuard` and `TrapTake`. A privileged task starts with refused device accesses flagged rather than trapping, and `DeviceFaultStrict(1)` turns a refusal into a trap that names the access ([devices.md](../hardware/devices.md#flagged-and-strict-refusal-modes)); in a protected program a refused access always ends the task.

## Memory

The kernel itself uses physical addresses only. The RAM layout is fixed at both ends, and everything between is one pool of 4 KiB pages ([Fixed ends, one page pool](../decisions.md#fixed-ends-one-page-pool), [memory-and-bus.md](../hardware/memory-and-bus.md#kernel-memory-layout)).

| Range (T = `RAM_SIZE`) | Use |
| --- | --- |
| `00000000–00000FFF` | Null page, every word `FFFFFFFF` |
| `00001000–000010FF` | Info block: where the debugger and MCP find the task table, crash record and symbols |
| `00002000–00003FFF` | Shim block: 1,024 eight-byte jump stubs, one per symbol table entry |
| `00004000` to `__kernel_start` | Page pool |
| `__kernel_start` to `T − 200000h` | Kernel text, data and BSS, then the 1 MiB system heap |
| `T − 200000h` to `T − 100001h` | 64 data-stack slots of 16 KiB |
| `T − 100000h` to `T − 1` | 64 return-stack slots of 16 KiB |

`RAM_SIZE` is a whole number of MiB from 16 to 256. A V2 machine has 16 or 32 MiB, and the default V2 machine has 32 MiB.

### The page pool

The pool is a bitmap of pages with summary words, so a scan skips 32 full or empty words at a time. File buffers and the code blocks of privileged programs take the **lowest** run of free pages that fits; heaps, arguments, staging buffers and the frames of protected processes take the **highest**. The two kinds grow toward each other, which is the main defence against fragmentation because placed memory never moves.

Protected processes take their frames from the same pool, one page at a time: page tables, image pages, stack pages and heap pages, each when it is first needed. A process holds at most 64 heap runs, the first arena included. All its frames return to the pool when the program ends. The kernel offers only three page calls ([Pages only, and a libc in every program](../decisions.md#pages-only-and-a-libc-in-every-program)):

| Call | Effect |
| --- | --- |
| `PagesTake(n)` | Reserve `n` contiguous virtual pages, backed on first touch, or 0 |
| `PagesTakeCode(n)` | A run for code that a program generates; its first fetch seals each page executable and read-only |
| `PagesGive(base)` | Give a run back. In a protected program a base that is not a live run is ignored |

`MemInfo` reports the pool's size, use and largest free run; `TaskMem` reports the caller's heap, image and stacks.

### The system heap and program heaps

The **system heap** is the 1 MiB after the kernel's BSS. The kernel's own allocations and its own tasks (which have no heap pages) use it.

Each **program heap** is the program's own. `ld` links the C library into every program, and its `malloc` is a binary buddy allocator over page runs. The loader reserves the program's first heap run (16 pages by default, or the program's `__cc_heap_pages` if larger), and the library's start-up finds it with `TaskMem` and makes it the first arena. When that fills, the library takes larger arenas with `PagesTake`, doubling from 16 to 256 pages, and gives empty ones back. A request over 512 KiB is a run of exactly its pages. Heap misuse, such as a double free, calls `abort` and ends only that program. The heap calls hold `ProgramLock`, which nests to 16 levels, so a program's threads can share its heap. See [libraries.md](libraries.md) for the C library.

### Shared memory

`ShmCreate` makes a reference-counted shared buffer of up to 2 MiB from the pool, and another task that is given the handle reaches a range of it with `ShmMap`, which maps the range into its own address space. Bulk data between programs, such as GUI window surfaces and draw lists, travels this way ([Message ports and shared memory](../decisions.md#message-ports-and-shared-memory)). A view belongs to the task that mapped it, and the kernel revokes it when the backing storage is released.

## Consoles, virtual consoles and sessions

Every task writes text to a **virtual console**, a kernel-owned grid of cells (a code page 437 byte and an attribute byte each) with its own cursor, input queue, foreground task and change counter. The rows form a ring, so scrolling moves a pointer rather than the grid. There are up to 64 consoles, each up to 128 × 64 cells. Console 1 is the system console: the kernel and the session program write to it, and no task owns it. See [Virtual consoles are the only console model](../decisions.md#virtual-consoles-are-the-only-console-model-owner).

- **Output.** `Print`, `ConGoto`, `ConPutAt`, `ConClear` and the C library's `printf` write the caller's console. A new task inherits its parent's console, or the console its parent picked with `ConChildren`.
- **The screen.** The text screen mirrors one console, the *shown* one. Writes to it go straight through to text RAM, and scrolls are repainted a row per tick.
- **Input.** The interrupt handler drains the input FIFO into the shown console's queue of 256 events. Only that console's *foreground* task reads it, with `GetChar`, `GetEvent`, `KeyAvail` or `EventAvail`; a reader blocks until an event arrives. `TaskForeground` passes the foreground to another task. When the foreground task ends, the console's *home* task gets it back. Pointer events reach a console only after `ConPointer` opts in ([devices.md](../hardware/devices.md#input)).
- **Console keys.** Ctrl+Alt+F1 to F9 show text consoles 1 to 9 full screen, over any graphics. Ctrl+Alt+F12 returns to the graphics owner. A hung GUI can therefore always be escaped to the system console.
- **GUI panes and terminals.** The desktop and TERM make a console per window with `ConCreate` (or `ConCreatePixels` for an 8-bit pixel surface), size it with `ConResize`, copy only the rows that changed with `ConRows`, and feed it input with `ConPush`. A pixel console's surface is mapped into a protected task's space at `34000000` and up, and a console's scrollback at `38000000` and up, read-only.

A **session** is the program the kernel task supervises and gives console input: the shell on `shell.img`, the object desktop on the standard image. The session runs at interactive priority as the home task of console 1's input. The shell starts programs as child tasks and waits for them; the desktop starts each application as a task with a console of its own. See [programs.md](programs.md) for the shell, the desktop and the Lisp shell.

## The file system as the kernel sees it

The kernel implements FAT-simple v3 itself, in `kernel/fat.c`, `kernel/fs.c` and the files around them, on every mounted volume. The calls work on whole paths; there are no open file handles.

| Call | Effect |
| --- | --- |
| `FileRead`, `FileReadAt` | Read a whole file, or from an offset, into a buffer |
| `FileWrite`, `FileAppend` | Replace a file's contents, or add to its end |
| `FileDelete`, `FileRename` | Remove a file or an empty directory; rename or move a file or a directory within one volume |
| `FileSize`, `FileStat` | Size, change stamp and whether it is a directory |
| `DirMake`, `DirList` | Make a directory, or list its names, one per line with `/` after a directory |
| `DirChange`, `DirCurrent` | Set or read the caller's current directory |
| `DiskFree`, `DiskRead` | Free clusters, and a raw sector read of one target for checkers such as `fsck` |

**Paths.** A name is 1 to 40 printable bytes without `/`. Names keep the case they were written in and compare without regard to the case of a–z. A path that starts with `/` is absolute; any other is relative to the task's current directory. `.` and `..` are resolved by text before any lookup, and a canonical path fits in 256 bytes. The canonical path's first name picks the volume. Each task keeps its current directory as a canonical absolute path; a new task starts in its parent's.

**One task at a time.** There is no separate file-system server task. The task that makes a file call runs the FAT code itself, after it takes the **file-system lock**. It selects the volume, checks that its medium has not changed, and then uses the one FAT cache that all volumes share. A task that finds the lock taken sleeps a tick at a time, so a lower-priority owner still gets the CPU. From a protected program the call's path is copied in first and its data buffer is staged in kernel pages, so a write commits all its bytes or none. From a privileged task the call checks that the buffer lies wholly inside RAM before it changes anything.

**Waiting for the disk.** The lock holder owns the I/O adapter. It writes the target and a READ(10) or WRITE(10) command, enables IRQ 3, marks itself blocked and calls the scheduler, so other tasks run while the medium works. The adapter raises IRQ 3 at each state change; the interrupt handler acknowledges it and makes the waiter ready again, which then moves the block through the 512-byte buffer and continues or releases the adapter. Before the scheduler starts, boot polls the state instead ([Interrupt-driven sector I/O](../decisions.md#interrupt-driven-sector-io), [the kernel's driver](../hardware/devices.md#the-kernels-driver)). Where the sequencer has a system COPY channel, the kernel moves multi-block transfers with it instead of the CPU.

**Kills and traps.** A kill of the lock holder waits until its call ends. A trap cannot wait, so the only caller memory a call reads after it starts changing the disk is what it has already checked or staged. A task that traps inside a call gives up the lock as it ends.

The error codes are shared by every kernel call:

| Code | Name | Meaning |
| --- | --- | --- |
| -1 | `KERR_NOT_FOUND` | No such file, directory, task, symbol or target |
| -2 | `KERR_EXISTS` | The name exists already |
| -3 | `KERR_NO_SPACE` | No room on the disk, in the pool or in a table |
| -4 | `KERR_INVALID` | A bad argument, or a file call on a directory |
| -5 | `KERR_IO` | A disk transfer failed, or the medium changed during it |
| -6 | `KERR_BUSY` | The device or resource is in use |
| -7 | `KERR_TOO_MANY` | 64 tasks exist |
| -8 | `KERR_CORRUPT` | The disk or the object is corrupt |
| -9 | `KERR_NOT_PROGRAM` | The file is not a program object |
| -10 | `KERR_UNRESOLVED` | A program imports a name nobody exports |
| -11 | `KERR_BAD_RUN` | A privileged task gave back a page run it did not take |
| -12 | `KERR_NO_SERVICE` | A system call or driver request names no service |
| -13 | `KERR_REFUSED` | A protected program may not make this call, or lacks the claim |
| -14 | `KERR_FAULT` | A pointer is not user memory with the access needed |

## Loading and running programs

A program is an ELF32 relocatable object (`e_machine` `0xC032`) linked with the C library by `ld`. There is no executable format and no fixed load address: the kernel is the only runtime linker ([Programs are ELF objects linked by the kernel](../decisions.md#programs-are-elf-objects-linked-by-the-kernel), [elf-v1](../../spec/abi/elf-v1.md)).

`TaskRunWith(path, args, priority, heap_pages)` does the following, holding the kernel lock where it matters so that a failed run changes nothing:

1. Checks that `path` and `args` are strings, and that the priority is 1 or 2 for a protected caller.
2. Reads the file into the lowest pool run that holds it.
3. Validates the object (`kernel/elf.c`): headers, sections, symbols and relocations must all stay inside the file, and `__cc_entry` must start `.text`.
4. Checks every undefined name against the export table. A name nobody exports fails the run with -10, and a global function whose name is exported already fails it with -2.
5. Prepares a new task, named for the file without its extension, uppercased, at most 15 bytes, and hands it the file's run.

The new task builds its own process on its own stack slot (`kernel/protected/process.c`): it makes the page directory, places the image at `00010000` (or `01000000` if it does not fit), resolves each undefined name to its export's slot, applies the relocations against the virtual base, maps its stacks, copies the arguments to `00340000`, reserves the first heap run and frees the file's run. It then enters user mode at `__cc_entry`. A process it cannot build ends the task with the error as its exit code.

A privileged task can add `TASK_RUN_PRIVILEGED` to the priority to load a program in supervisor mode instead: into a physical code block from the pool, with each import bound to its physical shim and the program's own global functions exported for others. Only the kernel's tests use this; the session and everything it starts run protected.

**Arguments.** `TaskRunWith` splits `args` at runs of spaces; there is no quoting. `argv[0]` is the path and `argv[argc]` is NULL. The program's `main(argc, argv)` gets them through `__cc_entry`, and any task can read its own with `TaskArgv`. `TaskRunArgs` takes packed arguments, one NUL-terminated string each, so empty arguments survive, and names the input and output pipes. `TaskRun(path, priority)` is `TaskRunWith` with no arguments and the default heap.

**Exit codes.** The task calls `__cc_entry`, which runs the C library's start-up and then `main`, and exits with `main`'s result. A program can also end with `exit` or `TaskExit`. The kernel sets -1 for a kill, a trap or an unrepaired fault, the error itself (such as -3) when the process cannot be built, -4 for misuse of `ProgramLock` and -10 for a call to a withdrawn symbol. A parent reads the code with `TaskWait`.

**Pipes and messages.** `PipeCreate` and `TaskRunPipe` connect one program's output to another's input, which the shell uses for `|`. Named message ports (`PortCreate`, `MsgSend`, `MsgReceive`, `MsgReply`) carry 48-byte messages with a reply, and are how the desktop talks to its applications. See [kernel-api.md](kernel-api.md).

## Graphics and sound ownership

The kernel does not draw or play anything. It decides which task may use the devices, lets that task's accesses through its drivers, and cleans up after it ([Graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff)).

- **Graphics.** `GraphicsAcquire` makes the caller the one graphics owner, or returns -6 when another task owns it. The kernel saves the display controls it found. When the owner exits, is killed or traps, the kernel cancels its pending work and restores the saved display, so the text console comes back. Every change of owner raises the graphics *epoch* (`GraphicsEpoch`, `GraphicsOwned`), so a program can tell that it lost and regained the screen. `WaitFrame` and `GraphicsWait` block until the next frame. Every COMMIT and upload OPEN goes through the kernel's page tracker (`GraphicsCommit`, `GraphicsUploadOpen`), so an upload never overwrites VRAM that a pending frame still reads.
- **Handing over the raster.** V2 has one raster. The owner can offer it once with `GraphicsYieldOnAcquire(1)`; the next task to call `GraphicsAcquire` takes it, and the lender gets a "lent" event. The borrower gives it back with `GraphicsReturn` or by ending, and the lender gets a "returned" event and repaints from RAM. Nothing is saved for the lender. This is how the desktop runs a full-screen program ([kernel-v14](../../spec/abi/kernel-v14.md)).
- **Sound.** `SoundAcquire` gives one task a claim on the sound device, which also lets the sound driver pass its register accesses. When the owner ends, the kernel silences the voices and releases the claim. `SoundWait` blocks until a sound event.

The libraries that drive the devices once they are owned are described in [libraries.md](libraries.md), and the hardware in [graphics.md](../hardware/graphics.md#ownership) and [sound.md](../hardware/sound.md).

## Limits

| Limit | Value |
| --- | --- |
| Tasks | 64, including the idle task |
| Kernel stack per task | 16 KiB data stack and 16 KiB return stack |
| User stacks per task | 16 KiB data stack and 16 KiB return stack, mapped on first touch |
| Heap runs per program | 64, the first arena included |
| Program image | Up to `002FFFFF` in the small window, or in `01000000`–`2FFFFFFF` |
| Symbol table | 1,024 entries; 130 are kernel exports |
| Service numbers | 256 slots with stubs; 130 are kernel exports |
| Consoles | 64, each up to 128 × 64 cells |
| Message ports | 16, each a queue of 8 messages of 48 bytes |
| Shared buffers | 32, each up to 2 MiB |
| Path | 255 bytes and a NUL; names 1 to 40 bytes |
| Volumes | 10 adapter targets, each FAT v3 of at most 65,536 sectors |
| Scheduling tick | 10 ms, one tick per slice |

The kernel's own tasks run in supervisor mode on physical addresses, so a fault in kernel code is not contained. The kernel does not check a privileged task's stack headroom before a kernel call.

## Planned

- **ext2-like file system.** FAT-simple v3 is to be replaced by an ext2-like file system under its own specification. Not started.

## Where it lives

| Part | Path |
| --- | --- |
| Kernel ABI specs (deltas, v1 to v20) | [spec/abi/kernel-v1.md](../../spec/abi/kernel-v1.md), [kernel-v2.md](../../spec/abi/kernel-v2.md), [kernel-v16.md](../../spec/abi/kernel-v16.md) to [kernel-v20.md](../../spec/abi/kernel-v20.md) |
| Program objects and the C library | [spec/abi/elf-v1.md](../../spec/abi/elf-v1.md) |
| Disk format and the adapter | [spec/disk/fat-v3.md](../../spec/disk/fat-v3.md), [spec/devices/mmio-v15.md](../../spec/devices/mmio-v15.md) |
| Reset microcode | [microcode/native/init-ram-layout.uasm](../../microcode/native/init-ram-layout.uasm) |
| Boot stage and disk loader | [boot/stage.c](../../boot/stage.c), [boot/disk_stage.c](../../boot/disk_stage.c), [boot/disk.c](../../boot/disk.c) |
| Kernel start and session | [kernel/boot.c](../../kernel/boot.c) (`_start`, `boot`), [kernel/main.c](../../kernel/main.c), [kernel/session.c](../../kernel/session.c), [kernel/shell.c](../../kernel/shell.c) |
| Protected processes | [kernel/protected/](../../kernel/protected/): `process.c`, `image.c`, `pagemap.c`, `exit.c`, `syscall.c`, `services*.c`, `uaccess.c`, `repair.c`, `threads.c` |
| Trapped-device drivers and requests | [kernel/protected/vxd.c](../../kernel/protected/vxd.c) and `vxd_*.c`, [kernel/driver_request.c](../../kernel/driver_request.c) |
| Scheduler, tasks and queues | [kernel/sched.c](../../kernel/sched.c), [kernel/queue.c](../../kernel/queue.c), [kernel/task.c](../../kernel/task.c), [kernel/task_end.c](../../kernel/task_end.c), [kernel/task_wait.c](../../kernel/task_wait.c) |
| Memory | [kernel/memory.c](../../kernel/memory.c), [kernel/heap.c](../../kernel/heap.c), [kernel/slots.c](../../kernel/slots.c), [compiler/runtime/buddy.c](../../compiler/runtime/buddy.c) |
| Program loader | [kernel/load.c](../../kernel/load.c), [kernel/elf.c](../../kernel/elf.c), [kernel/reloc.c](../../kernel/reloc.c), [kernel/symbols.c](../../kernel/symbols.c), [kernel/args.c](../../kernel/args.c) |
| File system and volumes | [kernel/fs.c](../../kernel/fs.c), [kernel/fat.c](../../kernel/fat.c), [kernel/volume.c](../../kernel/volume.c), [kernel/scsi.c](../../kernel/scsi.c), [kernel/disk.c](../../kernel/disk.c), [kernel/path.c](../../kernel/path.c) |
| Consoles and input | [kernel/vcon.h](../../kernel/vcon.h), [kernel/input.c](../../kernel/input.c), [kernel/console_switch.c](../../kernel/console_switch.c) |
| Devices and ownership | [kernel/graphics.c](../../kernel/graphics.c), [kernel/graphics_lend.c](../../kernel/graphics_lend.c), [kernel/graphics_locks.c](../../kernel/graphics_locks.c), [kernel/sound.c](../../kernel/sound.c), [kernel/timing/events.c](../../kernel/timing/events.c) |
| Public header | [kernel/include/kernel.h](../../kernel/include/kernel.h), [kernel/include/driver_ops.h](../../kernel/include/driver_ops.h) |
| Host loading | [simulator/machine/native.odin](../../simulator/machine/native.odin), [fpga/mister/](../../fpga/mister/) |
| Tests | [kernel/test/](../../kernel/test/), [tests/kernel/](../../tests/kernel/), [tests/kernel/protected/](../../tests/kernel/protected/), [tests/integration/kernel/](../../tests/integration/kernel/) |
