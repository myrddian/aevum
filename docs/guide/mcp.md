<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# The MCP server in detail

Every tool the MCP server offers, and how to connect a client. [Host toolchain](../software/toolchain.md#the-mcp-server) gives the overview.

### Work with guest files

Use `cd /HOME` in the guest shell for personal files. Use `/WORK` for files you want to exchange
with an MCP client. The system image includes both directories and the kernel creates either
directory if it is missing on an older mounted image.

| Tool | Arguments and effect |
| --- | --- |
| `fs.list` | `{"path":"/WORK"}` returns names, sizes, versions and directory flags. Pass a nonzero `nextOffset` as `offset` to get the next page. |
| `fs.stat` | `{"path":"/WORK/MAIN.HC"}` returns the type, byte size, and version without downloading the file. |
| `fs.mkdir` | `{"path":"/WORK/SRC"}` creates one directory whose parent exists. It reports `created`, the directory's version and checkpoint status. Repeating the call keeps the existing version. |
| `fs.read` | `{"path":"/WORK/MAIN.HC"}` returns up to 2,048 decoded bytes as `contentBase64`, plus the file's `version`, `size`, `nextOffset` and `eof`. Pass that version as `ifVersion` with later chunks to detect changes during a download. |
| `fs.write` | `{"path":"/WORK/MAIN.HC","contentBase64":"Cg==","ifVersion":0}` creates a new file. To replace an existing file, use its current `version` as `ifVersion`. An omitted version also means create. |

Send at most 8 KiB of decoded data per write call and 256 KiB per file upload. To send several
chunks, start with `final:false`, then use the returned `uploadId` and `nextOffset` in each
subsequent call with the same path and version. Set `final:true` on the last chunk. A new upload
replaces the current staged upload. The guest publishes the file only after the final call
succeeds. A write returns its new version and checkpoint status. `Saved` means the image was
checkpointed, and `Volatile` identifies a disposable session. With `Busy` or `Failed`, the
guest wrote the file and the host checkpoint remains pending or failed.

Both headless and attached MCP use the running guest filesystem. Resume a paused desktop
before using these tools. [Guest workspace ABI](../../spec/abi/workspace-v1.md)

### Check writable disk persistence

The guest disk is writable. `--disk FILE` saves to that image by default. `--disk-out FILE`
saves to a separate image, and `--disk-volatile` keeps changes only for the running session.
MCP `disk.status` reports `persistent`, `pending`, `outputPublished`, `filesystemBusy`, and
`workspaceVersion` (zero until the workspace is ready). `disk.checkpoint` requests an immediate
save to the configured image and returns `Saved`, `Volatile`, `Busy`, or `Failed`. Both disk
tools also work with a paused desktop. A checkpoint publishes complete guest filesystem changes
and refuses to overwrite an image changed outside the session.

### Run guest programs from MCP

`guest.run` launches a guest task and waits for its exit. `path` is an absolute guest file path.
Use `args` for a list of arguments and `cwd` to set the guest working directory, which defaults
to `/WORK`. For example, `{"path":"/BIN/LINES","args":["MAIN.HC","10","20"]}` shows a source
range, and `{"path":"/WORK/APP.LSP","args":["two words"]}` runs a Lisp program through the
native compiler and cache.

The result includes `output`, `exitCode`, `truncated`, `timedOut`, and `checkpoint`. Output is
the first 2,048 console bytes converted to UTF-8. The task gets a private console without
interactive input. `timeoutMs` defaults to 30,000 guest milliseconds and accepts 1 to 60,000.
A nonzero exit code is a program result. A launch failure is an MCP tool error. The tool works
headless and with a running desktop attachment. [Guest workspace ABI](../../spec/abi/workspace-v1.md#run-a-guest-program)

Set `logPath` to save up to 256 KiB of console output to a guest file under `/WORK`. The result
still includes the short inline preview and a `log` receipt with the file version, captured size,
truncation and write status. The log keeps raw CP437 console bytes. Pass `ifLogVersion` to replace
the exact version you read. The default creates a new file.

`fs.search` returns matching paths, line numbers, text previews and file versions. Send the
returned `nextOffset` as `offset` to continue. `elf.inspect` returns a page of `sections`,
`symbols`, or `relocations`. Send its `version` as `ifVersion` on subsequent pages to detect a
changed object. Both tools run the same guest utilities available from the shell.

### Control the open desktop

On macOS and Linux, start the desktop with a private Unix socket and give Codex the same absolute
socket path. From the repository root, build both executables and register `cons32-live` once.

```sh
make build/cons32-desktop build/cons32-mcp build/kernel.c32n build/default.img
mkdir -m 700 -p "$HOME/.cons32-live"
codex mcp add cons32-live -- "$PWD/build/cons32-mcp" --attach "$HOME/.cons32-live/desktop.sock"
```

To open a desktop that Codex can control, run:

```sh
mkdir -p "$HOME/.cons32"
test -e "$HOME/.cons32/work.img" || cp build/default.img "$HOME/.cons32/work.img"
build/cons32-desktop --listen "$HOME/.cons32-live/desktop.sock" --disk "$HOME/.cons32/work.img" build/kernel.c32n
```

After registering the server, reload MCP servers in Codex or restart the Codex app. With the
ÆVUM shell visible, ask Codex “Run `ls` in the live ÆVUM window.”
You can take turns at the keyboard and use F12 to show the shared debugger. Its breakpoints and
run state stay active when you hide it. The bridge can discover tools with the desktop closed
and reconnects on the next request after you reopen the desktop. The desktop removes the socket
on clean exit. After a forced exit, use a new socket path or remove the stale socket once you have
confirmed the original desktop is gone.

For live V2 frame measurements, run the monitor with `--gfx-profile FILE` (JSON Lines) or use
MCP `gfx_profile`. The [profile guide](../../spec/abi/gfx-profile-v1.md) explains the counters and
the separate one- and two-worker scheduling estimates. Run `PATH="/usr/bin:$PATH" make bench-pp-v2`
to rerun the [PP workloads](../../archive/research/perf-log.md#graphics-v2-pixel-processor-profile)
with the [current scheduler](../../archive/research/perf-log.md#graphics-v2-dispatch-independent-of-refresh).

Run `PATH="/usr/bin:$PATH" make bench-tram-v2` for the
[offline TRAM experiment](../../spec/abi/gfx-profile-v1.md#offline-cache-experiment).
It captures the same guests and compares explicit LOADs with demand caching and
advisory prefetch using 32, 64, 128 and 256-byte lines. The traces and per-frame
`comparison.csv` use about 670 MiB under `build/tram-v2/`. No guest mode changes.

Live MCP exposes `console_read`, `console_type`, `cpu_inspect`, `video_inspect`, `gfx_timeline`, `gfx_timeline_detail`, `gfx_profile`, `glyph_read`, `task_list`, `symbol_lookup`,
`crash_report`, `memory_read`, `stack_read`, `breakpoint_set`, `breakpoint_clear`,
`machine_status`, `machine_pause`, `machine_resume`, and `step_native`. The desktop advances
clocks automatically while running. If paused, `console_type` queues characters for when it
resumes. `step_native` advances to the next native dispatch edge and leaves the desktop paused.
See [the attach decision record](../../archive/adr/0019-desktop-attach.md).

### Start a headless machine

Configure the client to launch the absolute path to `build/cons32-mcp` as a stdio server. Each process owns a fresh machine. Optionally pass a `PROGRAM.c32u` or `PROGRAM.c32n` path at launch, and `--disk FILE` to load a disk image as the monitor does, and `--ram-mib N` to set the RAM size, and `--graphics emulator_2` for the configurable reference machine. The default V2 machine uses 32 MiB of RAM. Use `--ram-mib 16` for the smaller V2 test configuration. With `--symbols build/kernel.o`, the kernel-aware tools also know the kernel's functions and objects that it does not export, as the [debugger](debugging.md#the-debugger) does. A mounted disk saves in place by default. `--disk-out FILE` chooses a separate destination
and `--disk-volatile` makes the session disposable. It implements the MCP `2025-11-25` handshake, `ping`, `tools/list` and `tools/call`. Clocks and retirement counts refer to the microarchitecture. With a native image, `state.native` reports the next PC, data SP, return SP and the on-chip TOS (see `buffered`; 0 when nothing is on chip, whereas the monitor summary falls back to RAM), and A3 holds the heap cursor.

| Tool | Arguments and effect |
| --- | --- |
| `machine_reset` | No arguments. Restore the built-in boot microprogram and reset the volatile devices. RAM, ROM, the disk medium and sample RAM are preserved. |
| `cpu_inspect` | No arguments. Inspect CPU state, including the first 16 words of both scratchpads, the native registers and stack state, the last dispatch index, return depth and the pending bus request. `native` also reports `fault_address` and `ir_address`, the address of the opcode the last native dispatch consumed. `native.ie` is the interrupt enable bit, as a boolean. `bus` also reports `contract` (8 on `emulator_1`, 9 on `emulator_2` and V2) and the memory refresh state: `refresh_age`, `refresh_edges` and `refresh_stall_edges`. `trap_frame` and `trap_handler` are the trap registers A18 and A19. `trap` decodes the 13-word trap frame while a trap is delivered (A18 not zero and STATUS 1). |
| `run_clocks` | `{"clocks": 1}` for one edge. Accepts 1–4,096 clocks and stops early on halt or fault. |
| `step_microinstruction` | No arguments. Complete the current microinstruction through retirement, halt or fault. A microinstruction whose access waits on a Blitter operand lock runs on until the edge after the blit retires, which can take up to 1,579,040 clocks (2,365,472 for a copy in a [v11 logic mode](../../spec/devices/mmio-v11.md#logic-modes)). |
| `input_push` | `{"word": 16842756}` queues a key-down event for scancode 4. |
| `mailbox_send` | `{"word": 42}` submits one host-to-guest word. Reports full slots as tool errors. |
| `mailbox_receive` | No arguments. Returns `present` and `word` and consumes the guest-to-host slot when present. |
| `scratch_read` | `{"bank": "A", "start": 0, "count": 4}` reads 1–64 words of scratchpad A (256 words) or M (16 words). Out-of-range requests are tool errors. |
| `console_type` | `{"text": "Hi ☺"}` queues one type 7 character event per character, carrying its Unicode code point unchanged. It is a tool error, and nothing is queued, when the text needs more slots than the 32-event input FIFO has free. |
| `console_read` | Returns `{"lines": [30 strings], "cursor": {"x": 0, "y": 0}}`: the 80 × 30 text screen as UTF-8 with trailing blanks trimmed, and the cursor register. The text copy of the result is replaced by a short note when the screen is too large to carry twice under the 64 KiB reply cap. |
| `memory_read` | `{"address": 8192, "count": 4, "width": 4}` reads 1–256 words (width 4, the default) or bytes (width 1) of RAM, from `00000000` to the end of the installed RAM. The device range is refused because reading it has side effects. A word access needs a 4-byte aligned address. A rejected request is a tool error. |
| `memory_write` | `{"address": 8192, "values": [1, 2], "width": 4}` writes 1–256 words or bytes to RAM under the same rules. It validates the whole range first and changes nothing on rejection. |
| `step_native` | No arguments. Run until the CPU consumes one more native opcode, halts or faults, at most 1,000,000 clocks. The instruction is dispatched and its microcode has not yet run. A Blitter lock wait longer than the cap ends the step early, still waiting. |
| `breakpoint_set`, `breakpoint_clear` | `{"address": 16}` sets or clears a breakpoint at an even address and lists the breakpoints left. At most 16. A breakpoint hits when a native dispatch consumes an opcode at that address, never on an operand slot. Breakpoints are checked inside the batched run loop, so they cost little speed. |
| `run_until` | `{"clocks": 1000000}` runs 1–50,000,000 clocks, or until a breakpoint, halt or fault. `stop` is `Breakpoint`, `Halted`, `Faulted` or `Budget`. |
| `stack_read` | `{"kind": "data", "max": 16}` reads the data stack from the top, on-chip entries first and then RAM up to DS_BASE, at most 256. `{"kind": "frames"}` walks the frame chain from FP (`fp` and `return_address`), at most 64, and so misses the caller of a function without a frame ([ADR 0034](../../archive/adr/0034-stack-resident-locals.md)). `{"kind": "calls"}` scans the return stack instead and lists every return address that follows a `CALL`, with `fp` 0 where there is no frame. |
| `sound_inspect` | Reads sound globals, the channel registers (twelve on V2) and the eight voice register sets without advancing clocks. |
| `video_inspect` | No arguments. Reads `profile`, raster dimensions, scene counters, `device` (1 or 2) and, for device 2, a `v2` object with the frame, commit, upload and refusal state, Copper list selections and faults, buffer pages and flip counts, and Blitter status and timing without advancing clocks. |
| `sequencer_state` | No arguments. Reads the four channels at one machine boundary and returns their command, wait, progress and physical-latch state. Available over headless MCP and live desktop attach. |
| `glyph_read` | `{"x": 2, "y": 3, "w": 5, "h": 1}` reads a rectangle inside the 128 × 96 glyph map of [peripherals v10](../../spec/devices/mmio-v10.md) without advancing clocks. `lines` holds one UTF-8 string per row: glyph numbers 0–255 map through code page 437 as in `console_read`, higher numbers show as U+FFFD, and trailing glyphs 0 and 32 are trimmed. `cells` holds the raw 32-bit cell words, one array per row. `control`, `font` and `origin` are the working glyph registers, and `display` the copies latched at the last vertical blank. A rectangle whose reply exceeds the 64 KiB cap is a tool error. The whole map fits only while it is mostly empty: real cell words take up to 10 digits each, so a full map of them is over the cap. |
| `sound_measure` | `{"clocks": 441000}` advances 1–100,000,000 clocks, stopping early on halt or fault. Returns generated frame count, peak and integer RMS per side, and non-silent frame count. Discards audio queued before the call. |
| `crash_report` | No arguments. `cpu` gives the phase, fault, clocks, native PC, next PC and fault-address latch, and `stopped` is true after a halt or fault. `delivery_in_progress` is true, with the frame in `trap`, while the trap frame's STATUS is 1: inside the kernel's handler, or after a halt during delivery such as a double fault or a bus error on the spill. With a kernel info block at `00001000` ([kernel interface v2](../../spec/abi/kernel-v2.md)), or at `003FFF00` for a v1 kernel in an older snapshot, `crash` is the kernel's last crash record, if any: the task, reason, PC, fault address, stack registers and backtrace, the PC and each return address resolved to `name+offset` as it was at the crash. Shims and kernel functions resolve as in `symbol_lookup`. An address where programs' code lies, the page pool (the code area of v1), is named only after the crashed program, measured from its entry, while its task entry is still free with the record's name and no other export or live task starts between that entry and the address. A program loaded since into the freed block does not take the name. Otherwise the symbol is `""`, never a guess. Without one, `kernel` is false and `kernel_error` says why. |
| `task_list` | No arguments. The live tasks of the kernel's task table in id order: `id`, `state`, `priority` and `name` as the shell's `ps` shows them, heap `pages` and `entry` address, with the `current` task id and the tick count. |
| `symbol_lookup` | `{"name": "Print"}` returns the symbol's `shim` and `target`, and `withdrawn`, which is true, with target 0, for a withdrawn symbol. A name that only the `--symbols` object has gives shim 0 and its address as `target`. `{"address": 8260}` returns where the address belongs as `symbol` (`name+offset`, decimal offset) and its `kind`: `Shim` for a used shim, `Function` for an exported function at or below it in the kernel image or the page pool, `Kernel` for a function or object of the `--symbols` object at or below it in the kernel's text, data or BSS, which wins over a lower export but not over one at the same address, or `Program` for the code of a live task or of the crashed program, named by the task and measured from its entry address, so a crashed program's code still resolves after its exports were withdrawn. A tie goes to the export, then the live task, so a lookup shows what a block holds now. The crashed program counts only while its task entry is free and keeps the crash record's name. |
| `console_list` | No arguments. The consoles of the kernel's [console record](../../spec/abi/kernel-v6.md#the-console-record), found through info-block word 18, in id order: `id`, `kind` (`text` or `pixel`), `owner` (-1 for none), `w`, `h`, `cursor_x`, `cursor_y`, `changes`, `shown`, and `surface_w` and `surface_h`, a pixel console's surface in pixels (0 for text). The cursor and `changes` are read from the kernel's console object through the addresses the entry gives, so they are current. It is a tool error without a kernel-v6 record, or when the machine stopped while the kernel wrote an entry: run a few clocks and retry. |
| `console_cells` | `{"id": 2}` reads text console 2's grid as `{"w", "h", "lines"}`, its rows in console order from the ring's top, CP437 mapped and trailing blanks trimmed as in `console_read`. `console_read` still reads text RAM, the shown console. A full 128 × 64 grid fits the 64 KiB reply cap. |
| `console_send` | `{"id": 3, "text": "q"}` or `{"id": 3, "events": [117440625]}` pushes one type 7 character event per character, or the event words given, into console 3 through the record's request slot, 16 to a request, with `ConPush`'s rules. For each request it runs clocks in steps until the kernel's timer tick takes it, at most `clocks` (1–50,000,000, default 2,000,000). Returns `{"pushed": n}`: it stops at the first request the console took only part of, as with a full queue or no foreground task. A free id, a request the kernel did not finish in time, or a halt, fault or breakpoint first is a tool error. A request cut short that way stays pending and may be partly pushed: the kernel finishes it as the machine runs, 4 events a timer tick, and `console_send` refuses another until then. |
| `frame_read` | `{"x": 320, "y": 300, "w": 4, "h": 4}` reads up to 64 × 64 pixels of what the screen shows, the RGB that `cons32_video_compose` makes of the raster, regions, scene and glyph plane, as frame export does, as `rows` of lowercase hex, 6 digits a pixel. `"layer": "raster"` reads the displayed raster page's palette indices instead, 2 digits a pixel. It never advances clocks. The rectangle must lie inside the current frame. A full 64 × 64 of RGB, about 25 KiB, fits the reply cap. |
| `gfx_profile` | Graphics V2 only. Call `{"action":"start"}` before running, then `{"action":"read","back":0,"first":0,"count":16}` for frame, band and command observations. `{"action":"stop"}` releases the capture. |
| `gfx_timeline` | Graphics V2 only. `{"set": "active", "first": 0, "count": 256}`, all optional (`set` is `active`, `pending` or `working`), replies `{"summary": {...}, "first": n, "events": [...]}`: the modelled frame timeline, one event per decoded command plus the frame base and the memory term, with `start` and `duration` in edges from the frame's start, `kind`, `index`, `opcode`, `header`, `band` (omitted outside a band), `bytes` and `spans`. A reply holds at most 256 events, so a long list takes several calls; `cons32-monitor --gfx-timeline` writes the whole list. These are modelled costs, not physical time. Reads state only and never advances clocks. |
| `gfx_timeline_detail` | Graphics V2 only. `{"event": 1, "set": "active", "first": 0, "count": 512}` replies `{"total": n, "first": n, "spans": [{"start_q", "duration_q", "kind", "row", "group"}]}`: the spans inside one event in quarter edges, at most 512 a reply. Modelled, not physical. |

Run and step report the clocks and microinstructions retired by that call, alongside the resulting CPU state. Frames are newline-delimited JSON-RPC. The server accepts up to 16 KiB per frame, 32 nested JSON containers and 128 UTF-8 bytes per string request ID. Protocol replies are capped at 64 KiB. When `tools/list` returns a `nextCursor`, pass it back as `params.cursor` for more tools. Clients can inspect the machine after a rejected request or a stopped run without advancing it. [MCP stdio specification](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)

To try the exchange directly after building, run:

```sh
build/cons32-mcp <<'EOF'
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"shell","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"step_microinstruction"}}
{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"run_clocks","arguments":{"clocks":4096}}}
EOF
```
