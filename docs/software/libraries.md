<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Libraries

ÆVUM programs get their services from two places: kernel exports, which every program can call, and library objects, which a program links only when it needs them. A library is one ELF object in `/SYS/LIB` on the system disk with its header in `/SYS/INCLUDE`. `LD` copies it into the program, so there are no shared libraries and nothing is loaded at run time. The C library goes into every program. The graphics, GUI, sound and maths libraries go in only when you name them on the `LD` line. Libraries sit between your code and the hardware. Some call the kernel, some drive a device's registers under a kernel claim, and some are plain computation. A program runs as a protected process, so a library's register access traps to the kernel's driver for that device, which performs it for the claim's owner, and bulk device work goes through `DriverRequest` ([trapped devices and driver requests](boot-and-kernel.md#trapped-devices-and-driver-requests)).

![The ÆVUM library stack: programs on top; LIBKIT, LIBGUI, the frozen LIBGFX, the direct G2 path, the managed V2 stack, LIBPP, LIBMATH and LIBSND in the middle with their link dependencies; the C library and kernel exports below; the graphics, sound and system devices at the bottom](../diagrams/library-layers.svg)

## How a library is built and used

| Property | What it means for you |
| --- | --- |
| Format | An ELF32 relocatable object, `e_machine` 0xC032 ([elf-v1](../../spec/abi/elf-v1.md#program-and-library-objects)) |
| Build | `ld --library` merges the library's objects and keeps only the names given with `--export` global. Everything else is local, so private helpers never clash with your names |
| Linking | Static. `LD` copies the library into your program. Each program carries its own copy and its own state |
| Calling convention | The ordinary C convention of [c-calling-v7](../../spec/abi/c-calling-v7.md). C and HolyC32 call the same entry points |
| Results | Device libraries return a signed `AevumDeviceStatus` word ([guest-device-v1](../../spec/abi/guest-device-v1.md)) |
| Licence | The library sources are LGPL-3.0-or-later (each `system/lib*/LICENSE.md`), so you can link them into a program under any licence |
| Language | Written in the strict C99 subset of `aevumcc` and compiled for ISA v7 (`--isa=7`) |

Device libraries share one set of status words, defined in `aevum_device.h`:

| Constant | Value | Meaning |
| --- | ---: | --- |
| `AEVUM_DEVICE_OK` | 0 | Done |
| `AEVUM_DEVICE_PENDING` | 1 | Admitted. Call the progress function again |
| `AEVUM_DEVICE_NO_SPACE` | -3 | A resource or storage area is full |
| `AEVUM_DEVICE_INVALID` | -4 | Bad argument, range, handle or session |
| `AEVUM_DEVICE_IO` | -5 | A device or file operation failed |
| `AEVUM_DEVICE_BUSY` | -6 | A resource is in use. Retry later |
| `AEVUM_DEVICE_CONFLICT` | -32 | Device state changed during a checked operation |
| `AEVUM_DEVICE_REFUSED` | -33 | The device refused an access in flagged mode |
| `AEVUM_DEVICE_FAULT_UNAVAILABLE` | -34 | Not available on this machine, for example a V2-only call on another graphics profile |
| `AEVUM_DEVICE_LOST` | -35 | The graphics epoch changed and the session lost its device state |

The first four negative values equal the kernel's error codes, so a library can pass a kernel result straight through.

## Which library do I use?

| Job | Link | Header | Notes |
| --- | --- | --- | --- |
| Text in a console, files, tasks | Nothing extra | `kernel.h`, `aevum.h` | `Print`, the console and the file calls are kernel exports. See [kernel-api.md](kernel-api.md) |
| Strings and heap memory | Nothing extra (`LIBC.O` is automatic) | `string.h`, `stdlib.h` | [The C library](#the-c-library) |
| A window on the desktop with your own pixels | `LIBGUI.O` | `aevum_gui.h` | One 8-bit pixel window per task |
| A desktop app with buttons, lists, menus, dialogs | `LIBKIT.O` + `LIBGUI.O` | `kit.h`, `kit_window.h` | Draws with draw lists. See [LIBKIT](#libkit) |
| Which object classes there are | `LIBOBJ.O` | `aevum_object.h` | Needs no desktop. See [LIBOBJ](#libobj) |
| Full-screen 2D drawing: fills, lines, copies, text | `LIBDRAW.O` / `LIBTEXT.O` + `LIBGFXCORE.O` + `LIBG2DRV.O` | `aevum_draw.h`, `aevum_text.h` | The current V2-native path |
| Tilemaps and sprites | `LIBSCENE2.O` + `LIBGFXCORE.O` + `LIBG2DRV.O` | `aevum_scene2.h` | Mix freely with LIBDRAW and LIBTEXT in one frame |
| A quick standalone tile-and-sprite game | `LIBSCENE.O` + `LIBG2.O` | `aevum_scene.h` | Owns the whole session. Nothing else can draw |
| Custom per-pixel effects or GPU-style compute | `LIBPP.O` + `LIBGFXCORE.O` + `LIBG2DRV.O` | `aevum_pp.h`, `aevum_gfxcore.h` | Programs for the pixel processor |
| Writing raw command lists yourself | `LIBG2.O` (or `LIBG2D.O` while debugging) | `aevum_g2.h` | Expert path. You own validity |
| Porting an existing V1-style graphics program | `LIBGFX.O` | `aevum_gfx.h` | Frozen compatibility API |
| 3D-style shading, trigonometry, curves | `LIBMATH.O` (+ LIBPP and CORE for PP lookups) | `aevum_math.h`, `aevum_math_pp.h` | Byte tables. There is no 3D library and no floating point |
| Sound effects, synth voices, MOD music, DSP patches | `LIBSND.O` | `aevum_snd.h` | One sound owner per program |
| Rectangle copies and fills in RAM | Nothing extra | `aevum_block.h` | Wraps the MOVER, FILLR and MOVEK instructions |

ÆVUM has no 3D pipeline. "3D" effects such as GRAVITAS and the lighting demo are built from LIBMATH tables and pixel programs on the managed stack.

## The C library

`/SYS/LIB/LIBC.O` is the C library. `LD` links it into every program unless you pass `--nostdlib`. Its source lives in the compiler's runtime, not under `system/`:

| Source | Contents |
| --- | --- |
| [compiler/runtime/libc_start.c](../../compiler/runtime/libc_start.c) | `__cc_libc_init`, `malloc`, `free`, `realloc`, `calloc`, `abs`, `exit`, `abort` |
| [compiler/runtime/buddy.c](../../compiler/runtime/buddy.c), `buddy_blocks.c`, `buddy_resize.c` | The buddy heap behind `malloc` |
| [compiler/runtime/profile/string.c](../../compiler/runtime/profile/string.c), `profile/memory.c` | `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `strcmp`, `strncmp`, `strchr`, `strrchr`, `strcpy`, `strncpy`, `strcat` |

The exported names are exactly the `LIBC_NAMES` list in the root `Makefile`. The build compiles all the sources as one unit (`aevumcc --compile-all -c`) so the register analysis sees calls between files, then `ld --library` exports only those names.

How it works:

- **Start-up.** Every program's entry calls `__cc_libc_init` first. It finds the first heap run that the loader reserved for the program (`TaskMem`) and makes it the first arena of a buddy heap.
- **Heap.** `malloc` and friends grow the heap by reserving more page runs with `PagesTake` and give them back with `PagesGive`. A run is a range of the program's own virtual addresses, and the kernel backs each page with a zeroed frame when it is first touched. Each call holds `ProgramLock`, so a program's threads can share the heap. The heap lives in the program's own address space, so heap damage ends only that program ([pages only, and a libc in every program](../decisions.md#pages-only-and-a-libc-in-every-program)).
- **Misuse.** A double `free` or a `free` of a pointer that is not a live block calls `abort`, which prints `abort` and ends the task with -1. `exit(n)` is `TaskExit(n)`.
- **Your own definitions win.** A program that defines `memcpy` or `malloc` itself keeps its own. A program that defines `__cc_libc_init` replaces start-up and gets no heap.
- **Not in libc.** There is no `printf`, no stdio and no floating point. Console output (`Print`, `aevum_puts`, `aevum_putc`) is a kernel export, because the console and its lock belong to the kernel.

The headers `stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h`, `limits.h`, `string.h` and `stdlib.h` come from [compiler/runtime/include](../../compiler/runtime/include/). There is no `int64_t`, because the compiler has no 64-bit integers. See [elf-v1, The C library](../../spec/abi/elf-v1.md#the-c-library) for the full contract.

## Headers that are not libraries

| Header | What it gives you |
| --- | --- |
| `kernel.h` ([kernel/include/kernel.h](../../kernel/include/kernel.h)) | Every kernel export: tasks, pages, files, consoles, ports, the graphics and sound claims, driver requests. Calls go through the slots and stubs that every process has, so no library is needed. See [kernel-api.md](kernel-api.md) |
| `aevum.h` | Device register pointers, and the console output calls `Print`, `aevum_puts` and `aevum_putc`, which the kernel exports to program objects |
| `aevum_device.h` | The status words above |
| `aevum_gfx_values.h` | Packed coordinates, scene control words and Copper move words shared by all graphics libraries |
| `aevum_gfx2.h`, `aevum_compact.h`, `aevum_dsp.h` | Register maps of the V2 graphics device, the board profile and the synth DSP, for drivers |
| `aevum_sprite.h` | The sprite record shared by LIBSCENE and LIBSCENE2 |
| [system/include/aevum_block.h](../../system/include/aevum_block.h) | `AevumRect` and C functions for the rectangle instructions MOVER, FILLR and MOVEK. Installed in `/SYS/INCLUDE` |
| [system/include/error_text.HC](../../system/include/error_text.HC) | `ErrorText(code)`, the wording the shell and tools use for kernel errors. Static, included into each tool at host build time |
| [system/include/software_font.h](../../system/include/software_font.h) | The 8 × 16 boot font in guest memory, for programs that draw their own text. Host build only, since it includes a generated file |

## Graphics libraries

V2 is the only graphics hardware ([V2 is the only graphics hardware](../decisions.md#v2-is-the-only-graphics-hardware-owner)). Read [Graphics V2](../hardware/graphics.md) first: the libraries build command lists for its command processor (CP), feed its four-lane pixel processor (PP64), and manage its texture RAM (TRAM), a two-way cache in front of video RAM (VRAM).

### Two stacks, chosen at link time

A program links **either** the frozen LIBGFX **or** the V2-native stack ([libraries chosen at link time](../decisions.md#libraries-chosen-at-link-time-owner)). There is no run-time switch.

| Stack | Objects | Use it for |
| --- | --- | --- |
| Frozen compatibility | `LIBGFX.O` | Existing V1-style programs. Never extended ([LIBGFX is frozen](../decisions.md#libgfx-is-frozen-owner)) |
| Managed V2 | `LIBGFXCORE.O` + specialists (`LIBDRAW.O`, `LIBTEXT.O`, `LIBSCENE2.O`, `LIBPP.O`) + `LIBG2DRV.O` | All new work |
| Direct V2 | `LIBG2.O` or `LIBG2D.O`, optionally under `LIBSCENE.O` | Experts who write command lists and own their validity |

Rules that apply to every graphics program:

- **One library per claim.** Graphics ownership belongs to one task at a time ([graphics ownership and the raster handoff](../decisions.md#graphics-ownership-and-the-raster-handoff)). A launcher may link LIBGFX and one G2 implementation for separate claims, but one claim uses one library.
- **One G2 implementation per program.** `LIBG2.O`, `LIBG2D.O` and `LIBG2DRV.O` all export `g2_open` and the other session calls, so link exactly one.
- **V2 only.** The standard objects check for the V2 board profile before claiming and return `AEVUM_DEVICE_FAULT_UNAVAILABLE` anywhere else. `make compat-graphics` builds `build/compat/libgfx.o`, whose target check accepts the older compatibility profiles, and the benchmarks that read device cost link LIBG2 and its driver from `build/cost/` in the same way. The only difference is `system/libgfx/compat/target.c`.
- **The kernel links none of them.** Graphics is a user-space affair, under the kernel's claim and epoch. The libraries' register accesses pass through the kernel's graphics driver, every COMMIT and upload OPEN goes through the kernel's page tracker (`GraphicsCommit`, `GraphicsUploadOpen`), and LIBG2 and LIBGFX use the graphics driver requests for uploads, commits and fences ([kernel-api.md](kernel-api.md#driver-requests)).

### Three layers in the managed stack

The managed stack has three layers ([three library layers](../decisions.md#three-library-layers)):

1. **Specialists** (LIBDRAW, LIBTEXT, LIBSCENE2) record work into a shared frame. They never open the device.
2. **CORE** (LIBGFXCORE) owns the context, handles, TRAM residency, bindings and submission. It accepts pixel programs, and LIBPP is an optional assembler for them.
3. **The G2 driver** (LIBG2DRV) writes the hardware. It trusts its inputs and keeps only the ownership and epoch guards.

Because one CORE context serves every specialist, they share TRAM and descriptor slots instead of competing for them. A typical frame:

```c
CoreContext ctx; CoreFrame frame; CoreView back; CoreFence fence;
core_open(CORE_640, 0, &ctx);
core_backbuffer(ctx, CORE_RASTER_BACK, &back);
core_begin(ctx, &frame);
scene_render(&frame, back, world);              /* LIBSCENE2 */
draw_fill(&frame, back, hud, 15, 0);            /* LIBDRAW */
text_draw(&frame, back, score, 8, 8, ink);      /* LIBTEXT */
core_submit(&frame, &fence);
core_wait(ctx, fence, CORE_PUBLISHED, 100);
```

### LIBGFXCORE

The centre of the V2-native stack. **Status: current.** Spec: [libgfxcore-v1](../../spec/abi/libgfxcore-v1.md) and [libgfxcore-pp-v1](../../spec/abi/libgfxcore-pp-v1.md). Sits on LIBG2DRV.

| Concept | Calls |
| --- | --- |
| Context: one task-owned V2 session, 640 × 480 or 1024 × 768 | `core_open`, `core_close`, `core_restore`, `core_caps`, `core_status`, `core_palette` |
| Resources and views: VRAM, input and map allocations, and views onto them | `core_alloc`, `core_fits`, `core_upload`, `core_view`, `core_subview`, `core_backbuffer`, `core_release` |
| Frames: a draft that specialists add to, then one submission | `core_begin`, `core_submit`, `core_discard`, `core_measure`, `core_wait` |
| Pixel programs: PP code, bindings of surfaces, uniforms and lookup tables | `core_program`, `core_bind`, `core_bind_surface`, `core_bind_uniform`, `core_bind_remap`, `core_draw`, `core_compute` |
| Bands: draw in horizontal bands that the hardware writes back automatically | `core_begin_bands`, `core_end_bands` |
| Compute jobs and readback | `core_job_start`, `core_job_poll`, `core_job_finish`, `core_readback` |
| Compiled lists for replay | `core_compile`, `core_begin_list`, `core_submit_list` |
| Display Copper | `core_copper_commit`, `core_copper_disable` |

The `gc_` exports are private between matching builds of CORE and its specialists. Do not call them.

### LIBDRAW

Indexed 8-bit drawing recorded into a CORE frame. **Status: current.** Spec: [libdraw-v1](../../spec/abi/libdraw-v1.md). Sits on CORE. Every call names its frame, destination view and full drawing state, so there is no current pen or global clip. The calls are `draw_fill`, `draw_line`, `draw_copy`, `draw_key` (copy with a transparent colour) and `draw_expand` (paint a 1-bit mask, such as a LIBTEXT run, in two colours). The desktop's V2 session (`GUI2`) draws with LIBDRAW and CORE.

### LIBTEXT

Text runs and shared glyph masks. **Status: current.** Spec: [libtext-v1](../../spec/abi/libtext-v1.md). Sits on CORE. `text_open` loads a font from glyph rows. `text_reserve` and `text_set` build a run, a reusable monochrome image of a glyph string. `text_draw` paints it into a frame, and `text_mask` lends it as a view that LIBDRAW or a custom pixel program can read. Runs and fonts outlive a frame.

### LIBSCENE2

Tilemaps and sprites on a CORE frame. **Status: current.** Spec: [libscene-v2](../../spec/abi/libscene-v2.md). Sits on CORE. `scene_attach` creates a scene over a tile atlas and up to two map layers. `scene_set_scroll`, `scene_set_sprite` and `scene_set_positions` edit it. `scene_render` draws it into a frame, or `scene_begin_bands` leaves the band group open so you can draw overlays before it closes. `scene_layer_program` and `scene_sprite_program` replace the built-in pixel programs with your own. Up to four scenes can share a context and an atlas. BASIC and CREATE's game runtime use LIBSCENE2.

### LIBPP

A CPU-side assembler for the pixel processor. **Status: current.** Spec: [libpp-v1](../../spec/abi/libpp-v1.md). Needs nothing beyond the C runtime: no graphics context, heap or device. `pp_begin`, `pp_emit` and `pp_end` fill a caller-owned `PPProgram` of FETCH and ALU instruction pairs. Constructors such as `pp_tex_lin`, `pp_tile_aff`, `pp_alu_r` and `pp_out` build the words, and helpers such as `pp_packed` and `pp_load_le` expand to short sequences. Hand the result to `core_program`, or pack it into your own descriptor slots on the direct path. The PP instruction set is in [pixel-processor-v1](../../spec/graphics/pixel-processor-v1.md).

### LIBMATH

Byte lookup tables that the CPU and the pixel processor can both use. **Status: current.** Spec: [libmath-v1](../../spec/abi/libmath-v1.md). CPU use needs only the C runtime and no graphics claim. `math_generate` fills a 256-entry `MathTable` with one of 20 standard functions (sine, tangent, `atan2`, reciprocal, square root, `log2`, gamma, smoothstep, fog, pan and more). `math_compose`, `math_blend4` and `math_diffuse` (diffuse lighting from normal vectors) build new tables. `math_q15_mac` is a saturating Q1.15 multiply-accumulate. The lookup macros (`math_lookup`, `math_sin127`) compile to plain C. A host script, `system/libmath/generate.py`, bakes about 5 KiB of table data into the library at build time. For PP use, include `aevum_math_pp.h`: `math_bind` installs a table as a REMAP binding, which needs LIBPP, CORE and LIBG2DRV as well.

### LIBG2DRV, the G2 driver

The trusted driver under CORE. **Status: current.** Spec: [libg2-driver-v1](../../spec/abi/libg2-driver-v1.md). Sits on the kernel's graphics claim (`GraphicsAcquire`, the epoch, frame waits) and on the V2 device registers. You link it whenever you link CORE, but you do not call it: CORE starts a managed session with `g2_driver_open` and owns the working set. Never mix direct writes into a CORE session. The driver checks nothing beyond ownership and the epoch, so bad inputs can damage the working set before the device refuses anything.

### LIBG2 and LIBG2D

The direct V2 library. **Status: current, for experts.** Spec: [libg2-v1](../../spec/abi/libg2-v1.md). Sits on the kernel's graphics claim and the V2 device. A program builds a draw list (`g2_list_init`, `g2_submit`), manages VRAM assets (`g2_asset_alloc`, `g2_asset_upload`), sets the palette and its Copper list (`g2_palette_set`, `g2_copper_commit`), and waits on frame fences (`g2_frame_wait`). Raw mode (`g2_raw_begin`, `g2_raw_words`, `g2_raw_slot`, `g2_raw_commit`) writes command-list and PP words unchecked: the device validates them at COMMIT. The release build `LIBG2.O` trusts your commands. The debug build `LIBG2D.O` checks every one. The compiler has no `-D`, so you choose by the object you link.

### LIBSCENE (v1)

A standalone tile-and-sprite engine on LIBG2. **Status: current, standalone.** Spec: [libscene-v1](../../spec/abi/libscene-v1.md). Link `LIBSCENE.O` then `LIBG2.O`. `scene_open` takes the whole LIBG2 session, uploads the atlas and maps once and compiles its list. After that you only call `scene_scroll`, `scene_sprite`, `scene_move` and `scene_submit`. It has no map edits, overlays or custom programs. Use LIBSCENE2 when you need any of those or want to draw anything else.

### LIBGFX (frozen)

The V1-style graphics API. **Status: frozen.** Spec: [libgfx-v1](../../spec/abi/libgfx-v1.md), [libgfx-v2](../../spec/abi/libgfx-v2.md) and [libgfx-v3](../../spec/abi/libgfx-v3.md) with [libgfx-v3-frames](../../spec/abi/libgfx-v3-frames.md). Its v1 and v2 calls keep their names, arguments and results and are never extended. Every new graphics feature is V2-native. It offers an immediate-mode model (`gfx_open`, `gfx_fill`, `gfx_line`, `gfx_text`, `gfx_blit`, `gfx_present`), bitmaps, Copper moves, fixed-point helpers (`gfx_sin`, `gfx_matrix_mul`), damage lists and the v3 frame calls (`gfx_caps`, `gfx_flush`, `gfx_frame_wait`).

Inside, a driver layer runs the old calls on V2 by building command lists, descriptors and pixel programs. On V2 the display binds only a raster pair, so scene, overlay, region and glyph-plane calls return an error. A program whose console is a GUI pixel console gets a **pane session**: the same calls draw into the pane's surface ([libgfx-v2](../../spec/abi/libgfx-v2.md#opening-a-pane-session)). The one exception to the freeze, `gfx_scene_submit_next`, exists only in the compatibility build.

Two builds share the same sources. `build/libgfx.o` targets V2 and is `/SYS/LIB/LIBGFX.O` on the V2 system image. `build/compat/libgfx.o` also runs on the compatibility profiles and is what the base image `build/system-v1.img` installs before the V2 images replace it. The LISP and LOGO programs link the compatibility build.

## GUI libraries

The desktop is a program, `/BIN/GUI`. Other programs talk to it through kernel message ports and shared memory ([message ports and shared memory](../decisions.md#message-ports-and-shared-memory)), and the two GUI libraries wrap that protocol. They need no graphics claim: the GUI owns the screen.

### LIBGUI

Pixel windows, console panes and the clipboard. **Status: current.** Spec: [libgui-v1](../../spec/abi/libgui-v1.md). Sits on the kernel calls `PortFind`, `MsgSend`, `ShmCreate` and `ShmMap`, and on the running GUI.

| Concept | Calls |
| --- | --- |
| One pixel window per task: draw 8-bit palette indices into a back image, then present | `gui_open`, `gui_pixels`, `gui_present`, `gui_present_rect`, `gui_present_pair`, `gui_poll`, `gui_close` |
| Resizable desktop windows | `gui_open_kit`, `gui_resize` |
| Resizable windows drawn with lists alone, whose only image is in video memory | `gui_open_drawable`, `gui_use_pixels`, `gui_alive` |
| Draw lists: send a window's drawing as commands instead of pixels | `gui_draw` |
| Surfaces: images the desktop keeps in video memory, which draw lists copy from by handle | `gui_surface_load`, `gui_surface_file`, `gui_surface_free`, `gui_surface_stock` |
| Events, and waking a window's own wait from another thread | `gui_receive`, `gui_wake` |
| Console panes: start a program in a GUI text pane | `gui_console_open`, `gui_console_focus`, `gui_console_detach`, `gui_console_close` |
| A request to the GUI by its message, for the libraries above LIBGUI: waits out a full queue for about a second | `gui_ask` |
| Session clipboard with several representations per item | `gui_clip_copy`, `gui_clip_list`, `gui_clip_read`, `gui_clip_read_head`, `gui_clip_clear` |

Widths are multiples of four up to 1024, heights up to 768. The first 16 colours follow the session theme. `gui_draw` copies a list into a 16 KiB buffer it shares with the GUI, made on first use or, for a window without images, with the window, and sends it as a `GUI_DRAW` request; a longer drawing goes as several lists, all but the last marked to continue. MUSIC, PIXEL and the examples in `examples/gui/` use LIBGUI directly.

### LIBKIT

The widget toolkit. **Status: current.** No spec of its own: its protocol parts are in [libgui-v1](../../spec/abi/libgui-v1.md#theme-roles-and-toolbar-icons) and its main client is specified in [create-v1](../../spec/tools/create-v1.md). Sits on LIBGUI and on kernel files and shared memory.

LIBKIT gives desktop programs OS/2 Workplace Shell-style objects. Every object's first field points to its class table, and every call goes through that table, so a container never needs to know what class it holds. Classes register by name (`kit_register`) and are created by name (`kit_create("Button", …)`). The built-in classes are Button, Label, TextField, List, Tree, ScrollBar, Stack, Split, Tabs, IconBar, Tooltip, StatusLine, Dialog, FileDialog, Table and Popup. A Table shows rows that its program keeps, so there can be any number of them. It has columns with headings, or indents its rows as a tree. A Popup is the menu of a right press. `kit_query` asks an object for an interface by name: unless the class supplies its own `query` entry, `view` is its class table when it measures, places, draws or takes events, and `props` is its class table when it gets or sets properties.

| Concept | Calls |
| --- | --- |
| Objects | `kit_create`, `kit_destroy`, `kit_measure`, `kit_place`, `kit_draw`, `kit_event`, `kit_get`, `kit_set`, `kit_notify`, `kit_query` |
| A window that hosts an object tree | `kit_window_open`, `kit_window_open_status`, `kit_window_root`, `kit_window_step`, `kit_window_close` |
| Damage: redraw only what changed | `kit_damage`, `kit_window_damage` |
| Tables and trees of any length | `kit_table_rows`, `kit_table_columns`, `kit_table_sorted`, `kit_table_mark`, `kit_table_row_at`, `kit_table_row_area` |
| A menu at the pointer | `kit_popup_open` |
| Dialogs and the global menu bar | `kit_dialog_open`, `kit_file_dialog`, `kit_menu_begin`, `kit_menu_item`, `kit_menu_send` |
| Drawing on a themed canvas | `kit_fill`, `kit_fill_color`, `kit_bevel`, `kit_line`, `kit_shape`, `kit_triangle`, `kit_surface`, `kit_text`, `kit_text_styled`, `kit_icon`, `kit_canvas_pixels`, `kit_theme_load`, `kit_theme_parse` |
| Scrolling a window's contents by a pixel shift | `kit_window_scroll`, `kit_scroll` |
| How a window reaches the screen | `kit_window_draw_mode`, `kit_window_drawer`, `kit_window_owed` |

Colours come from 16 theme roles (ink, face, light, dark, selection and so on), so a theme change restyles every object. `kit_text_styled` can draw in the smooth font.

**Draw lists.** A LIBKIT window does not send pixels. Each drawing step is recorded as a draw list, a short sequence of commands from [system/drawlist/drawlist.h](../../system/drawlist/drawlist.h): `CLIP`, `FILL`, `STYLE` (colours, and the smooth font), `TEXT`, `COPY`, `PIXELS`, `KEYED`, `LINE`, `FRAME`, `ELLIPSE`, `DISC`, `TRIANGLE` and `SURFACE` ([Draw commands](../../spec/abi/libgui-v1.md#draw-commands)). Toolbar icons are `SURFACE` commands on one [surface](../../spec/abi/libgui-v1.md#surfaces) the desktop shares with every program, so no program keeps or sends their pixels. LIBKIT sends each list with `gui_draw`, and the desktop runs it on the Graphics V2 GPU ([LIBKIT sends draw commands](../decisions.md#libkit-sends-draw-commands)). When the desktop loses a window's image it sends an expose event, and LIBKIT draws the window again. The window is [one without images](../../spec/abi/libgui-v1.md#windows-without-images): it has no picture in RAM, its own or the desktop's. `kit_window_draw_mode` with `KIT_DRAW_PIXELS`, for tests and `create -pixels`, asks the desktop for them. A desktop that refuses the first list gets the window in pixels for its whole life. The draw-list encoder, `build/drawlist.o`, is linked privately into `libkit.o`.

CREATE, the studio, TERM, the terminal, ABOUT, the About window, PROPS, an object's Properties window, and FILES, the file explorer, are built on LIBKIT. A Button or TextField with `KIT_PROP_SMOOTH` set draws its text in the smooth font. The host build links `build/libkit.o` into them. The system disk carries `LIBKIT.O`, `kit.h` and `kit_window.h`, so a program can also be built on the machine:

```text
CC notes.c
LD -o NOTES notes.o /SYS/LIB/LIBKIT.O /SYS/LIB/LIBGUI.O
```

`/SRC/KIT` is that program with its `MAKEFILE` ([source](../../examples/gui/notes/notes.c)): on the desktop, `cd /SRC/KIT`, `make`, then `./NOTES`. It has a text field, a button, a list, a status line, a menu and a root class of its own. LIBKIT needs the running desktop. `LD` copies it into each program, so a program picks up a newer LIBKIT only when it is linked again.

### LIBOBJ

The object server's client. **Status: current.** Spec: [objects-v1](../../spec/abi/objects-v1.md). Sits on kernel message ports and shared memory, and on `/BIN/OBJSERV` ([the object server](programs.md#the-object-server)). It needs no desktop and links neither LIBGUI nor LIBKIT.

| Concept | Calls |
| --- | --- |
| The object classes of `/SYS/CLASSES`: every class, one by name, and reading the folder again | `obj_class_list`, `obj_class_find`, `obj_class_rescan` |

A call waits up to 2 seconds for a server that is restarting or busy. `OBJ_NO_SERVER` means that none answered, and `KERR_NOT_FOUND` that it knows no such class. After one `OBJ_NO_SERVER` the program's later calls do not wait.

## LIBSND

Sound. **Status: current.** Spec: [libsnd-v1](../../spec/abi/libsnd-v1.md). Sits on the kernel's sound claim (`SoundAcquire`, `SoundWait`), the kernel clock and file calls, and the sound device's registers. Read [Sound](../hardware/sound.md) for the hardware.

| Concept | Calls |
| --- | --- |
| Session: claim sound from the program's entry task | `snd_init`, `snd_shutdown`, `snd_set_master`, `snd_set_filter` |
| Samples: upload PCM into sample RAM and play it on a channel | `snd_sample_upload`, `snd_sample_play`, `snd_sample_stop`, `snd_sample_position` |
| Synth voices: oscillators with envelopes, ring and sync | `snd_voice_reserve`, `snd_voice_start`, `snd_voice_trigger`, `snd_voice_gate`, `snd_voice_stop` |
| MOD music, loaded cooperatively in steps | `snd_mod_load_begin`, `snd_mod_load_step`, `snd_mod_play`, `snd_mod_pause`, `snd_mod_jump` |
| Timed effects and clips scheduled against the sound clock | `snd_effect_sample_at`, `snd_synth_clip_at`, `snd_sample_clip_at`, `snd_time`, `snd_wait`, `snd_update` |
| Programmable synthesis: user DSP patches | `snd_dsp_validate`, `snd_dsp_load`, `snd_dsp_play`, `snd_dsp_apply`, `snd_dsp_stop` |

One program owns sound at a time, and the kernel releases the claim when the owning task exits, is killed or traps. On the board the ABI keeps eight channels and 256 KiB of resident sample storage. A direct driver can reach all twelve voices through `aevum_compact.h`. The DSP calls are added to the export list in `make/dsp.mk`. MODPLAY, MUSIC, DSP, LOGO, BASIC and the demos link LIBSND.

## Linking a program

### On the machine

The system disk carries the compiler, linker and make as `/BIN/CC`, `/BIN/LD` and `/BIN/MAKE` ([one object per file](../decisions.md#one-object-per-file-with-ld-and-make-on-the-machine)). `CC` searches `-I` directories and then `/SYS/INCLUDE`. `LD` links `/SYS/LIB/LIBC.O` by default and takes every other library as an explicit input, in order:

```text
CC game.c
LD -o GAME game.o /SYS/LIB/LIBSCENE2.O /SYS/LIB/LIBDRAW.O /SYS/LIB/LIBGFXCORE.O /SYS/LIB/LIBG2DRV.O /SYS/LIB/LIBSND.O
```

Keep the same input order on the host and the machine, so both builds give the same bytes. By convention a library comes before the libraries it depends on. `LD` options are `--libc FILE`, `--nostdlib`, `--library` and `--export NAME` (type `help ld`). A `MAKEFILE` runs the same commands. `MAKE` has no shell, so each command is a program and its arguments. `/SRC/T` on the disk is a small project to copy. See [toolchain.md](toolchain.md) and [make-v1](../../spec/tools/make-v1.md).

What each image installs in `/SYS/LIB`:

| Object | Base image (`build/system-v1.img`) | V2 system, shell and desktop images |
| --- | --- | --- |
| `LIBC.O`, `LIBGUI.O`, `LIBKIT.O`, `LIBOBJ.O`, `LIBSND.O` | Yes | Yes |
| `LIBGFX.O` | Compatibility build | V2 build |
| `LIBG2.O`, `LIBG2D.O`, `LIBG2DRV.O`, `LIBSCENE.O` | No | Yes |
| `LIBGFXCORE.O`, `LIBDRAW.O`, `LIBTEXT.O`, `LIBSCENE2.O`, `LIBPP.O`, `LIBMATH.O` | No | Yes |
| `CART.O`, `CARTMAIN.O`, `LISPCART` (CREATE's game runtime, see [programs.md](programs.md)) | No | Yes |

### On the host

The host build makes the same objects with the same bytes. Each library has a rule that compiles its sources with `build/aevumcc --isa=7 -I kernel/include` and merges them with `build/aevum-ld --library --export …`. The host compiler finds the headers in `compiler/runtime/include` by default. A program rule then links:

```make
build/mygame: mygame.c build/libscene2.o build/libgfxcore.o build/libg2-driver.o build/libc.o
	build/aevumcc --isa=7 -I kernel/include -o $@.o $<
	build/aevum-ld --libc build/libc.o -o $@ $@.o build/libscene2.o build/libgfxcore.o build/libg2-driver.o
```

| Library | Host object | Rule |
| --- | --- | --- |
| libc | `build/libc.o` | `Makefile` (`LIBC_SOURCES`, `LIBC_NAMES`) |
| LIBGFX | `build/libgfx.o`, `build/compat/libgfx.o` | `Makefile` (`LIBGFX_NAMES`) |
| LIBG2, LIBG2D | `build/libg2.o`, `build/libg2-debug.o` | `Makefile` (`LIBG2_NAMES`) |
| LIBSCENE | `build/libscene.o` | `Makefile` (`LIBSCENE_NAMES`) |
| LIBG2DRV, CORE, DRAW, TEXT, SCENE2, PP | `build/libg2-driver.o`, `build/libgfxcore.o`, … | [make/graphics-core.mk](../../make/graphics-core.mk) |
| LIBMATH | `build/libmath.o` | [make/libmath.mk](../../make/libmath.mk) |
| LIBGUI | `build/libgui.o` | [make/gui.mk](../../make/gui.mk) |
| LIBKIT | `build/libkit.o` | [make/kit.mk](../../make/kit.mk) |
| LIBOBJ | `build/libobj.o` | [make/objserv.mk](../../make/objserv.mk) |
| LIBSND | `build/libsnd.o` | `Makefile` (`LIBSND_EXPORTS`) and [make/dsp.mk](../../make/dsp.mk) |

`make v2-graphics` builds the V2 graphics objects and `make compat-graphics` the compatibility ones. `make test-device-abi` links the same sources on the host and under the guest kernel and checks that the ELF files match byte for byte.

From Lisp, the LISP program links the compatibility LIBGFX and LIBSND and exposes them through its device and media layers ([lisp-media-v1](../../spec/abi/lisp-media-v1.md)). See [languages.md](languages.md).

## Status at a glance

| Library | Disk object | Header | Latest spec | Sits on | Status |
| --- | --- | --- | --- | --- | --- |
| libc | `LIBC.O` | `string.h`, `stdlib.h` | [elf-v1](../../spec/abi/elf-v1.md#the-c-library) | Kernel pages, tasks, program lock | Current |
| LIBGUI | `LIBGUI.O` | `aevum_gui.h` | [libgui-v1](../../spec/abi/libgui-v1.md) | Kernel ports and shared memory, `/BIN/GUI` | Current |
| LIBKIT | `LIBKIT.O` | `kit.h`, `kit_window.h` | [libgui-v1](../../spec/abi/libgui-v1.md) | LIBGUI, draw lists | Current |
| LIBOBJ | `LIBOBJ.O` | `aevum_object.h` | [objects-v1](../../spec/abi/objects-v1.md) | Kernel ports and shared memory, `/BIN/OBJSERV` | Current |
| LIBGFXCORE | `LIBGFXCORE.O` | `aevum_gfxcore.h` | [libgfxcore-v1](../../spec/abi/libgfxcore-v1.md) | LIBG2DRV | Current |
| LIBDRAW | `LIBDRAW.O` | `aevum_draw.h` | [libdraw-v1](../../spec/abi/libdraw-v1.md) | CORE | Current |
| LIBTEXT | `LIBTEXT.O` | `aevum_text.h` | [libtext-v1](../../spec/abi/libtext-v1.md) | CORE | Current |
| LIBSCENE2 | `LIBSCENE2.O` | `aevum_scene2.h` | [libscene-v2](../../spec/abi/libscene-v2.md) | CORE | Current |
| LIBPP | `LIBPP.O` | `aevum_pp.h` | [libpp-v1](../../spec/abi/libpp-v1.md) | Nothing | Current |
| LIBMATH | `LIBMATH.O` | `aevum_math.h` | [libmath-v1](../../spec/abi/libmath-v1.md) | Nothing (LIBPP and CORE for PP use) | Current |
| LIBG2DRV | `LIBG2DRV.O` | `aevum_g2_driver.h` | [libg2-driver-v1](../../spec/abi/libg2-driver-v1.md) | Graphics claim, V2 device | Current |
| LIBG2, LIBG2D | `LIBG2.O`, `LIBG2D.O` | `aevum_g2.h` | [libg2-v1](../../spec/abi/libg2-v1.md) | Graphics claim, V2 device | Current, expert |
| LIBSCENE | `LIBSCENE.O` | `aevum_scene.h` | [libscene-v1](../../spec/abi/libscene-v1.md) | LIBG2 | Current, standalone |
| LIBGFX | `LIBGFX.O` | `aevum_gfx.h` | [libgfx-v3](../../spec/abi/libgfx-v3.md) | Graphics claim, V2 device | Frozen |
| LIBSND | `LIBSND.O` | `aevum_snd.h` | [libsnd-v1](../../spec/abi/libsnd-v1.md) | Sound claim, sound device | Current |

## Where it lives

| What | Path |
| --- | --- |
| Library sources | [system/libgfxcore/](../../system/libgfxcore/), [system/libdraw/](../../system/libdraw/), [system/libtext/](../../system/libtext/), [system/libscene2/](../../system/libscene2/), [system/libpp/](../../system/libpp/), [system/libmath/](../../system/libmath/), [system/libg2/](../../system/libg2/), [system/libscene/](../../system/libscene/), [system/libgfx/](../../system/libgfx/), [system/libgui/](../../system/libgui/), [system/libkit/](../../system/libkit/), [system/libobj/](../../system/libobj/), [system/drawlist/](../../system/drawlist/), [system/libsnd/](../../system/libsnd/) |
| C library source | [compiler/runtime/](../../compiler/runtime/) |
| Public headers (`/SYS/INCLUDE`) | [compiler/runtime/include/](../../compiler/runtime/include/), [kernel/include/kernel.h](../../kernel/include/kernel.h), [system/include/aevum_block.h](../../system/include/aevum_block.h), [system/libkit/kit.h](../../system/libkit/kit.h), [system/libkit/kit_window.h](../../system/libkit/kit_window.h) |
| Specs | [spec/abi/](../../spec/abi/) (`lib*-v*.md`, [guest-device-v1](../../spec/abi/guest-device-v1.md), [elf-v1](../../spec/abi/elf-v1.md)) |
| Linker | [tools/ld/](../../tools/ld/), [system/help/LD.TXT](../../system/help/LD.TXT) |
| Build rules | [Makefile](../../Makefile), [make/graphics-core.mk](../../make/graphics-core.mk), [make/libmath.mk](../../make/libmath.mk), [make/gui.mk](../../make/gui.mk), [make/kit.mk](../../make/kit.mk), [make/objserv.mk](../../make/objserv.mk), [make/dsp.mk](../../make/dsp.mk) |
| Tests | [tests/runtime/](../../tests/runtime/) (heap), [tests/graphics/](../../tests/graphics/) (CORE, `make test-gfxcore`), [tests/libmath/](../../tests/libmath/), [tests/integration/kernel/libg2/](../../tests/integration/kernel/libg2/), [tests/integration/kernel/libgfx/](../../tests/integration/kernel/libgfx/), [tests/integration/gui/kit.py](../../tests/integration/gui/kit.py) (`make test-libkit`), [tests/integration/gui/kit_build.py](../../tests/integration/gui/kit_build.py) (`make test-libkit-build`), [tests/dsp/](../../tests/dsp/), [tests/benchmarks/libscene/](../../tests/benchmarks/libscene/) |
| Example projects on the disk | [tests/integration/kernel/src-t/](../../tests/integration/kernel/src-t/) (`/SRC/T`), [examples/gui/notes/](../../examples/gui/notes/) (`/SRC/KIT`, LIBKIT) |
