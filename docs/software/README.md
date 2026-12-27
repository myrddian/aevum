<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM software

This section explains the software that runs on the ÆVUM 32: the kernel, its API, the libraries, the languages and the programs a user meets, plus the host tools that build them. The [hardware pages](../hardware/README.md) explain the machine underneath. The specifications in [spec/](../../spec) are normative, and where an older spec version and the code disagree, these pages follow the code.

![The ÆVUM software stack: in user mode, programs and applications on top of the shells, GUI desktop and language systems, which use the libraries and the C library, each program in its own protected address space; they reach the kernel through system calls, trapped device accesses and driver requests; in supervisor mode the kernel runs processes and tasks, memory and the MMU, the file system on several volumes, consoles and the device drivers; below are the boot stage, the microcode that defines native ISA v7 with its MMU handlers, and the C17 model or the MiSTer board; on the right, the host toolchain builds programs, disk images and microcode](../diagrams/software-stack.svg)

## The software in one page

- **Boot.** Reset microcode sets up the stacks, and the boot stage checks the kernel and moves it to the top of RAM. The stage either carries the kernel inside it (`kernel.c32n`) or reads `/KERNEL` from the boot disk (the disk loader). The kernel becomes idle task 0 and mounts the volumes. Task 1 turns on protected launch, reads `/SYS/BOOT.CFG`, starts the session program it names (the GUI desktop or the console shell), restarts it if it ends and falls back to `/BIN/SHELL`. See [boot-and-kernel.md](boot-and-kernel.md).
- **Kernel.** The kernel runs in supervisor mode on physical addresses, and every program runs in user mode as a protected process with its own address space, built with the MMU and filled on first touch. A program's threads share its address space and have private stacks. Up to 64 tasks run; scheduling is strict priority across three levels with round robin inside each. One interrupt handler wakes waiting tasks, and the idle task parks the CPU with `WAITIRQ`. Programs reach devices through trapped-device (VxD) drivers and driver requests. One task at a time uses the file system, under a lock, on up to ten volumes of the I/O adapter, and a task waiting for the disk sleeps until IRQ 3. Graphics and sound each have one owning task. See [boot-and-kernel.md](boot-and-kernel.md).
- **Kernel API.** Programs reach the kernel only by name. The kernel exports 130 calls, numbered by a fixed table, and the loader binds a program's imports when it starts it. Call *i* lands on slot *i* at `00002000 + 8·i`, whose stub enters the kernel with `SYSCALL`. Calls use the native v7 calling convention and return one word, negative (`KERR_…`) on failure. The table only grows, so no slot ever moves. See [kernel-api.md](kernel-api.md).
- **Libraries.** Libraries are static ELF objects in `/SYS/LIB` that `LD` copies into each program. `LIBC.O` (strings, memory, a per-program heap; no stdio, no floating point) is always linked. Graphics programs link either the frozen V1-style LIBGFX or the V2-native stack (LIBGFXCORE with LIBDRAW, LIBTEXT, LIBSCENE2 and LIBPP). GUI programs use LIBGUI and the LIBKIT widget toolkit, whose windows send draw lists; sound uses LIBSND. See [libraries.md](libraries.md).
- **Languages.** C and HolyC32 are compiled ahead of time by one compiler, `aevumcc`, which runs on the host and on the machine as `/BIN/CC`. Lisp is a live, compiled world with saved bands, and EMACS is written in it. BASIC and Logo are interpreters for beginners. `cc`, `ld` and `make` all run on the machine, so ÆVUM can build its own software. See [languages.md](languages.md).
- **Programs.** The HolyC32 shell runs programs from `/BIN`, `/DEMO` or the current directory, with pipelines, redirects and background jobs. `/BIN/OBJSERV`, the object server, runs beside the session and tells programs which classes of object there are. The GUI desktop is an ordinary protected program that owns the screen and input; applications talk to it through LIBGUI and LIBKIT. TERM, a LIBKIT terminal with a smooth font, hosts the shell in desktop windows. On V2 the desktop runs commands from a Run box, shows messages in its top bar, lists windows in its System corner and keeps a taskbar on the bottom row. Applications include CREATE, EMACS, MUSIC, PIXEL, BASIC, Logo and the demos. See [programs.md](programs.md).
- **Host toolchain.** One `Makefile` builds the cross tools, then the kernel image and the disk loader, the 32 MiB disk images and the microcode images. The same images run in the Odin desktop and monitor, which drive the C17 model through a versioned C ABI, and on the MiSTer board. The MCP server lets an agent or a developer inspect, debug and exchange files with a running machine. See [toolchain.md](toolchain.md).

## The disk at a glance

| Path | Holds |
| --- | --- |
| `/BIN` | System programs and tools, including `CC`, `LD`, `MAKE`, `SHELL`, `GUI` and `LISP` |
| `/DEMO` | Demos |
| `/SYS` | `BOOT.CFG`, libraries in `LIB`, headers in `INCLUDE`, help pages in `HELP`, themes |
| `/SRC/T` | A small project to build on the machine: `cd /SRC/T`, `make`, `./HELLO` |
| `/SRC/KIT` | A small LIBKIT desktop program to build on the machine: `cd /SRC/KIT`, `make`, `./NOTES` |
| `/HOME` | Personal files; on a machine with a user disk in target 2, that volume |
| `/BOOT` | With the split images, the boot volume that holds `/KERNEL` |
| `/WORK` | Files shared with the host through the MCP server |

[programs.md](programs.md#the-disk-layout) has the full layout and which image holds what.

## Reading order

1. [boot-and-kernel.md](boot-and-kernel.md): boot, protected processes, tasks and scheduling, memory, consoles, the file system and its volumes, loading programs, device ownership.
2. [kernel-api.md](kernel-api.md): every kernel call, grouped by area.
3. [libraries.md](libraries.md): the C library and the system libraries, and which one to use.
4. [languages.md](languages.md): C, HolyC32, Lisp, BASIC and Logo, and how a program is built.
5. [programs.md](programs.md): the shell, the tools, the applications and the GUI desktop.
6. [toolchain.md](toolchain.md): the host side: building, testing, images, the simulator and the MCP server.

[docs/decisions.md](../decisions.md) explains why the software is shaped this way.

## Diagrams

| Diagram | Shows |
| --- | --- |
| [software-stack.svg](../diagrams/software-stack.svg) | The whole software stack |
| [boot-sequence.svg](../diagrams/boot-sequence.svg) | Power-on to the session, from the embedded kernel or the boot disk, with the failure paths |
| [kernel-tasks.svg](../diagrams/kernel-tasks.svg) | Tasks, the user exit, the scheduler and the interrupt handler, and a file call waiting for the disk |
| [kernel-call.svg](../diagrams/kernel-call.svg) | One system call from a protected program, and how it was bound at load time |
| [library-layers.svg](../diagrams/library-layers.svg) | How the libraries layer on the C library, the kernel and the devices |
| [build-pipeline.svg](../diagrams/build-pipeline.svg) | From source to a running program, on the host and on the machine |
| [desktop-session.svg](../diagrams/desktop-session.svg) | What runs in a GUI session: TERM, LIBKIT draw lists, the Run box and the taskbar |
| [host-tools.svg](../diagrams/host-tools.svg) | The host tools, the images they build and where the images run |

## Planned

Approved, not yet built:

- The Lisp REPL becomes the system shell, and a HolyC32 REPL follows in the same spirit.
- An ext2-like file system replaces FAT v3, under its own specification.
