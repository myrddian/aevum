<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Debugging and profiling

How to use the desktop debugger, profile native code, and pause and resume a machine.

## The debugger

The desktop has a debugger in a second window ([ADR 0014](../../archive/adr/0014-host-debugger.md)). Press F12 to open or close it. `--debug` opens it at start, paused before the first instruction:

```sh
make build/kernel.c32n build/kernel.o build/default.img build/cons32-desktop
build/cons32-desktop --debug --disk build/default.img --symbols build/kernel.o build/kernel.c32n
```

Right-click a disassembly row and choose **Symbol details**. The details show the symbol and
offset, target and shim addresses, and the original ELF symbol and section offset when the matching
kernel object is loaded. `sym` follows the PC, `sym ADDR` pins an address, and `sym off` hides the details.

`--symbols build/kernel.o` gives the debugger the kernel object's symbol table, so it names every kernel function and static object, not only the exports. Without it, code the kernel does not export is shown as the nearest export below it, such as `TaskArgv+84`, or as no symbol when none lies below it. The object's statics, named `__S<id>_name` in it, are shown as `name`, and either form finds them. Functions and objects of `.text`, `.data` and `.bss` count, local or global; section symbols and the compiler's unnamed literals (`__D<id>`) do not. They are placed as the boot stage placed the kernel, from `__kernel_start` in info block v2, and are used only when the object is the running kernel's: its size must match the kernel's region, and every export the kernel gives in that region must start one of the object's functions. An object from another build, such as a `build/kernel.o` newer than a restored snapshot, places nothing, and the host says so once on stderr, so names come from the exports alone rather than being wrong. A file that is not an ELF v1 object is a usage error.

The window shows six panes (Disassembly, CPU, Memory, Stacks, Tasks and I/O) above three lines. The command row holds the command line, or the last result, and the `Run`, `Pause`, `Step`, `Over` and `To` buttons at its right end. Below it, a line says what the mouse does, and the who line shows the run state, clock, task, PC and frame rate. The rate shows `-` until it has been measured.

The I/O pane shows the interrupt controller, both timers, the input FIFO, the disk controller,
both mailbox slots, video and sound. The video rows include Copper list selections and faults,
buffering, front pages, pending flips and the Blitter countdown. Sound masks are hexadecimal with one bit
per sample channel or synth voice, starting with bit 0. The sequencer rows show each channel's state, list position, fetched command words and wait
condition. The pane samples the current device state without advancing clocks or consuming
queued input or mail. Use the mouse wheel over the pane to see hidden rows.

Native breakpoints follow CPU opcode dispatch. The sequencer has passive list and physical-latch
inspection through the I/O pane, `--sequencer-state` in the monitor and `sequencer_state` in MCP.
Legacy bus traces report CPU presentations only. Host RAM edits overlapping the list, descriptor
or data range of an active channel are rejected in full.

With the debug window focused, F5 runs or continues, Shift+F5 pauses, F10 steps over and F11 steps one native instruction. Holding F10 does not start a new step over while one is still running. Other typing goes to the command line, whose commands are `run`, `pause`, `step [n]`, `over`, `go ADDR`, `break ADDR`, `clear ADDR`, `mem ADDR`, `dis ADDR` and `help [2]`. ADDR is hex when it is valid hex, with an optional `0x`, so `ADD` is a number. Any other ADDR is a kernel symbol name, and `@name` always means a symbol, so `@ADD` finds a function called `ADD`. Each button runs the command of the same name. `To` runs to the selected disassembly line, or says `select a line first`.

On a disassembly line the left button selects the line, marked `>`, and toggles a breakpoint. The middle button runs to the line, and the right button selects it and opens a menu. On a memory or stack word the middle button follows the word's value: the Memory pane opens at the address the word holds. While the debug window has focus, no key reaches the guest, and keys held in the game window are released for the guest when the focus leaves it.

When a breakpoint is hit, a step over or run to arrives, a trap is delivered in a stepped-over call, or the machine halts or faults, the command row says so. On a high-DPI display the window is drawn at a whole number of device pixels per point, with the font sharp at 1:1 in points.

