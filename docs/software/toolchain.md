<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Host toolchain, simulator and MCP

The host side of ÆVUM is everything that runs on a developer's computer rather than on the ÆVUM 32. One top-level `Makefile` builds the cross tools: the C and HolyC32 compiler, the linker, `make`, the disk tool and the microassembler. It then uses them to turn the source tree into three kinds of image: native images (the kernel image and the disk loader), disk images and microcode images. The same images boot in the simulator, where an Odin host drives the C17 hardware model through a versioned C ABI, and on the MiSTer board. An MCP (Model Context Protocol) server and a headless monitor give agents and scripts the same view of a running machine that a person gets at the desktop.

![Host tool flow: the source tree feeds aevumcc, aevum-ld and aevum-make, aevum-disk and aevum-microasm; their outputs are kernel.c32n and the disk loader, the FAT v3 disk images including the split boot, system and user disks, and the plain and MMU microcode images, which load into the simulator hosts (Odin host over C ABI v23 over the C17 model) and are copied to the MiSTer board; aevum-mcp attaches to the running desktop for an MCP client, and the monitor saves and restores snapshots](../diagrams/host-tools.svg)

Tools and files carry the `aevum` prefix.

## What the host needs

| Need | Used for |
| --- | --- |
| A C17 compiler (`cc`, Apple Clang on the reference Mac, MSVC or Clang on Windows) | The hardware model, the compiler, `ld` and `make` |
| Odin `dev-2026-06` | The simulator hosts, MCP server, microassembler, native assembler, disk tool and font generator |
| GNU Make | Every build. The reference Mac uses the system Make 3.81 |
| SDL2 and `sdl2-config` | The desktop only. The core tools, the monitor and MCP build without it |
| Python 3 | Demo art and music for the system disk, and some integration tests |
| jq 1.7 or later | The protocol tests that check MCP and monitor JSON |