While the debugger is paused, the machine advances no clocks, the sound stops and the game window keeps its last frame. A breakpoint, a finished step over or run to, a halt or a fault pauses it. Closing the window lets the machine run on without breakpoints, as it does without the debugger, and the breakpoints come back when it opens again. Opening, pausing, stepping and continuing never change what the program computes. The debugger is not available with `--once`, which rejects `--debug`, and F12 is then an ordinary key.

## Profile native execution

To find where the guest spends its time, start the desktop with `--hotspots FILE`.
The desktop writes the cumulative report when you pause in the debugger and when
you close the emulator. You can open the report alongside the debugger. Provide
the matching kernel object to see private functions such as the scheduler.

```sh
build/cons32-desktop --hotspots build/hotspots.txt --symbols build/kernel.o --disk build/default.img build/kernel.c32n
```

The monitor accepts the same flags. For a repeatable measurement window, boot
the kernel once, save a snapshot, then profile a fixed number of guest vblanks.

```sh
build/cons32-monitor --graphics emulator_2 --native build/kernel.c32n --disk build/shell.img --disk-volatile --vblanks 180 --save build/shell.c32s
build/cons32-monitor --restore build/shell.c32s --vblanks 600 --symbols build/kernel.o --hotspots build/shell-hotspots.txt
```

The sampler picks one pseudorandom edge in every 16,000 emulated clocks using a
repeatable seed. Debugger pauses add no samples while the guest clock is stopped.
The report counts parked `WAITIRQ` and time before the first native dispatch
separately. All other samples use the last admitted native instruction address,
including stalls and interrupt entry until the next dispatch. The top 24 rows
show each hotspot's estimated percentage of all clocks and of active clocks.
Matching kernel text addresses are grouped by function. Other code appears by
address because a guest program can exit and its memory can be reused.

Collection and reporting fit within 1 MiB of host profile storage. After 32,768
active samples a uniform reservoir keeps representing the entire run, including
later activity. The sample totals and parked count continue accumulating.
Profiler state stays in the host and starts fresh on restore.

Use `--profile FILE` to export a JSON histogram of native instructions. A profile without an
explicit budget runs untraced until halt, fault, or the default 4,294,967,295-edge budget.
Use `--max-clocks N`, `--clocks N` or `--vblanks N` to choose a different endpoint.

```sh
make build/cons32-monitor build/profile-fib.c32n
build/cons32-monitor --native build/profile-fib.c32n --profile build/fib-profile.json
make bench-native-profile
```

The benchmark target writes four verified workload profiles under `build/native-profile/`.
`--profile` and the benchmark use the exact profile described below.

Headless and attached MCP sessions expose `profile_start`, `profile_read`, and `profile_stop`.
Start at the current clock, advance the machine normally, then stop to freeze the profile.
Stop before reading multiple pages to get totals from the same edge. A reset, successful image
replacement, or restore clears the host profile. Saving a machine snapshot leaves the profile
active.

By default `profile_start` takes a sampled profile: every 1,000 edges it records the native IR
address. `{"period": N}` samples every N edges, 1 to 1,000,000. The samples are taken inside the
batched run loop, so the machine keeps nearly its full speed, and every edge counts toward the
next sample, whether the machine runs, waits for an interrupt or single-steps. The version 2
report has `mode` `"sampled"`, `period`, `samples`, and `functions`, most samples first. Where
the kernel view names an address (with `--symbols` for the kernel's own functions, as
`symbol_lookup` does), its samples are grouped under the function's `symbol` and start `address`,
with the count of distinct sampled `addresses`. Other addresses have a null `symbol` and a row
each. Reads and stops take an optional `from` row cursor and return 20 rows; continue with `next`
until it is null.