Choose other toolchains with `CC`, `AR` and `ODIN` on the `make` command line. [Building](../guide/building.md#unix-builds) lists the exact reference versions.

**macOS and `PATH`.** Two common setups put a tool ahead of the system one. Homebrew binutils puts GNU `ar` first, and Apple's linker rejects the archives it writes. The `Makefile` handles this already: on Darwin it uses `/usr/bin/ar` unless you set `AR` yourself. An older `jq`, such as jq 1.6 from Anaconda, rejects syntax the protocol tests use, and `make test` then fails in the monitor test for reasons that have nothing to do with your change. Run with the system tools first in that case:

```sh
PATH="/usr/bin:$PATH" make test
```

**Windows x64.** [Build-Windows.ps1](../../Build-Windows.ps1) runs the whole Windows build from an ordinary x64 PowerShell 7.3 session. It finds the Visual Studio C++ compiler and SDK, fetches Clang, Odin, GNU Make, BusyBox and Python through [scripts/setup-windows.ps1](../../scripts/setup-windows.ps1), builds through [make/windows.mk](../../make/windows.mk), tests the desktop and packs a ZIP with `Start Desktop.cmd`. `-Avx2` builds an AVX2 package and `-TestOnly` retests an existing build. The `--listen` attach socket is not available on Windows. [Building](../guide/building.md#windows-x64) has the full option list.

## Building

Everything lands in `build/`. `make clean` removes that directory.

| Target | What it builds |
| --- | --- |
| `make` (`all`) | The host tools (`aevumcc`, `aevum-ld`, `aevum-make`, `aevum-disk`, `aevum-microasm`, `aevum-native`), the monitor and MCP server, `build/kernel.c32n`, `build/shell.img` and the desktop images. SDL is not needed |
| `make desktop` | Adds `build/aevum-desktop`, the SDL launcher |
| `make run-gui` | Opens `build/default.img` in the desktop: the V2 object desktop at 1024 × 768 |
| `make run-shell` | Opens `build/shell.img`: the V2 text console. Type `gui` to start the desktop from it |
| `make build/X` | Any single tool, image or object, for example `make build/aevum-mcp` |
| `make check` | The structure check, [scripts/check-structure.sh](../../scripts/check-structure.sh): the file and function size limits of the [coding standard](../coding-standard.md) |

The run targets use volatile disks, so nothing a session writes survives it. For lasting work, copy `build/default.img` to a disk of your own and pass that with `--disk` (see [Disk sessions](#disk-sessions)).

Two build switches matter day to day:

- **`CPU_PGO`.** On macOS with Clang's profiling runtime, the first build trains the CPU and memory model on headless Robo-Soccer and graphics-panel runs and recompiles them with the measured branch profile ([make/cpu-pgo.mk](../../make/cpu-pgo.mk)). The profile is kept under `build/pgo/` until its inputs change. `make CPU_PGO=0` gives an untrained build. Guest timing does not change, only host speed.
- **`AEVUMCC_SSA`.** `1`, the default, builds `aevumcc` with the SSA (static single assignment) optimiser on. `0` makes the older frame-based path the default. Changing it rebuilds the compiler and everything it compiled ([decision](../decisions.md#ssa-by-default)).

### The make/ fragments

The top-level `Makefile` holds the core recipes and includes one fragment per larger subsystem, so each stays within the size limits:

| Fragment | Covers |
| --- | --- |
| [cpu-pgo.mk](../../make/cpu-pgo.mk) | Profile-guided build of the CPU and memory model |
| [volumes.mk](../../make/volumes.mk) | The disk loader and the split images: `boot0.rom`, `boot1.rom`, `boot0.vhd`, `system0.vhd`, `user0.vhd` |
| [graphics-core.mk](../../make/graphics-core.mk), [libmath.mk](../../make/libmath.mk) | The V2 graphics libraries (CORE, the scene builder, drawing, text, pixel programs) and the lookup tables |
| [gui.mk](../../make/gui.mk), [kit.mk](../../make/kit.mk), [term.mk](../../make/term.mk) | The GUI session program, LIBGUI, the draw lists, the LIBKIT toolkit, TERM and the `run-*` targets |
| [objserv.mk](../../make/objserv.mk) | The object server, LIBOBJ, the class files and their tests |
| [logo.mk](../../make/logo.mk), [dsp.mk](../../make/dsp.mk) | Logo and the synth DSP tools and instruments |
| [afterglow.mk](../../make/afterglow.mk), [liquid.mk](../../make/liquid.mk), [gravitas.mk](../../make/gravitas.mk), [overtone.mk](../../make/overtone.mk), [patchbay.mk](../../make/patchbay.mk) | The bundled demos and their data |
| [managed-bench.mk](../../make/managed-bench.mk) | Graphics benches |
| [windows.mk](../../make/windows.mk) | Native Windows builds of the host tools, used by `Build-Windows.ps1` |

## Testing

| Target | When | What it runs |
| --- | --- | --- |
| `make test` | Before every commit | `make check`, then every suite that finishes in under 60 seconds: component tests of the C model, the tools, the compiler, the kernel, the libraries, MCP and headless guest sessions. It runs `TEST_JOBS` (4) at a time whatever `-j` says. These include `test-mmu-model` (the MMU guests on the reference model), `test-mmu-kernel-model` (the protected test kernel's system calls, faults and drivers) and `test-volumes` (the disk loader, three targets, the `/KERNEL.OLD` fallback and per-volume writes) |
| `make test-desktop` | When desktop code changed | Desktop attach and workspace tests with dummy SDL drivers |
| `make test-slow` | Through `test-all` | The longer kernel shell, game and saved Lisp world suites |
| `make test-all` | Once before a branch is offered for merge | `test`, `test-slow`, `test-desktop` and the desktop media checks, also `TEST_JOBS` at a time |
| `make test-selfhost` | Only when asked | Builds the compiler on the guest from `selfhost.img` in the monitor and checks that its objects match the host build byte for byte. It takes about 14 minutes |

Every suite belongs to exactly one of `test` and `test-slow`. All of them run the `v2` display, the one that the FPGA has. The obsolete `emulator_1` and `emulator_2` profiles have no tests; only some benches and demos still use them. Most integration tests are shell or Python scripts in [tests/integration/](../../tests/integration/) that boot the real kernel in `aevum-mcp` or the monitor, type at the console and compare what comes back.

**Benches** (`make bench-*`, the programs in `tools/*bench/`) are measurement tools, not tests: they report clocks, frame rates and costs and do not pass or fail. Record their results in [archive/research/perf-log.md](../../archive/research/perf-log.md).

## Compiler, linker and make

`aevumcc` compiles C and HolyC32 for the ÆVUM 32. It accepts a strict C99 subset, with no floating point, no `long long` and no variable-length arrays, and HolyC32 for `.HC` files or with `-HC`. It is written in that same subset and reaches the host only through [compiler/sys.h](../../compiler/sys.h). The host build links [sys_host.c](../../compiler/sys_host.c), and the guest build of the same sources, `/BIN/CC`, links [sys_aevum.c](../../compiler/sys_aevum.c). One source tree therefore gives both the cross compiler and the native one ([decision](../decisions.md#one-compiler-for-c-and-holyc32)). [languages.md](languages.md) describes the languages themselves.

`aevumcc FILE -o OUT.o` writes one ELF32 relocatable object for packed native ISA v7, the only target. `--compile-all` compiles several files as one program and writes a C32N image directly. `--check` parses and checks without writing. Run `build/aevumcc` with no arguments for the full option list.

`aevum-ld` links objects into a program, the kernel or a library:

```text
ld [--libc FILE | --nostdlib | --library] [--export NAME]... -o OUT OBJ...
```

On the host a link must name its C library (`--libc build/libc.o`) or opt out with `--nostdlib`. On the guest, `/BIN/LD` uses the system disk's library by default. Linked programs are still ELF objects: the kernel is the only runtime linker and binds each import to its export's slot when it loads the program into a protected process ([decision](../decisions.md#programs-are-elf-objects-linked-by-the-kernel), [elf-v1](../../spec/abi/elf-v1.md)).

`aevum-make` is a small `make` with variables, explicit rules and directly run commands, but no shell, no pattern rules and no quoting. On the guest it compares FAT change stamps ([make-v1](../../spec/tools/make-v1.md)). The host build uses GNU Make. `aevum-make` exists on the host so that its tests run there and so that the guest's `/BIN/MAKE` comes from the same source ([decision](../decisions.md#one-object-per-file-with-ld-and-make-on-the-machine)).

### How the kernel image is built

1. `aevumcc -nostart --isa=7` compiles each kernel file in `kernel/` to `build/kernel-objs/…`.
2. `aevum-ld --nostdlib` links them into `build/kernel.o`, an ELF object. Keep it: the hosts take it with `--symbols build/kernel.o` to name kernel code in the debugger and in profile reports.
3. [scripts/words2c.sh](../../scripts/words2c.sh) turns that object into a C array.
4. `aevumcc --compile-all` compiles the boot stage, [boot/stage.c](../../boot/stage.c), with the kernel's ELF relocator and the array into `build/kernel.c32n`, and the build appends the 16-byte suffix `CONS32:MMU:USER1`, which tells a host to load the MMU microcode.

At boot the stage relocates the embedded kernel and jumps to it. The disk loader, `build/disk-loader.c32n`, is the same stage built from [boot/disk_stage.c](../../boot/disk_stage.c) without the array: it reads `build/kernel.o`, stored as `/KERNEL` on the boot disk, from disk target 0. `make CC=clang split-images` builds it as `boot0.rom`, with the MMU microcode as `boot1.rom` and the three disks of [the split images](programs.md#disk-images). [boot-and-kernel.md](boot-and-kernel.md) continues from there.

Programs follow the same first two steps: compile each file, then `aevum-ld --libc build/libc.o` into `build/programs/NAME`. Libraries such as LIBGFX and LIBKIT are linked objects that `aevum-disk` puts in `/SYS/LIB` ([libraries.md](libraries.md)).

## Images and the tools that make them

| Image | Format | Made by | Loaded by |
| --- | --- | --- | --- |
| `build/kernel.c32n` | C32N native image: header `C32N 07`, then packed code ([packed-native-v6](../../spec/abi/packed-native-v6.md), [native-v7](../../spec/isa/native-v7.md)), with the suffix `CONS32:MMU:USER1` | `aevumcc --compile-all` | The simulator hosts, or the MiSTer menu as `Kernel.c3n` |
| `build/disk-loader.c32n`, copied as `build/boot0.rom` | C32N native image with the same suffix | `aevumcc --compile-all` | The MiSTer core as its native loader; `make test-volumes` |
| `build/default.img`, `shell.img`, `system0.vhd`, `boot0.vhd`, `user0.vhd` | 32 MiB disk, 65,536 sectors of 512 bytes, FAT v3 ([fat-v3](../../spec/disk/fat-v3.md)) | `aevum-disk` | `--disk FILE` or `--disk N=FILE`, or the MiSTer menu's disk slots |
| `build/native-stack-v6.c32u` | C32U microcode image: control store and dispatch table ([format-v4](../../spec/microcode/format-v4.md)) | `aevum-microasm` | Built into every simulator host |
| `build/native-stack-v6-mmu.c32u`, copied as `build/boot1.rom` | C32U microcode image with the MMU handlers | `aevum-microasm` | Built into every simulator host and chosen by the kernel's suffix; the MiSTer core |
| `*.c32s` | Machine snapshot ([format-v21](../../spec/snapshots/format-v21.md), or [format-v22](../../spec/snapshots/format-v22.md) for a protected machine) | `aevum-monitor --save` | `aevum-monitor --restore` |

### aevum-disk

`aevum-disk` builds and edits disk images on the host. Each call runs one command, and a failed command leaves the image untouched:

```text
aevum-disk IMAGE format | ls [-l] PATH | mkdir PATH | rm PATH | rename FROM TO | upgrade
aevum-disk IMAGE put|write|append HOSTFILE PATH | get PATH HOSTFILE
```

`format` creates an empty 32 MiB FAT v3 image. `put` copies a new file in, and `write` replaces one that exists. The `Makefile` builds every system disk this way: `system-v1.img` from scratch, then `system-v2.img`, then `shell.img` and the desktop images as copies of it. To add your own file to a disk, close the simulator first, then run, for example, `build/aevum-disk my.img put build/HELLO /BIN/HELLO`. The tool's output is checked byte for byte against what the kernel writes ([decision](../decisions.md#fat-simple-file-system)). The kernel mounts a FAT v3 volume of at most 65,536 sectors, so a larger image gains nothing ([decision](../decisions.md#one-scsi-style-adapter-for-every-disk-owner), [disks and their sizes](../hardware/devices.md#disks-and-their-sizes)).

### aevum-microasm

`aevum-microasm SOURCE.uasm > PROGRAM.c32u` assembles microcode. The native instruction set is microcode in [microcode/native/](../../microcode/native/): `stack-v6.uasm` includes the shared files and gives `build/native-stack-v6.c32u`, and `stack-v6-mmu.uasm`, assembled by a build of the tool with the MMU (memory management unit) fields enabled, gives `build/native-stack-v6-mmu.c32u`, whose handlers run protected programs. The microword fields and the image layout live in Odin in [microcode/](../../microcode/), which the simulator shares. Simulator hosts embed both images at build time and load the MMU image for a native image that ends with `CONS32:MMU:USER1`, so changing microcode means rebuilding the hosts ([decision](../decisions.md#dispatch-and-microcode-images), [microcode images](../hardware/cpu.md#microcode-images)).

### Smaller tools

| Tool | Source | Purpose |
| --- | --- | --- |
| `aevum-native asm FILE.s32` / `disasm FILE.c32n` | [toolchain/native/](../../toolchain/native/), [native/](../../native/) | Assemble or disassemble hand-written packed native code. The `native/` package holds the opcode table, packing and image format shared with the simulator |
| `aevum-dsp asm`, `check`, `disasm`, `profile` | [toolchain/dsp/](../../toolchain/dsp/README.md) | Assemble and check synth DSP instrument images (`.DSP`) ([synth-dsp-v2](../../spec/devices/synth-dsp-v2.md)) |
| `aevum-fontgen [--bin]` | [tools/fontgen/](../../tools/fontgen/) | Turn [assets/font8x16.txt](../../assets/font8x16.txt) into the boot font header and binary |
| `aevum-lispcache` | [tools/lispcache/](../../tools/lispcache/) | Run the Lisp compiler on the host to prebuild native Lisp modules and bands for the disk |
| `aevum-modgen` | [tools/modgen/](../../tools/modgen/) | Generate the test tracker module `test.mod` |
| `aevum-gfxdiff` | [tools/gfxdiff/](../../tools/gfxdiff/) | Boot one disk on two graphics profiles and compare frames at guest checkpoints. Only the opt-in `compare-*` and `bench-pp-v2` targets use it |

## The simulator

The simulator is a family of Odin programs over one machine library and one C library.

| Part | Source | Role |
| --- | --- | --- |
| C17 model | [hardware/](../../hardware/) → `build/libaevum.a` | CPU, memory, bus and devices. It owns every clock edge and keeps its state in storage the host provides |
| Bindings | [simulator/bindings/](../../simulator/bindings/) | Odin declarations of the C entry points, constants and the ABI version |
| Machine | [simulator/machine/](../../simulator/machine/) | Creates and configures a machine, loads images, runs clock batches, schedules VBlanks, serves the disk, saves snapshots, profiles and reads kernel records |
| Host files | [simulator/hostfile/](../../simulator/hostfile/) | Locks a disk image's directory and replaces output files atomically, so a crash never leaves half a disk |
| Desktop | [simulator/desktop/](../../simulator/desktop/) → `aevum-desktop` | SDL window, sound and input in real time, plus the attach socket |
| Monitor | [simulator/monitor/](../../simulator/monitor/) → `aevum-monitor` | Headless, reproducible runs with a clock budget, traces, frame and audio capture and snapshots |
| Debugger | [simulator/debugui/](../../simulator/debugui/), [simulator/debugview/](../../simulator/debugview/) | The desktop's second window: CPU, code, stacks, memory, I/O, tasks and graphics panes |

C owns the hardware and Odin owns the host: allocation, scheduling, presentation and transports ([decision](../decisions.md#c-owns-hardware-odin-owns-the-host)). The desktop runs guest clocks in batches for each 60 Hz frame and must sustain 16 million guest clocks per second, the reference CPU timing, on the reference Mac ([decision](../decisions.md#sdl-desktop-and-headless-monitor)).

### Desktop

```text
aevum-desktop [--disk FILE [--disk-out FILE | --disk-volatile]] [--disk N=FILE ...] [--disk-ro N=FILE ...]
               [--symbols build/kernel.o] [--listen SOCKET] [--debug] [--graphics v2|emulator_1|emulator_2]
               [--ram-mib N] [--once] [--vblanks N] [--frame FILE] [--hotspots FILE] build/kernel.c32n
```

The machine defaults to `--graphics v2`, the MiSTer contract, with 32 MiB of RAM; a V2 machine accepts `--ram-mib 16` or `32`. `emulator_1` and `emulator_2` are compatibility profiles kept for old builds and differential tests ([decision](../decisions.md#v2-is-the-only-graphics-hardware-owner)). F12 opens and closes the debugger window, and `--debug` starts with it open and paused before the first instruction. Pausing stops the clocks, so debugging never changes a run's outcome ([decision](../decisions.md#host-debugger)). `--once --vblanks N --frame FILE` runs a fixed number of frames and saves the last one, which tests use with dummy SDL drivers. `--hotspots FILE` writes a sampled report of where native code spends its time.

### Monitor

`aevum-monitor` runs the same machine without a window. It takes a microcode image (`PROGRAM.c32u`), a native image (`--native PROGRAM.c32n`) or a snapshot (`--restore FILE`), and a budget: `--clocks N`, `--max-clocks N` or `--vblanks N`. It prints the final CPU state and can write the text screen (`--text`), a frame (`--frame`), audio (`--wav`), a native profile (`--profile`, `--hotspots`), a graphics profile (`--gfx-profile`) and the V2 frame timeline (`--gfx-timeline`). `--trace-micro` traces every microinstruction. `--mmu FILE` runs a native guest with the protected profile and those handlers. It takes the same disk options as the desktop. Run it with no arguments for the full usage.

### Disk sessions

A disk passed with `--disk FILE` is the I/O adapter's target 0, and it is writable. By default the session saves to that file. `--disk-out FILE` saves to a separate image, and `--disk-volatile` keeps changes only while the session runs. The host checkpoints whole guest filesystem changes and refuses to overwrite an image that changed outside the session. Run only one simulator per writable image.

`--disk N=FILE` puts a host file in adapter target N, 1 to 9, and `--disk-ro N=FILE` puts one there read-only. The host serves those targets block by block, writes them back when the session ends, and leaves them out of snapshots. With a disk in target 1 the kernel mounts it as `/` and target 0 as `/BOOT` ([volumes](boot-and-kernel.md#volumes)).

## The C ABI

Odin reaches the model only through the C ABI declared in [hardware/include/aevum.h](../../hardware/include/aevum.h), [aevum_machine.h](../../hardware/include/aevum_machine.h) and [aevum_devices.h](../../hardware/include/aevum_devices.h). The current version is 23. `AEVUM_ABI_VERSION` in C and `ABI_VERSION` in [simulator/bindings/cpu.odin](../../simulator/bindings/cpu.odin) must agree, and the machine refuses to start when `aevum_cpu_abi_version()` reports another value.

The ABI uses plain integers and pointers only. The host asks for the state size and alignment, allocates the storage, and calls `aevum_cpu_init`, `aevum_cpu_configure` and `aevum_cpu_load_program`. It then advances time with `aevum_machine_run` or `aevum_machine_step` and reads state back through `aevum_cpu_observe`, the scratchpad and stack readers and the device inspection calls. The host changes hardware state only between clock edges. The model holds no files, sockets, windows or protocol messages. [c-odin-v23](../../spec/abi/c-odin-v23.md) is the latest delta, and like every ABI spec it adds to the versions before it. It adds `aevum_cpu_configure_mmu`, which selects the protected profile of the CPU, and the I/O adapter's host calls `aevum_adapter_mount`, `aevum_adapter_request`, `aevum_adapter_reply` and `aevum_adapter_slot`, through which the host serves disk targets from its own files between clock edges.

## Snapshots

A snapshot holds a versioned header, every scalar CPU field including any pending bus request, and the raw RAM and device payloads. A restore therefore continues at the exact clock edge without replaying anything ([decision](../decisions.md#clock-exact-snapshots)). The current format is v21, header `43 33 32 53 15 00 00 00`, whose device payload ends with the I/O adapter's state ([format-v21](../../spec/snapshots/format-v21.md)). A machine with the protected profile writes v22, header byte `16`, whose CPU block adds the MMU state ([format-v22](../../spec/snapshots/format-v22.md), `SNAPSHOT_VERSION` in [snapshot.odin](../../simulator/machine/snapshot.odin)). Host-served disk targets and a transfer in flight are not saved. A snapshot restores only into a machine with the same RAM size.

The monitor is the only host that saves and restores snapshots:

```sh
build/aevum-monitor --graphics emulator_2 --clocks 5 --save build/pending.c32s build/memory-demo.c32u
build/aevum-monitor --restore build/pending.c32s
```

The V2 graphics profile has no serializable device payload, so a full-machine snapshot works only on the compatibility profiles. The monitor refuses `--save` on a fresh V2 machine.

## The MCP server

`aevum-mcp` speaks JSON-RPC 2.0 over standard input and output with the MCP 2025-11-25 lifecycle. One process owns one machine and serves one request at a time. It is built from [mcp/](../../mcp/) over the same machine library as the monitor ([decision](../decisions.md#mcp)). It runs in one of two modes:

```text
aevum-mcp build/kernel.c32n --disk build/shell.img [--disk-out FILE | --disk-volatile] [--disk N=FILE ...] [--symbols build/kernel.o]
aevum-mcp --attach SOCKET
```

Standalone, it creates its own headless machine, which advances only when a tool runs clocks. With `--attach` it drives a running desktop started with `--listen SOCKET`, and the desktop serves at most one bounded request per frame. A person and an agent can then take turns on the same machine, and the debugger window stays live.

| Group | Tools |
| --- | --- |
| Machine | `machine_reset`, `run_clocks`, `run_until`, `step_native`, `step_microinstruction`, `breakpoint_set`, `breakpoint_clear`; with a desktop also `machine_pause`, `machine_resume`, `machine_status` |
| Inspect | `cpu_inspect`, `memory_read`, `memory_write`, `stack_read`, `scratch_read`, `video_inspect`, `frame_read`, `glyph_read`, `sound_inspect`, `sound_measure`, `sequencer_state` |
| Kernel | `crash_report`, `task_list`, `symbol_lookup` |
| Console | `console_type`, `console_read`, `console_list`, `console_cells`, `console_send`, `input_push`, `mailbox_send`, `mailbox_receive` |
| Files | `fs.list`, `fs.read`, `fs.write`, `fs.stat`, `fs.mkdir`, `fs.search`, `elf.inspect`, `disk.status`, `disk.checkpoint` |
| Run | `guest.run` |
| Profile | `profile_start`, `profile_read`, `profile_stop`, `gfx_profile`, `gfx_timeline`, `gfx_timeline_detail` |

The kernel tools read only documented records that the kernel info block at `00001000` points to, and refuse a block with the wrong magic or version ([kernel-api.md](kernel-api.md)).

**File exchange through `/WORK`.** The `fs.*` tools reach only `/WORK` on the guest disk. The running kernel does the file work through the [workspace bridge](../../spec/abi/workspace-v1.md), a request record in guest RAM, so the host never edits the mounted filesystem behind the kernel's back. Data travels as base64. `fs.read` returns up to 2,048 bytes at a time, with a version you can pass back as `ifVersion`. `fs.write` takes up to 8 KiB per call and 256 KiB per file, in chunks tied together by an `uploadId`, and creates a file when `ifVersion` is 0. A paused desktop must be resumed before the file tools work. `disk.status` and `disk.checkpoint` report and force the save of the disk session.

**Running programs.** `guest.run` starts a guest program, or a Lisp source file through the native compiler, on a private console, waits for it and returns its first 2,048 bytes of output and its exit code. `cwd` defaults to `/WORK`, `timeoutMs` to 30,000 guest milliseconds (1 to 60,000), and `logPath` saves up to 256 KiB of output to a file under `/WORK`.

**Connecting a client.** Register the server with any MCP client that launches stdio servers. To share a live desktop on macOS or Linux, create a private socket directory, register the attach command once and start the desktop with the same path:

```sh
make build/aevum-desktop build/aevum-mcp build/kernel.c32n build/default.img
mkdir -m 700 -p "$HOME/.aevum-live"
claude mcp add aevum-live -- "$PWD/build/aevum-mcp" --attach "$HOME/.aevum-live/desktop.sock"
cp -n build/default.img "$HOME/work.img"
build/aevum-desktop --listen "$HOME/.aevum-live/desktop.sock" --disk "$HOME/work.img" build/kernel.c32n
```

The bridge reconnects on the next request after the desktop restarts. The desktop removes the socket on a clean exit. After a forced exit, remove the stale socket once you are sure the old desktop is gone.

## A typical loop

1. **Edit** a program, for example `examples/` or `system/`, or a kernel file in `kernel/`.
2. **Build** the pieces you touched: `make build/kernel.c32n` for the kernel, or compile and link the program with `build/aevumcc` and `build/aevum-ld`.
3. **Make an image.** `make build/default.img` rebuilds the standard disks. For a personal disk, `build/aevum-disk my.img put build/HELLO /BIN/HELLO` adds one program without rebuilding everything.
4. **Run** it in the desktop, `build/aevum-desktop --disk my.img --symbols build/kernel.o build/kernel.c32n`, and use it as a person would.
5. **Inspect.** Press F12 for the debugger, or let an agent attach through MCP: `fs.write` the source into `/WORK`, compile it on the guest with `guest.run` of `/BIN/CC`, run the result, and read `crash_report` and `task_list` if it fails. For reproducible numbers, run the same disk headless in `aevum-monitor` with a clock budget.
6. **Test** with `make test` before committing.
7. **Run on hardware.** Build the core, run `make CC=clang split-images`, and copy `boot0.rom`, `boot1.rom`, `boot0.vhd`, `system0.vhd` and `user0.vhd` to the SD card as described in [fpga/mister/README.md](../../fpga/mister/README.md#protected-disk-boot). Loading `build/kernel.c32n`, `build/native-stack-v6-mmu.c32u` and one disk image by hand from the menu also works ([mister.md](../hardware/mister.md#installing-on-a-mister)). The kernel, microcode and disks must come from the same build.

## Limits

- `aevum-disk` formats only 32 MiB images and cannot grow one, and the kernel mounts FAT v3 volumes of at most 65,536 sectors.
- Full-machine snapshots do not cover the V2 graphics profile.
- The attach socket is a Unix socket, so attached MCP does not work on Windows. Standalone MCP does.
- An MCP file transfer moves at most 8 KiB per call and 256 KiB per file, and `guest.run` waits at most 60,000 guest milliseconds.
- The FPGA core has no `Makefile` target. It is built by `fpga/mister/build.ps1` with Quartus ([building the core](../hardware/mister.md#building-the-core)).
- The reference model times the CPU at 16 MHz. The board runs it at 32 MHz, so wall-clock results differ between the two.

## Planned

These are approved but not finished. None of them exists yet.

- **New file system.** FAT v3 will be replaced by an ext2-like file system under its own spec. `aevum-disk` and the workspace bridge will follow it.
- **HolyC REPL.** A HolyC prompt that, like the Lisp REPL, acts as a system shell.

## Where it lives

| What | Path |
| --- | --- |
| Build | [Makefile](../../Makefile), [make/](../../make/), [Build-Windows.ps1](../../Build-Windows.ps1), [scripts/](../../scripts/) |
| Boot stage and disk loader | [boot/](../../boot/), [make/volumes.mk](../../make/volumes.mk) |
| Compiler | [compiler/](../../compiler/), runtime in [compiler/runtime/](../../compiler/runtime/) |
| Linker and make | [tools/ld/](../../tools/ld/), [tools/make/](../../tools/make/), [spec/tools/make-v1.md](../../spec/tools/make-v1.md), [spec/abi/elf-v1.md](../../spec/abi/elf-v1.md) |
| Disk tool | [toolchain/disk/](../../toolchain/disk/), [spec/disk/fat-v3.md](../../spec/disk/fat-v3.md) |
| Microassembler | [toolchain/microassembler/](../../toolchain/microassembler/), [microcode/](../../microcode/), [spec/microcode/format-v4.md](../../spec/microcode/format-v4.md) |
| Native assembler | [toolchain/native/](../../toolchain/native/), [native/](../../native/), [spec/isa/native-v7.md](../../spec/isa/native-v7.md) |
| DSP tools | [toolchain/dsp/](../../toolchain/dsp/), [spec/devices/synth-dsp-v2.md](../../spec/devices/synth-dsp-v2.md) |
| Other tools and benches | [tools/](../../tools/), [archive/research/perf-log.md](../../archive/research/perf-log.md) |
| C model and ABI | [hardware/](../../hardware/), [hardware/include/aevum.h](../../hardware/include/aevum.h), [spec/abi/c-odin-v23.md](../../spec/abi/c-odin-v23.md), [spec/microarchitecture/protected-profile-v1.md](../../spec/microarchitecture/protected-profile-v1.md) |
| Simulator | [simulator/](../../simulator/) |
| Snapshots | [simulator/machine/snapshot.odin](../../simulator/machine/snapshot.odin), [spec/snapshots/format-v21.md](../../spec/snapshots/format-v21.md), [spec/snapshots/format-v22.md](../../spec/snapshots/format-v22.md) |
| MCP | [mcp/](../../mcp/), [spec/abi/workspace-v1.md](../../spec/abi/workspace-v1.md), [spec/abi/gfx-profile-v1.md](../../spec/abi/gfx-profile-v1.md) |
| Tests | [tests/components/](../../tests/components/), [tests/integration/](../../tests/integration/), [tests/selfhost/](../../tests/selfhost/) |
| Board | [fpga/mister/](../../fpga/mister/README.md), [docs/hardware/mister.md](../hardware/mister.md) |