`{"mode": "exact"}` starts the exact version 1 profile. It runs every edge through the host and
costs about a third of emulator speed. For its reads and stops, `from_opcode` is an optional
inclusive cursor from 0 to 255. Continue reading with the returned `next_opcode` until it is 256.
The report counts successful dispatches and attributes each complete interval to the
opcode dispatched at its beginning. This includes any intervening fetch, spill, fill, or
interrupt work. Each opcode row has `dispatches`, `completed_intervals`, and `clocks`. The
`leading_clocks` before the first observed dispatch and `trailing_clocks` after the last one
remain separate from `attributed_clocks`. For the mean clocks per completed interval, divide
`attributed_clocks` by the sum of `completed_intervals`.
[Native density benchmarks and implementation plan](../../archive/plans/2026-11-28-native-density.md)

## Pause and resume

An explicit clock budget lets the monitor stop and save between any two edges. This example stops in `Bus_Wait` with a pending write after 5 clocks and resumes it in a new process.

```sh
build/cons32-monitor --graphics emulator_2 --clocks 5 --save build/pending.c32s build/memory-demo.c32u
build/cons32-monitor --restore build/pending.c32s
```

Use `--rom FILE` when starting a new machine to load up to 128 KiB of raw ROM bytes. On the obsolete
`emulator_1` and `emulator_2` profiles the monitor, the desktop and MCP take `--ram-mib N` for a RAM
of N MiB, from 16 (the default) to 256, which the guest reads from `RAM_SIZE` at `F005D000`. The
[memory map](../../spec/bus/memory-v9.md) defines addresses and wait states. The
[snapshot specification](../../spec/snapshots/format-v21.md) covers the CPU block, validation and the devices. A
snapshot restores only into a machine with the same RAM size. The loader reads formats v19 to v22, and v12 to v18 on `emulator_1`.

### Graphics profiles

[MiSTer hardware](../../spec/devices/mister-compact-v2.md) defines V2. The monitor,
desktop and standalone MCP server share the same selection.

| Launch option | Machine | Guest graphics version |
| --- | --- | --- |
| `--graphics v2` or omit the option | V2, one indexed raster with palette Copper | 2 |
| `--graphics emulator_1` | Obsolete first emulator, including its sprite engine | 1 |
| `--graphics emulator_2` | Obsolete second emulator, including scene and glyph planes | 2 |

V2 defaults to 32 MiB of CPU RAM, 4 MiB of PCM sample memory,
16 MiB of VRAM, 64 KiB input TRAM, 16 KiB map RAM and
two 32 KiB output banks. The [alignment notes](../../archive/research/mister-emulator-alignment.md)
describe timing estimates. V2 is the only hardware. Both other profiles are obsolete software
experiments kept in the simulator.
Only `emulator_2` accepts `--tram-input-kib`, `--tram-map-kib`,
`--tram-output-kib` and `--vram-mib`.

Old launch scripts can still pass `v1` and `v2-full` as input aliases.
Restoring without an explicit selection follows the snapshot. Attached MCP
inherits the desktop profile. Read `video_inspect.profile` to identify it.

The monitor's `Video:` line on V2 reads `Video: frames=N started=N published=N frame_cost=N commit_refusals=N upload_refusals=N`. On a V2 machine `--gfx-timeline FILE` writes the modelled frame timeline of the active command set as CSV (one row per event, in edges from the frame's start, after the run), and `--gfx-timeline-event N` with `--gfx-timeline-detail FILE` writes the spans inside event N in quarter edges. They change nothing in the run, `emulator_1` or an event outside the list is an error that names the option, and the times are the cost model's, modelled and not physical.

V2 uses [two list slots](../../spec/devices/mmio-v14.md#frame-model). The renderer can start a
queued list as soon as its predecessor completes. At each VBlank the display presents
one completed result or repeats the current picture. The three monitor counts track
refreshes, starts and publications separately. Snapshots cover the two obsolete profiles only. V2 state cannot be saved or restored.

The debug path shows what [ABI v22](../../spec/abi/c-odin-v22.md) defines and no more: the sixteen frame-state words, the readable registers, and the bus signals `contract`, `refresh_age`, `refresh_edges` and `refresh_stall_edges`. The emulator has no stall counter, stalled time, VRAM latency or scanout underflow, and no host prints a placeholder for one. These are properties of the FPGA's memory system, which the software implementation does not model (ruling A5 of ABI v22, ADR 0038 section 6 item 7), so only the FPGA reports them.
